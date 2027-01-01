"""Bake authored ridge spines into the island's collision and rendering samples.

Coordinates are metres in world X,Y (right,down in the survey). This is a
separate layer so painted biome masks, drifts and plant placements keep their
original atlas IDs. Run with --survey before sketching a new chain.
"""
from pathlib import Path
import argparse
import json
import re
import struct
import zlib

import numpy as np
from scipy import ndimage as nd
from scipy.spatial import cKDTree

from escarpments import carve, approach, notch
import ridelines


ROOT = Path(__file__).resolve().parents[2]
HOME = ROOT / "Content/Archipelago"
OUT = ROOT / "Saved/QA/Cliffs089"
STEP = 3.75
AXIS = (np.arange(1025) - 512) * STEP
X, Y = np.meshgrid(AXIS, AXIS)


def read():
    data = (HOME / "Lantern.pni").read_bytes()
    magic, n, stride, lots = struct.unpack_from('<4sIII', data)
    assert (magic, n, stride) == (b'PNI2', 1025, 18)
    record = np.dtype([('z', '<i2'), ('road', '<u2'), ('pad', '<i2'), ('w', '8u1'), ('rgb', '4u1')])
    land = np.frombuffer(data, record, offset=16+28*lots).reshape(n, n)
    pads = np.frombuffer(data, [('xy', '<f4', 2), ('zr', '<f4', 2), ('yaw', '<f4'),
                                ('kind', '<i4'), ('version', '<i4')], count=lots, offset=16)
    return land, pads, zlib.crc32(data)


def clearances(land, pads):
    rail = (ROOT/'Source/PromptsNight/NightViaduct.inl').read_text()
    path = np.array(re.findall(r'\{(-?\d+),(-?\d+),(-?\d+)\}', rail), dtype=float) / 100
    assert len(path)>700
    train = cKDTree(path[:,:2]).query(np.stack([X,Y], -1), workers=3)[0]
    lot = land["pad"].astype(float)/100
    for row in pads:
        x, y = row['xy'] / 100.
        r = row['zr'][1] / 100.
        a, b = np.searchsorted(AXIS, [x-r-100, x+r+100])
        c, d = np.searchsorted(AXIS, [y-r-100, y+r+100])
        w = np.s_[c:d, a:b]
        lot[w] = np.minimum(lot[w], np.hypot(X[w]-x, Y[w]-y)-r)
    road = land["road"].astype(float)/100
    return train, lot, road


def survey(land, z, buffers, name="survey", scale=1200):
    from PIL import Image, ImageDraw, ImageFont
    train, lot, road = buffers
    palette = np.array([[68,135,77],[141,176,204],[149,85,138],[168,85,52],
                        [203,132,68],[177,159,62],[92,159,168],[103,87,161]])
    base = land["w"] @ palette / 255.
    dy, dx = np.gradient(z, STEP)
    illum = np.clip((.84+.42*dy+.34*dx)/np.sqrt(1+dx*dx+dy*dy),.21,1.1)
    rgb = (base*(.62+z[...,None]*.0033)*illum[...,None]).clip(0,255)
    rgb[(z>0)&(lot<9)] = (58,41,62)
    rgb[road<=7] = (33,26,28)
    rgb[road<=3.8] = (229,185,116)
    rgb[z<.25] = (17,31,52)
    rgb[train<3.8] = (38,230,255)
    image = Image.fromarray(rgb.astype('uint8')).resize((scale,scale))
    draw = ImageDraw.Draw(image, "RGBA")
    font = ImageFont.load_default(size=13)
    for k in range(-1800,1801,200):
        a = (k+1920)/3840*(scale-1)
        draw.line([a,0,a,scale],(255,255,255,68))
        draw.line([0,a,scale,a],(255,255,255,68))
        for b in (0,scale*.5,scale-25):
            draw.text((a+2,b+1),str(k),font=font)
            draw.text((b+1,a+2),str(k),font=font)
    OUT.mkdir(parents=True,exist_ok=True)
    image.save(OUT/(name+'.png'))


def ease(a, b, t):
    u = np.clip((t-a)/(b-a), 0., 1.)
    return u*u*(3.-2.*u)


def survey_stations():
    text = (ROOT/'Source/PromptsNight/NightViaduct.inl').read_text()
    path = np.array(re.findall(r'\{(-?\d+),(-?\d+),(-?\d+)\}', text), dtype=float)/100.
    stops = np.fromstring(re.search(r'Stops\[\]=\{([\d,]+)\}', text)[1], dtype=int, sep=',')
    assert len(stops)==8
    return path[stops, :2]


def bend(shape, n, rng):
    # Broad folds plus interrupted bedding, with different scales from peak
    # to toe. No wrapped tiles and no changes to seed order from other ranges.
    ticks = tuple(int(np.ceil(a/n))+1 for a in shape)
    return nd.zoom(rng.normal(size=ticks), np.array(shape)/ticks, order=3, mode='reflect')


def ridge(result, title, steep, *points):
    trace = np.array(points, dtype=float)
    left, top = np.searchsorted(AXIS, np.min(trace[:,:2]-trace[:,3:]-50, axis=0))
    right, bottom = np.searchsorted(AXIS, np.max(trace[:,:2]+trace[:,3:]+50, axis=0))
    block = np.s_[top:bottom, left:right]
    seed = zlib.crc32(title.encode('utf8'))
    rng = np.random.default_rng(seed)
    rows = result[block].shape
    x = X[block]+6.*bend(rows, 13, rng)+1.8*bend(rows, 3.6, rng)
    y = Y[block]+5.*bend(rows, 12, rng)+1.5*bend(rows, 3.7, rng)
    best = np.zeros(rows)
    rough = bend(rows, 8, rng)
    edge = bend(rows, 4.1, rng)
    for (ax,ay,ah,aw), (bx,by,bh,bw) in zip(trace[:-1], trace[1:]):
        vx, vy = bx-ax, by-ay
        ll = np.hypot(vx, vy)
        assert ll>10
        t = np.clip(((x-ax)*vx+(y-ay)*vy)/(ll**2), 0., 1.)
        d = np.hypot(x-ax-t*vx, y-ay-t*vy)
        # Make the ridge die out in rounded broken spurs at its ends.
        side = steep*((x-ax)*vy-(y-ay)*vx)/ll
        h = ah+(bh-ah)*t
        width = aw+(bw-aw)*t
        wall = ease(-.22, .28, side/width)
        r = d/width
        # A high rim, steep middle face, a walkable scree bench, one final
        # exposed step and a talus fan. The back slope has longer approaches.
        rim = .27+.055*rough+.023*edge
        crown = .12*(1.-ease(0,.37,r))
        face = (.57+.06*rough)*(1.-ease(rim, rim+.18+.09*edge.clip(-1,1),r))
        plinth = (.24-.06*rough)*(1.-ease(.59+.04*edge,.78+.04*edge,r))
        sheer = crown+face+plinth+.07*(1.-ease(.31,1.,r))
        climb = 1.-ease(-.08,.97,r)
        lifted = h*(wall*sheer+(1.-wall)*climb)
        lifted *= (1.+.044*edge+.059*rough).clip(.77,1.13)
        best = np.maximum(best,lifted)
    best = nd.gaussian_filter(best, .75)
    # A ridge saddle instead of intersecting ridgelines with a hard crease.
    current = result[block]
    result[block] = np.maximum(current,best)+.15*np.minimum(current,best)


def ravine(lift, base, points):
    """Cut an authored footpath to a camp that was encircled by a new ridge."""
    controls = np.asarray(points)
    x0,y0 = np.searchsorted(AXIS, controls[:,:2].min(axis=0)-34.)
    x1,y1 = np.searchsorted(AXIS, controls[:,:2].max(axis=0)+34.)
    area = np.s_[y0:y1,x0:x1]
    x,y = X[area],Y[area]
    current = base[area]+lift[area]
    target = current.copy()
    for (ax,ay,az,aw),(bx,by,bz,bw) in zip(controls[:-1],controls[1:]):
        vx,vy = bx-ax,by-ay
        u = np.clip(((x-ax)*vx+(y-ay)*vy)/(vx*vx+vy*vy),0.,1.)
        offset = np.hypot(x-ax-vx*u,y-ay-vy*u)
        # The floor of each cut is crowned. Minimum across bends prevents
        # a vertical step where two segments meet at different angles.
        grade = az+(bz-az)*u
        edge = aw+(bw-aw)*u
        floor = grade+.017*offset**1.42
        carved = floor+(current-floor)*ease(.55*edge,edge+12.,offset)
        target = np.minimum(target,carved)
    lift[area] = np.clip(nd.gaussian_filter(target,.96)-base[area],0.,lift[area])


def soften_lips(rock, base, free):
    """Round the transition between a shelf and a steep face in physical ground."""
    # Measure the break in grade across each vertex. A uniform ramp, a
    # saddle or a gully needs no bevel. Diagonal runs are sqrt(2) longer.
    roll = np.zeros_like(rock)
    for u, v in ((1, 0), (0, 1), (1, 1), (1, -1)):
        run = STEP*np.hypot(u, v)
        a = (rock-np.roll(rock, (v, u), axis=(0, 1)))/run
        b = (rock-np.roll(rock, (-v, -u), axis=(0, 1)))/run
        turn = np.arctan(a)+np.arctan(b)
        wall = ease(.72, 1.65, np.maximum(a, b))
        roll = np.maximum(roll, wall*ease(.32, 1.35, turn))
    # Ease into the flat behind the edge. The cap moves by at most a third
    # of a cell and keeps its original footprint. No change to roads, the
    # lower floor of the gully, or either landing on a surveyed cable.
    cut = STEP*(.21*roll+.12*nd.gaussian_filter(roll, .73))*ease(2., 8., free)
    for _, low, high, _ in ridelines.lines():
        for x, y in low, high:
            i, j = np.searchsorted(AXIS, [x, y])
            patch = np.s_[j-5:j+5, i-5:i+5]
            cut[patch] *= ease(9., 16., np.hypot(X[patch]-x, Y[patch]-y))
    rock -= np.minimum(cut, np.maximum(0., rock-base))


def sculpt(land, buffers):
    chains = json.loads(Path(__file__).with_suffix('.json').read_text())
    base = land["z"]*.01
    lift = np.zeros_like(base)
    for ridges in chains.values():
        for chain in ridges:
            ridge(lift, *chain)
    train,lot,road = buffers
    stop = cKDTree(survey_stations()).query(np.stack((X,Y),-1), workers=3)[0]
    # Preserve the original ground beneath all lots, routes, shorelines,
    # railroad and every possible station cable approach. Expand by at least
    # a full atlas cell for the terrain derivatives, as well as collision.
    space = np.minimum.reduce((lot-10., train-21., road-14., stop-90., (base-2.4)*3.))
    # Restrict the caps near protected space without imprinting round holes
    # or uniform road cuts onto the rock. A single ramp clears small banks.
    space = np.minimum(space, nd.gaussian_filter(space, 2.4))
    margin = np.minimum(1.,np.maximum(0.,space/(lift*.53+21.)))
    lift *= ease(0.,1.,margin)
    lift = np.minimum(lift, 315.-base)
    lift = nd.gaussian_filter(lift,.59)
    banks = json.loads(Path(__file__).with_name('benches.json').read_text())
    # Every range has a surveyed top lip. The large formations have contour
    # plans in escarpments.py. All other profiles use the local section book.
    contours = {"East peak", "Signal ice", "Willow wall", "Great divide", "Eaves", "Dry well",
                "Old shingle", "Chalice", "Ochre rampart", "Twin reefs", "Crescent"}
    assert {r[0] for group in chains.values() for r in group} == contours | banks.keys()
    rock = base + lift
    carve(rock, base, AXIS, space, banks)
    approach(rock, base, AXIS, space)
    lift = np.clip(rock-base, 0., 315.-base)
    # Southwest gully from the sunken camp and a narrower pass pointing
    # toward the dunes. Both were sealed off by a ring of unclimbable slopes.
    ravine(lift,base,[(617,-1370,13,9),(601,-1353,15.7,12),(603,-1335,20,13),
                      (582,-1314,28,13),(555,-1312,38,12),(533,-1306,39,11)])
    ravine(lift,base,[(916,-555,11,8),(938,-541,11.5,11),(958,-546,18.,12),
                      (971,-562,25.5,11),(995,-560,27.,9)])
    lift[space<2.] = 0.
    lift[lift<.08] = 0.
    rock = base+lift
    notch(rock, AXIS, space)
    soften_lips(rock, base, space)
    ridelines.settle(AXIS, rock, space, base)
    return hotel_shelf(np.rint(rock*100.).astype('<i2'), buffers)


# The Sunspire sits on a shelf between the north ridge and the road.
# Dimensions are surveyed on the 3.75 m lattice. Keep a clear 65 m square
# including enough surrounding vertices for both triangles at its edges.
# The source atlas uses image coordinates. In the HUD +X is north and +Y east.
HOTEL_EAST, HOTEL_SOUTH, HOTEL_Z = 915., 401.25, 78.5
HOTEL_RADIUS = 38.


# East apron to the dirt route between the hill town and the coast road.
# Local east and south offsets, absolute height. Bend north as the hill
# falls away, then ease back to meet the through road nearly square.
DRIVE = np.array([
    [32.50,  7.80, 78.50],
    [37.50,  7.35, 78.18],
    [43.75,  4.65, 76.15],
    [49.30,  -.15, 73.55],
    [54.20, -5.40, 71.00],
    [60.70, -9.60, 68.15],
    [68.80,-10.70, 65.43],
    [77.05, -9.15, 62.82],
    [85.40, -5.60, 59.90],
    [93.25, -1.10, 57.00],
    [100.5,  5.05, 54.85],
    [106.2, 11.00, 53.10],
])


def drive_line(detail=16):
    pieces = []
    span = np.vstack((2*DRIVE[0]-DRIVE[1], DRIVE, 2*DRIVE[-1]-DRIVE[-2]))
    t = np.arange(detail)[:, None] / detail
    for i in range(len(DRIVE)-1):
        a, b, c, d = span[i:i+4]
        pieces.append(b+.5*((c-a)*t+(2*a-5*b+4*c-d)*t*t+(3*b-a-3*c+d)*t*t*t))
    return np.vstack([*pieces, DRIVE[-1]])


def driveway(heights, ground, free):
    area = np.s_[np.searchsorted(AXIS,HOTEL_SOUTH-39.):np.searchsorted(AXIS,HOTEL_SOUTH+39.),
                 np.searchsorted(AXIS,HOTEL_EAST+33.76):np.searchsorted(AXIS,HOTEL_EAST+120.)]
    knots = drive_line(128)
    xy = np.stack((X[area]-HOTEL_EAST, Y[area]-HOTEL_SOUTH),axis=-1)
    delta, at = cKDTree(knots[:,:2]).query(xy)
    join = (1.-ease(7.5,23.,delta))*ease(0.,12.,free[area])
    centre = 100.*knots[at,2]
    centre = nd.gaussian_filter(centre, .57)
    sheet = heights[area].astype(float)
    blend = sheet+(centre-sheet)*join
    heights[area] = np.maximum(ground[area],np.rint(blend)).astype('<i2')
    return heights

def apron_road(road):
    # Use exactly the same rounded markers for every worker and client.
    markers = np.rint(drive_line(6)[:,:2]*100.).astype(int)
    area = (X>HOTEL_EAST+10) & (X<HOTEL_EAST+126) & (abs(Y-HOTEL_SOUTH)<33)
    xy = np.stack((X[area]-HOTEL_EAST, Y[area]-HOTEL_SOUTH), axis=-1)
    dist = cKDTree(markers*.01).query(xy)[0]
    # The same half metre allowance as the runtime dirt material.
    painted = road.copy()
    lane = np.where(dist<=18.,np.maximum(0.,np.rint(dist*100.)-50.)*.01,np.inf)
    painted[area] = np.minimum(painted[area],lane)
    return painted, markers


def survey_drive(out):
    # Check the true triangles on the road and its shoulders. The raster
    # gradient alone can miss a very steep diagonal on the inside bend.
    z = out*.01
    a,b,c,d = z[:-1,:-1],z[:-1,1:],z[1:,1:],z[1:,:-1]
    slope = np.maximum(np.hypot(b-a,c-b),np.hypot(c-d,d-a))/STEP
    line = drive_line(48)[:,:2]
    dx, dy = np.gradient(line,axis=0).T
    normals = np.array([-dy,dx]).T / np.hypot(dx,dy)[:,None]
    for side in np.arange(-3.5,4.,.5):
        xy = line + side*normals + (HOTEL_EAST,HOTEL_SOUTH)
        j,i = ((xy-AXIS[0])/STEP).astype(int).T
        assert np.max(slope[i,j]) < .55, side


def hotel_shelf(heights, buffers):
    rail, lots, road = buffers
    u, v = abs(X-HOTEL_EAST), abs(Y-HOTEL_SOUTH)
    flat = np.maximum(u, v) <= 33.75
    grade = np.hypot(np.maximum(0., u-33.75), np.maximum(0., v-33.75))
    # Ease the foot of the bank into the existing town and road approaches.
    free = np.minimum.reduce((rail-21., lots-10., road-14.))
    assert np.min(free[flat]) > 10. and np.max(heights[flat]) <= HOTEL_Z*100.
    blend = 1.-ease(0., 27., grade)
    blend = np.minimum(blend, ease(0., 12., free))
    lift = np.maximum(0., HOTEL_Z*100.-heights)
    out = heights + np.rint(lift*blend).astype('<i2')
    out = driveway(out, heights, free)
    assert np.all(out[flat] == int(HOTEL_Z*100))
    survey_drive(out)
    return out


def export(land, z, stamp, path):
    index = np.where(land['z'].ravel()!=z.ravel())[0]
    rows = np.empty(len(index),dtype=[('i','<u4'),('z','<i2')])
    rows['i']=index
    rows['z']=z.ravel()[index]
    blob = rows.tobytes()
    header = struct.pack('<4sIII', b'PNR1', stamp, len(index), zlib.crc32(blob))
    path.write_bytes(header+blob)


def assess(land, heights, buffers):
    train, lot, road = buffers
    base = land['z']*.01
    z = heights*.01
    cut = (z<base)
    assert np.all((-870.<X[cut]) & (X[cut]<-743.) & (810.<Y[cut]) & (Y[cut]<1032.))
    assert np.all(z[cut]>35.) and np.min(z-base)>-95. and z.max()<=315.
    rules = [train<=21, lot<=10, road<=14, base<=2.4]
    for kept in rules:
        assert (land["z"][kept]==heights[kept]).all()
    for x,y in survey_stations():
        kept = (X-x)**2+(Y-y)**2<=90**2
        assert (land["z"][kept]==heights[kept]).all()
    mask = z>.55
    def grades(h):
        v, u = np.gradient(h, STEP)
        return np.hypot(u, v)
    def trial(h):
        g = grades(h)
        walk = mask & (g<=.98)
        patches, n = nd.label(walk)
        sizes = np.bincount(patches[walk])
        principal = sizes.argmax()
        coast = patches==principal
        safe = nd.distance_transform_edt(~coast)*STEP
        regions = land['w'].argmax(axis=2)
        report = {}
        for r in range(8):
            zone = (regions==r) & mask
            report[r] = [round(float(h[zone].max()),1),round(float(100*np.mean(g[zone]>1.08)),2)]
        return dict(steep=round(float(100*np.mean(g[mask]>1.08)),3),
                    walls=round(float(100*np.mean(g[mask]>2.)),3),
                    high=round(float(h[mask].max()),1),
                    connected=round(float(100*np.mean(coast[walk])),2),
                    roadGap=round(float(safe[mask&(road<3)].max()),2),regions=report)
    return dict(protected=True, changed=int((z!=base).sum()), before=trial(base), after=trial(z))


def provisions(land, heights, buffers):
    """Find accessible approach triangles before considering individual props.

    Scout both the hollows below the flanks and the open stretches between
    towns. Keep alternates so the game can reject blocked sites after placing
    the trees, wayside scenes and destructibles.
    """
    z = heights*.01
    rail, lots, road = buffers
    # The server's navigation chart rejects a rise above 0.76. A centred
    # gradient can miss a knife edge or connect a ledge by one corner. Use
    # the worse of both actual triangles and reserve margin for the approach.
    nw,ne,sw,se = z[:-1,:-1],z[:-1,1:],z[1:,:-1],z[1:,1:]
    _, worst = ridelines.grades(z)
    footways,_ = nd.label((nw>.9) & (worst<.68))
    principal = np.bincount(footways[footways>0]).argmax()
    # With both grades below .68 the diagonal rise must be less than a full
    # grid step, so these candidate cells always keep their original split.
    a, b, c = z[:-1,:-1], z[:-1,1:], z[1:,1:]
    grade = np.hypot(b-a,c-b)/STEP
    fine = nd.minimum_filter((footways==principal).astype('uint8'),size=3)>0
    solid = (z>1.7) & np.pad(fine,((0,1),(0,1))) & (lots>13.) & (road>10.) & (rail>16.)
    row, col = np.where(solid[:-1,:-1] & (grade<.128))
    yy = row + 1./3.
    xx = col + 2./3.
    centre = (a[row,col]+b[row,col]+c[row,col])/3.
    access = np.zeros_like(centre)
    facing = np.zeros_like(centre)
    options = np.zeros_like(centre)
    high = np.zeros_like(centre)
    rng = np.random.default_rng(95984)
    for n in rng.permutation(16):
        yaw = n*np.pi/8.
        p, q = np.sin(yaw), np.cos(yaw)
        def sample(field,r):
            return nd.map_coordinates(field, (yy+p*r/STEP,xx+q*r/STEP),order=1,mode='nearest')
        # Reward a walkable opening on one side with a rock wall to its back,
        # then prefer an alcove to a uniform linear stretch of scarp.
        apron = np.maximum.reduce([abs(sample(z,d)-centre)/d for d in (4.,7.,12.)])
        wall = np.maximum.reduce([(sample(z,-d)-centre) for d in (8.,14.,22.)])
        hood = np.minimum(*[nd.map_coordinates(z,(yy+np.sin(yaw+side)*14/STEP,
                xx+np.cos(yaw+side)*14/STEP),order=1,mode='nearest')-centre for side in (2.25,-2.25)])
        tests = (apron<.34) & (sample(fine.astype(float),7.)>.8) & (sample(z,11.)>1.25)
        options += tests
        score = (1.+3.*ease(2.,13.,wall)+1.2*ease(1.,8.,hood)-apron)*tests
        better = score>access
        facing[better] = n
        high[better] = wall[better]
        access = np.maximum(access,score)
    cliff = high>7.
    # A little jitter in value avoids lining supplies up along a contour.
    score = access+rng.random(len(centre))*1.8+ease(10.,63.,lots[row,col])*.6
    score += ease(90.,27.,road[row,col])*.65
    values = np.zeros_like(z)
    values[row,col] = score*(options>=3)
    peaks = nd.maximum_filter(values, size=7)
    usable = (options>=3) & (score==peaks[row,col])
    order = np.argsort(-score,kind='stable')
    order = order[usable[order]]
    choices = [(int(row[i])*len(AXIS)+int(col[i]), int(facing[i]), int(cliff[i])) for i in order]
    # A ledge can be accessible via a cable even when ordinary scout paths
    # would reject it. The same check of both terrain triangles still applies.
    shelf = (grade<.113) & (lots[:-1,:-1]>13.) & (road[:-1,:-1]>10.) & (rail[:-1,:-1]>16.)
    choices.extend(ridelines.caches(AXIS,z,footways,principal,shelf))
    return np.array(choices,dtype=[('cell','<u4'),('dir','u1'),('cliff','u1')])


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--publish', action='store_true')
    cli.add_argument('--survey', action='store_true')
    args = cli.parse_args()
    OUT.mkdir(parents=True,exist_ok=True)
    land, pads, source = read()
    buffers = clearances(land,pads)
    z = sculpt(land, buffers)
    stats = assess(land, z, buffers)
    if args.survey:
        survey(land,land['z']*.01,buffers)
        survey(land,z*.01,buffers,'ranges')
    path = (HOME if args.publish else OUT)/'LanternRelief.pni'
    rail, lots, road = buffers
    lots = np.minimum(lots, np.hypot(X-HOTEL_EAST, Y-HOTEL_SOUTH)-HOTEL_RADIUS)
    road, markers = apron_road(road)
    candidates = provisions(land,z,(rail,lots,road))
    plot = (ROOT/'Source/PromptsNight' if args.publish else OUT)/'NightSkyPlot.inl'
    ridelines.verify(AXIS, z*.01, plot.with_name('NightMountainLines.inl'))
    export(land,z,source,path)
    plot.write_text('// From Tools/Art/relief.py. Centre, clear radius, yaw, type, edition.\n'
                    f'{{FVector({HOTEL_EAST*100:.0f}.,{HOTEL_SOUTH*100:.0f}.,{HOTEL_Z*100:.0f}.),'
                    f'{HOTEL_RADIUS*100:.0f}.f,0.,68,0}}\n')
    plot.with_name('NightSkyDrive.inl').write_text(
        '// Tools/Art/relief.py. Local centimetres from the north forecourt to the dirt road.\n'
        + ''.join(f'{{{x},{y}}},\n' for x,y in markers))
    stats["candidates"] = [len(candidates),int((candidates["cliff"]>0).sum())]
    stats["balconies"] = len(np.unique(candidates["cliff"][candidates["cliff"]>=2]))
    points = candidates.tobytes()
    path.with_name("LanternSupplies.pni").write_bytes(
        struct.pack("<4sIII", b"PNC1",source,len(candidates),zlib.crc32(points))+points)
    print(json.dumps(stats))
    (OUT/'relief.json').write_text(json.dumps(stats, indent=2)+'\n')


if __name__ == "__main__":
    main()
