"""Exposed strata for the island heightfield, in metres.

The contours are the lips of walkable rock benches. Each one is solid down
to the foot of its escarpment. The exposed wall is the part that projects
above the next bench. All passes feed one terrain surface, including server
collision, landing tests, foliage, loot and the map.
"""
import json
from pathlib import Path

import numpy as np
from scipy import ndimage as nd


def ramp(x):
    t = np.clip(x, 0., 1.)
    return t*t*(3.-2.*t)


class Crag:
    """Local survey window with a common fracture direction across tiers."""

    def __init__(self, axes, x0, x1, y0, y1, roll=1.):
        i, j, k, l = np.searchsorted(axes, [x0, x1, y0, y1])
        self.window = np.s_[k:l, i:j]
        x, y = np.meshgrid(axes[i:j], axes[k:l])
        self.boundary = np.minimum.reduce([x-x0, x1-x, y-y0, y1-y])
        self.relief = np.zeros_like(x)
        # Carry broad irregular joints through several strata. The metre or so
        # of lip displacement is already included in the collision surface.
        self.x = x + roll*(1.38*np.sin(.109*x-.16*y) + .63*np.sin(.31*x+.24*y))
        self.y = y + roll*(1.82*np.cos(.13*x+.061*y) + .61*np.sin(.19*x-.31*y))

    def bench(self, z, pitch, corners, slope=(0., 0.)):
        """Continuous signed distance to a hand-drawn, possibly concave crest."""
        x, y = self.x, self.y
        inside = np.zeros(x.shape, dtype=bool)
        best = np.full_like(x, 1e7)
        for (a, b), (c, d) in zip(corners[-1:]+corners[:-1], corners):
            u, v = c-a, d-b
            if v:
                inside ^= ((b>y) != (d>y)) & (x < a + (y-b)*u/v)
            t = np.clip(((x-a)*u+(y-b)*v)/(u*u+v*v), 0., 1.)
            best = np.minimum(best, (x-a-u*t)**2 + (y-b-v*t)**2)
        # Round the crest over a metre. A small cross slope keeps snow, grass
        # and sight lines varied, without costing a player their footing.
        edge = np.sqrt(best)*np.where(inside, -1., 1.)
        a, b = corners[0]
        top = (z + (x-a)*slope[0] + (y-b)*slope[1]
               + .49*np.sin(x*.068+y*.037) + .34*np.cos(y*.091-x*.042))
        batter = pitch*(.97+.072*np.cos(x*.141-y*.049))
        face = top - batter*(edge + np.hypot(edge, 1.4))*.5
        self.relief = np.maximum(self.relief, face)

    def set(self, height, base, space, *, reset=None, width=26.):
        w = self.window
        prior = height[w]
        area = ramp(self.boundary/width)
        if reset is not None:
            prior = prior + (base[w]-prior)*reset*area
        # Head off cut banks beside a road or lot before they reach its
        # protected footprint. Nothing is lowered beneath the source island.
        exposed = np.minimum(self.relief, base[w]+np.maximum(0., space[w]-4.)*2.85)
        layer = np.maximum(prior, exposed)
        height[w] += area*(layer-height[w])


def east_peak(height, base, axes, space):
    """Looking south from Tea. A stair of dark buttresses below a split summit."""
    c = Crag(axes, -505, -102, 278, 657)
    seat = c.bench
    # Pine fan. The two low spurs stop at different distances from the meadow.
    seat(73, 2.4, [(-177,402),(-195,386),(-230,386),(-256,357),(-308,364),
                   (-364,411),(-343,521),(-291,554),(-251,561),(-238,584),
                   (-205,577),(-190,548),(-159,530),(-149,506),(-157,483),
                   (-184,478),(-200,444),(-169,434)], (-.071,.031))
    seat(94, 3.6, [(-190,504),(-217,484),(-212,459),(-232,446),(-229,411),
                   (-253,394),(-302,390),(-319,466),(-301,521),(-257,557),
                   (-217,563),(-219,544),(-199,538)], (-.083,-.031))
    # The broken traverse above the base wall. A col between the west horn
    # and the main tower leads out to the snowfield.
    seat(102, 3.3, [(-206,386),(-253,362),(-290,371),(-320,423),(-256,439),
                    (-235,413),(-197,421)], (-.115,.06))
    seat(136, 4.1, [(-240,396),(-266,393),(-292,407),(-317,386),(-355,429),
                    (-322,526),(-276,550),(-253,539),(-241,519),(-225,518),
                    (-222,487),(-238,479),(-231,448),(-242,439)], (-.037,.018))
    seat(154, 4.6, [(-260,378),(-302,379),(-334,397),(-357,435),(-310,463),
                    (-284,446),(-283,420),(-259,409)], (-.17,.03))
    # The high east balcony. Its inset corner has a flanking approach around
    # the end of the prow. A second horn rises behind it above the cloud line.
    seat(172, 4.7, [(-255,473),(-280,461),(-288,432),(-340,416),(-380,476),
                    (-352,515),(-312,517),(-306,535),(-278,533),(-263,511),
                    (-273,497),(-251,491)], (-.08,-.017))
    seat(194, 4.2, [(-289,393),(-315,382),(-363,406),(-391,441),(-367,462),
                    (-326,454),(-300,437)], (-.095,-.044))
    seat(213, 5.2, [(-298,428),(-332,417),(-371,424),(-384,450),(-366,488),
                    (-327,503),(-300,489),(-293,461),(-279,453),(-278,433)], (-.091,.017))
    seat(233, 4.7, [(-333,487),(-363,476),(-383,493),(-369,510),(-343,506)], (-.085,.068))
    seat(244, 4.4, [(-314,434),(-339,422),(-355,433),(-361,459),(-337,478),
                    (-322,465),(-308,461)], (-.17,.061))
    seat(268, 4.9, [(-333,447),(-346,443),(-353,456),(-341,465),(-330,458)], (-.23,.062))
    # A broken ridge climbing gradually up the back of the mountain.
    seat(158, 2.2, [(-364,369),(-399,367),(-436,409),(-406,458),(-360,475),
                    (-331,439)], (.062,.21))
    seat(197, 3.8, [(-355,433),(-387,417),(-407,435),(-393,470),(-355,487)], (.19,.15))
    seat(182, 3.6, [(-377,462),(-396,488),(-379,529),(-354,553),(-318,552),
                    (-329,525),(-342,511),(-343,482)], (-.11,-.19))
    x, y = c.x, c.y
    clear = ramp((x+403.)/94.) * ramp((y-300.)/95.) * ramp((630.-y)/78.)
    # Leave old rolling foothills at the ends of the cut.
    c.set(height, base, space, reset=.81*clear, width=43.)
    # A narrow final scramble round the blind side of the peak. The last
    # pulley stops short of the summit so that the crest is fought over on foot.
    trail = [(-318,456,246),(-325,465,248),(-337,472,255),
             (-352,466,263),(-348,455,271)]
    footpath(Crag(axes,-370,-299,430,496,0.), height, base, space, trail, 5.1, 6.4)


def lantern_chasm(height, base, axes, space):
    """A descending cut from the snow country through the purple marsh rim.

    Stand near (-809,820) and look east. The low wall is on the left. The
    slot jogs north at the hanging garden and opens onto a pair of walk-outs.
    """
    c = Crag(axes, -1019, -609, 683, 1116, .78)
    seat = c.bench
    # The lip the player runs over. Keep the centre low enough to read the
    # opposite walls and give it an alternate route back to the saddle.
    seat(186, 1.85, [(-810,823),(-782,830),(-750,808),(-756,764),(-814,749),
                     (-868,768),(-877,808),(-844,830)], (.012,.30))
    # North bank (left on approach), some long shelves, some lone headlands.
    seat(136, 3.7, [(-781,838),(-784,871),(-769,883),(-780,914),(-759,943),
                    (-766,969),(-747,1005),(-696,999),(-685,911),(-708,817)], (.18,-.36))
    seat(111, 3.3, [(-775,907),(-783,924),(-787,944),(-764,958),(-777,997),
                    (-754,1034),(-707,1023),(-693,936)], (.17,-.29))
    seat(158, 4.2, [(-779,841),(-786,859),(-776,872),(-767,897),(-769,925),
                    (-754,945),(-737,930),(-722,878),(-696,879),(-700,839),
                    (-719,811),(-761,815)], (.22,-.211))
    seat(189, 4.1, [(-778,810),(-774,829),(-786,843),(-779,857),(-757,856),
                    (-745,898),(-725,905),(-714,887),(-723,864),(-704,845),
                    (-707,812),(-742,790)], (.082,-.08))
    seat(149, 4.8, [(-757,921),(-756,953),(-746,958),(-744,983),(-725,977),
                    (-710,941),(-718,899),(-740,886)], (.07,-.22))
    seat(190, 3.9, [(-733,876),(-741,924),(-721,936),(-685,912),(-690,871),
                    (-710,849)], (.05,-.32))
    # South bank, a scooped amphitheatre and three offset lookouts. The
    # higher tier recedes so the hooks on the rock below are clear of it.
    seat(153, 4.1, [(-841,824),(-844,860),(-839,883),(-849,924),(-828,949),
                    (-829,977),(-852,1001),(-891,995),(-928,938),(-927,870),
                    (-895,790)], (-.038,-.32))
    seat(120, 3.8, [(-841,874),(-832,897),(-837,918),(-824,935),(-820,958),
                    (-841,962),(-820,996),(-845,1021),(-894,970),(-880,902)], (-.12,-.33))
    seat(176, 4.8, [(-846,805),(-852,850),(-864,880),(-851,903),(-858,922),
                    (-853,949),(-884,962),(-917,920),(-932,861),(-906,810)], (-.11,-.22))
    seat(207, 4.6, [(-863,808),(-868,827),(-853,845),(-861,863),(-890,877),
                    (-879,922),(-893,942),(-912,931),(-939,865),(-924,825),(-910,787)], (-.078,-.22))
    seat(228, 4.4, [(-895,830),(-881,865),(-899,882),(-896,901),(-915,913),
                    (-940,855),(-924,820)], (.012,-.26))
    seat(146, 3.7, [(-873,939),(-869,979),(-887,993),(-915,977),(-931,941),
                    (-909,915)], (-.04,-.24))
    # Two tall towers shoulder the right bank. They step back from the
    # lower shelf to leave an open silhouette behind the switchback.
    seat(246, 5.6, [(-883,842),(-874,859),(-880,881),(-875,903),(-886,916),
                    (-891,940),(-907,943),(-931,916),(-936,883),(-904,847)], (.14,-.065))
    seat(218, 5.7, [(-872,876),(-871,903),(-861,917),(-866,929),(-861,937),
                    (-878,951),(-897,933),(-893,896),(-882,869)], (.18,-.06))
    seat(190, 5.25, [(-855,907),(-849,915),(-853,925),(-859,932),(-854,938),
                     (-866,949),(-879,953),(-878,904)], (.08,-.10))
    seat(175, 5.35, [(-859,940),(-861,949),(-866,962),(-864,984),(-878,996),
                     (-900,991),(-916,967),(-898,937)], (.085,-.16))
    seat(138, 5.1, [(-834,902),(-833,886),(-838,869),(-854,865),(-875,874),
                    (-874,925),(-856,934),(-839,921)], (-.024,-.03))
    seat(185, 4.9, [(-756,930),(-747,953),(-750,972),(-742,991),(-734,1012),
                    (-708,1001),(-699,977),(-711,931),(-733,919)], (-.09,-.12))
    seat(146, 4.65, [(-762,942),(-767,962),(-752,984),(-751,1006),(-759,1022),
                     (-741,1047),(-712,1015),(-719,973),(-728,936)], (-.08,-.18))
    seat(189, 5.4, [(-782,848),(-783,860),(-776,864),(-778,871),(-771,873),
                    (-757,877),(-749,865),(-753,849)], (-.14,-.10))
    x, y = c.x, c.y
    slot = ramp((y-755.)/74.) * ramp((1075.-y)/76.) * ramp((154.-np.abs(x+811.))/55.)
    c.set(height, base, space, reset=slot, width=38.)


def approach(height, base, axes, space):
    """A switchback pass between the rail cutting and the head of the gully."""
    c = Crag(axes, -860, -707, 689, 810, 0.)
    plan = [(-759,716,127),(-767,736,138),(-772,746,145),
            (-794,760,159),(-811,770,169),(-816,780,172)]
    footpath(c, height, base, space, plan, 8., 9.)


def footpath(c, height, base, space, plan, half_width, blend):
    w, x, y = c.window, c.x, c.y
    cost,crest = np.full_like(x,1.e6),np.zeros_like(x)
    for (a,b,h),(d,e,k) in zip(plan,plan[1:]):
        dx,dy = d-a,e-b
        t = np.clip(((x-a)*dx+(y-b)*dy)/(dx*dx+dy*dy),0.,1.)
        offset = np.hypot(x-a-t*dx,y-b-t*dy)
        crest = np.where(offset<cost,h+(k-h)*t,crest)
        cost = np.minimum(cost,offset)
    path = np.maximum(crest,base[w])
    height[w] += (path-height[w])*ramp((half_width+blend-cost)/blend)*ramp((space[w]-3.)/9.)


def notch(height, axes, space):
    """Carve the narrow walkable bed under the crossing cables.

    Sections follow the headwall, right bank and left bank in map metres.
    Positive east is down the page. The channel walks out to the wetlands.
    """
    c = Crag(axes,-870,-743,810,1032,.38)
    w,x,y = c.window,c.x,c.y
    # Easting, south lip, north lip, width of level floor, thalweg height.
    banks = [(820,-829,-795,10,78), (839,-833,-792,12,75), (851,-829,-789,13,72),
             (872,-834,-778,17,69), (886,-831,-776,15,65), (906,-835,-776,16,60),
             (921,-832,-770,20,58), (936,-829,-768,22,55), (951,-833,-772,18,53),
             (963,-825,-768,17,50), (980,-824,-758,23,47), (997,-820,-766,20,44),
             (1019,-827,-770,26,43)]
    course = np.array(banks).T
    right,left,width,low = (np.interp(y,course[0],row) for row in course[1:])
    side = np.minimum(x-right,left-x)
    face = np.minimum(side, y-824.-.003*(x+808.)**2)
    # Join the upper edge cleanly and roll into a shallow drainage crease.
    depth = np.minimum((left-right-width)*.5,18.)
    u = np.clip(face/depth,0.,1.)
    bed = low+.17*(x+810.+.13*(y-870.))**2/22.
    bed += .48*np.cos(.32*x+.078*y)+.24*np.cos(.4*y-.11*x)
    bank = height[w]
    blend = (.76*u+.24*ramp(u))*ramp((1020.-y)/28.)*ramp((space[w]-5.)/14.)
    bank += (np.minimum(bed,bank)-bank)*blend


def high_country(height, base, axes, space):
    """The eight individually surveyed stepped faces and their outcrops."""
    plans = json.loads(Path(__file__).with_name('terraces.json').read_text())
    for region, plan in plans.items():
        c = Crag(axes, *plan['window'])
        for z, pitch, lip, slope in plan['benches']:
            c.bench(z, pitch, lip, slope)
        if region == 'Mirror':
            # Short salt benches often rise through just one sample. Filter
            # the exposed lip before collision and material gradients share it.
            c.relief = nd.gaussian_filter(c.relief, .58)
        c.set(height, base, space)


def runs(height, base, axes, space, groups):
    """Lateral shelves, in runs along the existing spines.

    The survey gives the wall pitch and a line along the top of each narrow
    outcrop. Each knot is X, Y, walking elevation, half width. Ends taper
    into the older spurs. Multiple arms can share a saddle or overlap.
    """
    for runs in groups.values():
        for pitch, *line in runs:
            knots = np.array(line, dtype=float)
            assert knots.shape[1] == 4 and len(knots)>1
            span = knots[:, :2]
            x0, y0 = span.min(axis=0)-105.
            x1, y1 = span.max(axis=0)+105.
            crag = Crag(axes, x0, x1, y0, y1)
            x, y = crag.x, crag.y
            for (a,b,h,r), (c,d,j,s) in zip(knots, knots[1:]):
                length = np.hypot(c-a, d-b)
                u, v = (c-a)/length, (d-b)/length
                station = (x-a)*u+(y-b)*v
                t = np.clip(station/length, 0., 1.)
                across = abs((x-a)*v-(y-b)*u)
                end = np.maximum(-station, station-length)
                # Bevel corners with a broken octagonal cross section.
                reach = np.maximum.reduce([across, end*1.29, .76*across+.89*end])
                edge = reach - (r+t*(s-r))
                upper = h+(j-h)*t + .57*np.sin(.073*x-.056*y)+.43*np.sin(.05*y+.081*x)
                wall = upper-pitch*.5*(edge+np.hypot(edge, 1.3))
                crag.relief = np.maximum(crag.relief, wall)
            crag.set(height,base,space)


def carve(heights, base, axes, space, groups):
    runs(heights, base, axes, space, groups)
    high_country(heights, base, axes, space)
    east_peak(heights, base, axes, space)
    lantern_chasm(heights, base, axes, space)
