"""Publish aligned pairs of Unreal views and the model survey at those versions."""
import argparse
import csv
import json
import os
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image
from landmarks import HALLS
from rooms import BUILDINGS
from lookouts import names
from subjects import GROUPS,root,plots

proof=root/'Proof'
shots=root/'Saved'/'Shots'
stills=proof/'Carving'
before='rainbase'
initial='artnew'
# Names follow the camera plans, which are shared by both passes.
series={
    'rain': ('rainbase','rainsecond','brow gold quills near gate shrine top rampart rays lip arch'),
    'warden':('artbase','artnew','face brow crown court gate sentinel'),
    'hand':('artbase','artnew','finger thumb palm'),
    'pavilion':('artbase','artnew','veranda bed2 street glass dome bed scope'),
    'fall':('artbase','artnew','white ledge pool grotto sheet spire'),
    'bell':('artbase','artnew','rime wind'),
    'marsh':('artbase','artnew','teeth eye shell legs fern'),
    'pearl':('artbase','artnew','scallop spine'),
    'oasis':('artbase','artnew','plume palm leaves balcony gate dome atrium roof market'),
    'glass':('artbase','artnew','bridge rainbow shards'),
    'salt':('artbase','artnew','crystal'),
}
extra={
    'bloom':('crystalbase','crystalnew','bud vein petals garden ribs pond'),
    'bright':('crystalbase','crystalnew','stone signal rims bastion hall base'),
    'swamp':('crystalbase','crystalnew','guardian chin gate lantern porch roof'),
    'sunwash':('crystalbase','crystalnew','palm wing peak wheel dome court'),
}
forts={
    'stage':('belfrybase','pearlfinal','mask face eye crest wave theatre roll'),
    'antler':('belfrybase','belfrynew','fang crown pair star court peak gate hall'),
    'abbey':('belfrybase','belfrynew','bell bellows spire malt door apron deck well'),
    'copper':('belfrybase','belfrynew','basin spray ring yard tower toll gate'),
    'ember':('belfrybase','belfrynew','grounds way ridge roof veranda deck walk'),
}
markets={
    'paper':'shelf shop mast sign ridge',
    'forge':'shelf mast shop counter gable',
    'dye':'gable shelf mast sign shop',
    'square':'mast shelf shop sign counter',
    'loom':'sign counter mast shop ledge',
    'steam':'mast shelf shop ridge',
    'guild':'shelf sign mast shop counter',
    'dusk':'counter mast shop sign ridge',
}
fair={
    'solar':('fairbase','fairnew','dial gears crown scope lens gate turret porch keep'),
    **{key:('stallbase','stallnew',fields) for key,fields in markets.items()},
    'trails':('fairbase','fairnew','17 22 28 18 24 16 21 15 33 35 26 12'),
}
homes={
    'mill':'axle baskets side door entry yard',
    'lodge':'clock gables lantern lobby door yard',
    'carp':'flags winds crest tails roof door yard',
    'barrel':'hoops winch door side yard',
    'riad':'dome shade sconce door yard',
    'barn':'straw pulley loft silo side yard',
    'tide':'curl wave floats spire door yard',
    'moon':'cap spots rim bell arch yard door',
    'perch':'dome glass star window door roof yard',
    'iron':'disc light rim door roof side yard',
}
home_labels={
    'mill':dict(side='Waterwheel',entry='Tea room'),
    'lodge':dict(gables='Eaves',lantern='Log ends',clock='Snow clock',lobby='Hearth'),
    'carp':dict(winds='Fish scales',tails='Tail tiles',flags='Kites',crest='Ridge'),
    'barrel':dict(hoops='Barrels',winch='Hatch'),
    'riad':dict(shade='Cornice',sconce='Lamplight'),
    'barn':dict(straw='Silo boards',pulley='Hay bale',loft='Hoist'),
    'tide':dict(curl='Roof curl',wave='Snow line',floats='Buoys',spire='Chimney'),
    'moon':dict(cap='Porch join',spots='Dew',rim='Underside',bell='Mushrooms',arch='Balcony'),
    'perch':dict(dome='Observatory',star='Star rail',glass='Eyepiece'),
    'iron':dict(disc='Inlay',light='Bell',rim='Roundel'),
}
road_names={
    '17':'Marsh shell','22':'Silk Shoal','28':'Kettle Spring','18':'Moon Ring',
    '24':'Festival Drum','16':'Saltglass shell','21':'Wind Harp','15':'Marigold',
    '33':'Tea bells','35':'Marsh bells','26':'Bell Cairn','12':'Brass Lookout',
}
captions={
    'solar':'Look along the edge of the clock dial, then follow the brass rings on the telescope and the round windows at the gate.',
    'paper':'Compare the porcelain jars under the drawers and the little gold lantern hanging from the roof.',
    'forge':'Start at the ship’s wheel behind the counter. Check the rim, the spokes and the three gabled windows.',
    'dye':'Trace the curve of the lotus over the round windows and the gilded plates set into the cabinet.',
    'square':'Follow the row of lanterns along the striped roof and compare the small fruit on display.',
    'loom':'Look at the end of each roll of cloth on the shelf and the thread wound around the signpost.',
    'steam':'Check the curve of the string lights at the peak of the blue roof and the pennants on the wall.',
    'guild':'Watch the light on the sample jars and the fan of pale crystals on the sign.',
    'dusk':'Follow the orbit rings on the wall, the owl’s eyes over the shop door and the crescent above.',
    'trails':'Stop at the shells, the wind harp and the roadside kettle. Compare how each rounded surface catches the light.',
    'stage':'Study the edges around the eyes on the theatre mask, then trace the curl of the green roof.',
    'antler':'Follow the antlers above the gable and the slabs of snow on either side of the roof.',
    'abbey':'Compare the bell in the belfry, the coopered barrels and the clock over the entrance.',
    'copper':'Begin at the fountain in the square. Check the curves at the rim and the reflection on each copper band.',
    'ember':'Follow the roof from the eave to the lantern, then step onto the outer gallery.',
    'rain':'Trace the outer curves of the leaves. Follow each raised midrib into the sunburst and out to the tips of its gold rays.',
    'warden':'Follow the line of the eyelids and the little spiral on the cheek. Turn to the court to see the carving from below.',
    'hand':'Start at a knuckle and follow the changing light down the finger to the vines.',
    'pavilion':'Look along the eaves and across the ribs of the glass canopy. The close views show how the flowers catch light.',
    'fall':'Trace the ridges of the frozen water from the top of the cliff to the pool below.',
    'bell':'Watch where the light narrows as the ice curls away from the tower.',
    'marsh':'Follow the curl of the shell and the line of the jaw, then study the roots below the waterline.',
    'pearl':'Follow one flute of the shell from its base at the hinge to the rounded outer edge.',
    'oasis':'Look through the palm canopy at the edge of each frond, then follow the curve of the trunk.',
    'glass':'Check where the facets of the crystal meet the rim of the bridge.',
    'salt':'Check the outer lip of the geode and the bevels on the individual crystals.',
    'bloom':'Move along the curves of the petals. Follow the vein from the thick base of the bloom to the outer edge.',
    'bright':'Follow the profile of the stone and the rings of the tower against the sky.',
    'swamp':'Compare the rounded faces of the guardians at the gate, then inspect the curves on the roof.',
    'sunwash':'Study the crowns of the palms, the outline of the dome and the spokes of the water wheel.',
    'mill':'Follow the axle out to the paddles and the small woven baskets that carry the tea leaves.',
    'lodge':'Look at the face of the clock under the gable and the exposed ends of the stacked logs.',
    'carp':'Trace the overlapping rows of scales across the rounded roof and along the fish suspended above it.',
    'barrel':'Compare the curvature of the wooden staves and the iron hoops beside the door.',
    'riad':'The strip of sunlight on the blue dome shows how the curve meets the stone rim.',
    'barn':'Look at the pulley above the hayloft and the boards that wrap around the grain silo.',
    'tide':'Follow the curled ends of the eaves past the hanging buoys and the chimney.',
    'moon':'Look over the porch where the cap lifts above the balcony. Follow the reflection across the two joins.',
    'perch':'Compare the ribs that divide the dome and the trim around the brass telescope.',
    'iron':'See how the round windows, the bell and the copper inlays sit against the curved walls.',
    'marker':'Look at the curves and the joins of the ornamental work at the entrance.',
}
details={
    'brow':'Brow','gold':'Gold sunburst','near':'Gate mask','quills':'Plumes','jets':'Eyes','rays':'Sun rays',
    'lip':'Lower jaw','top':'Crown','arch':'Entry arch','bed':'Flower bed','bed2':'Hanging garden',
    'scope':'Terrace','white':'Ice curtain','sheet':'Icicles','rime':'Ice cap','wind':'Spire','ribs':'Petal ribs',
    'palm':'Palm','rampart':'Rampart','plume':'Crown','court':'Courtyard','hall':'Great hall',
    'chin':'Chin','guardian':'Guardian','face':'Portrait','fern':'Roots','spine':'Spire',
    'sentinel':'Sentinel','legs':'Mangroves','scallop':'Shell','signal':'Belfry'
}

workshop={
    'hangar':('letter crest brim cart stripes door yard molding side back spire',
              'Follow the blue ribbons from the mail seal around the arch, then look at the painted mail cart.',
              dict(letter='Mail seal',crest='Crown',brim='Painted edge',cart='Mail cart',stripes='Inside the arch',molding='Front arch',spire='Lantern')),
    'prism':('lens gear axle sun shine roof door molding yard side',
             'Follow the brass rim and compare the way light spreads across each step of the blue lens.',
             dict(lens='Fresnel lens',gear='Glass ridges',axle='Axle',sun='Canopy',shine='Roof light',roof='Tower',molding='Gimbal')),
    'nocturne':('moon gold eclipse door entry side spire roof yard',
                'Trace the outline of the moon on the balcony, then follow the trim around the curved stage.',
                dict(moon='Moon crest',gold='Wall medallion',eclipse='Balcony',spire='Canopy',entry='Stage')),
    'camp0':('pot stand pack lane left right yard high',
             'Start at the kettle under the tripod. Look at the rolled edges of the cups and the tops of the tins.',
             dict(pot='Kettle',stand='Tea cups',pack='Tea tins')),
    'camp1':('sled goods2 left right yard lane high',
             'Look at the hardware and the shape of the painted handles on the snow equipment.',
             dict(sled='Handle',goods2='Painted post')),
    'camp2':('kite spire2 basket left right lane yard high',
             'Look up the striped parasol to the top of its pole, then down at the refreshments on the mat.',
             dict(kite='Parasol',spire2='Festival sweets',basket='Picnic')),
    'camp3':('side2 flag boats gate right yard high lane',
             'Trace the fish across the hanging sign and check the parcels at the foot of the booth.',
             dict(side2='Fish sign',flag='Banner',boats='Parcels')),
    'camp4':('press canvas load left right lane yard high',
             'Compare the outside edge of the painted wheel, the rolled awning and the cargo behind the stall.',
             dict(press='Painted wheel',canvas='Awning',load='Rolled cloth')),
    'camp5':('bottles rig work lane left gate right yard',
             'Look through the spokes of the wagon and at the pots on the shelves under cover.',
             dict(bottles='Wagon',rig='Shop shelves',work='Hives')),
    'camp6':('goods rim cart left lane gate yard high',
             'Compare the crystal points, the string of hanging ornaments and the pottery alongside.',
             dict(goods='Survey site',rim='Crystals',cart='Pottery')),
    'camp7':('canopy goods2 mark gate lane right left yard high',
             'Look for the rounded bottles around the fire and the colored glass hanging at the edge of camp.',
             dict(canopy='Campfire',goods2='Hanging lamps',mark='Work table')),
}

def project_name(kind,ed):
    places=names()
    if kind==-2:return 'Along the trails'
    if 0<=kind<8 or 20<=kind<28:return BUILDINGS[kind]
    if kind==9:return 'Sun Citadel'
    if 10<=kind<18:
        return ['Lantern Plaza','Beacon Hill','Koi Gardens','Night Market','Sunwash','Windward','Saltglass','Moon Steps'][kind-10]
    if 30<=kind<38:return HALLS[kind-30]
    if 40<=kind<48:return places['Forts'][kind-40]
    if 50<=kind<58:return places['Outliers' if ed else 'Heights'][kind-50]
    return places['Shops'][kind-60]

def metrics(tag):
    file=root/'Saved'/'QA'/(tag+'-model')/'Totals.csv'
    with file.open() as f:
        return {(int(q['kind']),int(q['edition'])):[int(q['faces']),int(q['normal_breaks']),int(q['panels'])]
                for q in csv.DictReader(f)}

def encode(job):
    tag,key,slot=job
    src=shots/tag/(key+'.png')
    dst=stills/(key+'-'+slot+'.webp')
    thumb=stills/(key+'.webp')
    with Image.open(src) as pic:
        assert pic.size==(1920,1080),src
        pic.verify()
    for file,options in [(dst,['-quality','94','-define','webp:use-sharp-yuv=true'])]+(
            [(thumb,['-resize','264x','-quality','85'])] if slot=='b' else []):
        if file.exists() and file.stat().st_mtime_ns>src.stat().st_mtime_ns:continue
        temp=file.with_suffix('.part.webp')
        subprocess.run(['magick',src,'-alpha','off','-strip',*options,temp],check=True,
                       env=dict(os.environ,MAGICK_THREAD_LIMIT='1'))
        temp.replace(file)

def crags(before,after,jobs,groups):
    paths=[shots/tag for tag in (before,after)]
    descriptions=[
        ('Snowcap · Slate fins','Follow the cracks between the blades of slate. Snow rests along the broken upper edges.'),
        ('Snowcap · The tor','Check the overhang from the beach, then zoom in on the snow. A blanket of snow now covers the points that used to poke through.'),
        ('Snowcap · Sunlit ridge','Look under the second outcrop in sunlight. The narrow edges catch the sky even at ground level.')]
    labels=('Crown','From the trail','Reverse','Drifts','From above','At arm’s length')
    groups[:]=[g for g in groups if not any(v[0].startswith('mesa') and v[0][4:].isdigit() for v in g['views'])]
    for i,(label,notes) in enumerate(descriptions):
        group=dict(name=label,notes=notes,kind=-5,edition=i,views=[],geometry=[])
        for j,name in enumerate(labels):
            item=f'mesa{i}{j}'
            for k,path in enumerate(paths):
                assert (path/(item+'.png')).is_file(),item
                jobs.append((path,item,'ab'[k]))
            group['views'].append([item,name])
        groups.append(group)


def publish(groups):
    data=json.dumps(groups,ensure_ascii=False,separators=(',',':'))
    html=Path(__file__).with_suffix('.html').read_text().replace('__WORKS__',data)
    (proof/'Carving.html').write_text(html)
    (stills/'viewer.js').write_text(Path(__file__).with_suffix('.js').read_text())
    (proof/'Validation'/'Island'/'Carving.json').write_text(json.dumps(groups,indent=1,ensure_ascii=False)+'\n')

def add_equipment(tag, jobs, groups):
    equipment=json.loads((proof/'Validation'/'Island'/'Equipment.json').read_text())
    assert equipment['source']==tag
    for part,title,notes,fields in (
        ('buggy','Snowcap buggy','Follow the highlight along the white front fender, then check where the blue spokes join the rim.',
            dict(front='Buggy',fender='Front fender',runner='Side view',nose='Nose',tread='Wheel',lamp='Headlamp',
                 quarter='Rear view',boot='Spare',seat='Cabin',guard='Roll bar',dash='Dashboard',wheel='Steering wheel')),
        ('maul','Tidebreaker','Follow the curl of the brass inlay on the striking face and the collar below the red head.',
            dict(shell='Hammerhead',hammer='Tidebreaker',head='Striking face',jewel='Inlay',crown='Top fin',collar='Collar',grip='Handle',butt='Base')),
        ('coffer','Shell chest','Look along the golden ribs of the shell and the curved handles under the rim.',
            dict(closed='Chest',edge='Rim',wheel='Clasp',shell='Flutes',gold='Crown',handle='Handle',lock='Helm')),
        ('open','Open chest','The shell folds back into a fan. Follow its outline and the curve of the tray inside.',
            dict(full='Open chest',shell='Inside the fan',inside='Cradle',lamps='Side view',back='Hinge'))):
        pre,post=(equipment[k][part] for k in ('before','after'))
        if pre==post:continue
        values=[[p['total'][k] for k in ('triangles','normal_breaks','sections')] for p in (pre,post)]
        group=dict(name=title,notes=notes,kind=-3,edition=0,views=[],geometry=values)
        for field,label in fields.items():
            item=part+'_'+field
            jobs.extend([('objectref02',item,'a'),(tag,item,'b')])
            group['views'].append([item,label])
        groups.append(group)


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--crags',nargs=2,metavar=('BEFORE','AFTER'),help='Two Snowcap surveys with the mesawall plan')
    parser.add_argument('--append',action='store_true',help='Update selected comparisons in the current atlas')
    parser.add_argument('--extend',action='store_true')
    parser.add_argument('--forts',action='store_true')
    parser.add_argument('--homes',action='store_true')
    parser.add_argument('--guild',action='store_true')
    parser.add_argument('--shore',nargs=2,metavar=('BEFORE','AFTER'),help='Littoral survey tags at the two placements')
    parser.add_argument('--fair',action='store_true')
    parser.add_argument('--goods',metavar='SHOT_SET',help='-NightStillLife chest drops, compared to shelfref02')
    parser.add_argument('--equipment',metavar='SHOT_SET',help='-NightStillLife equipment capture, compared to objectref02')
    parser.add_argument('--gate',metavar='SHOT_SET',help='Rainspire mask and gate views with matching model totals')
    parser.add_argument('--images-only',action='store_true')
    args=parser.parse_args()
    stills.mkdir(exist_ok=True)
    if args.append:
        if not args.crags and not args.equipment:parser.error('--append needs --crags or --equipment')
        groups=json.loads((proof/'Validation'/'Island'/'Carving.json').read_text())
        jobs=[]
        if args.crags:crags(*args.crags,jobs,groups)
        if args.equipment:
            update=[]
            add_equipment(args.equipment,jobs,update)
            for revised in update:
                prior=[i for i,entry in enumerate(groups) if entry['name']==revised['name']]
                if prior:
                    i,=prior
                    assert groups[i]['views']==revised['views']
                    groups[i]=revised
                else:
                    groups.append(revised)
        with ThreadPoolExecutor(max_workers=4) as pool:list(pool.map(encode,jobs))
        if not args.images_only:publish(groups)
        print(len(groups),'locations',sum(len(g['views']) for g in groups),'matched views')
        return
    pairs={'artnew':(before,initial),'rainsecond':(before,initial)}
    groups=[]
    plans=dict(series)
    if args.gate:
        reference,_,fields=plans['rain']
        plans['rain']=(reference,args.gate,fields)
        pairs[args.gate]=(reference,args.gate)
    if args.extend:
        plans.update(extra)
        for r in range(8):
            plans['marker'+str(r)]=('crystalbase','crystalnew','0 1')
        pairs['crystalnew']=(initial,'crystalnew')
    if args.forts:
        plans.update(forts)
        pairs['belfrynew']=('belfrybase','belfrynew')
        pairs['pearlfinal']=('belfrybase','pearlfinal')
    if args.fair:
        plans.update(fair)
        pairs['fairnew']=('carved07','belfrynew')
        pairs['stallnew']=('pearlfinal','stallnew')
    if args.homes:
        plans.update({key:('oldhomes','homesteadnew',angles) for key,angles in homes.items()})
        pairs['homesteadnew']=('homesteadbase','homesteadnew')
    if args.guild:
        for key,(angles,note,_) in workshop.items():
            plans[key]=('guildprior','guildnew',angles)
            captions[key]=note
        pairs['guildnew']=('guildbase','guildnew')
    tables={k:metrics(k) for nameset in pairs.values() for k in nameset}
    jobs=[]
    for head,(a,b,angles) in plans.items():
        marker=head.startswith('marker')
        if head=='trails':
            kind,edition=-2,0
            labels=road_names
        elif marker:
            region=int(head[-1])
            kind,edition=40+region,0
            labels={'0':'Gate detail','1':'At the entrance'}
        else:
            kind,edition,positions=GROUPS[head]
            assert set(angles.split())<=set(x[0] for x in positions)
            labels=dict(details)
            if head in workshop:
                labels.update(lane='Approach',gate='Turnaround',left='Left side',right='Right side',yard='Overview',
                              high='Bird’s eye',door='Entrance',back='Rear',side='Side wall')
                labels.update(workshop[head][2])
            if head in homes:
                labels.update(door='Entrance',yard='Street view',**home_labels[head])
            if head in markets:labels.update(mast='Lights',shelf='Display',shop='Front',gable='Windows',ridge='Roof',sign='Sign',ledge='Awning')
            if head=='solar':labels.update(dial='Clock',gears='Hands',scope='Telescope',turret='Windows',porch='Gatehouse')
            if head=='stage':labels.update(face='Eye sockets',foil='Mask',crest='Roof tip',roll='Fringe')
            if head=='antler':labels.update(fang='Gable',star='Snow crystal',pair='Antlers',peak='Ridge')
            if head=='copper':labels.update(ring='Rim',yard='Awning')
            if head=='abbey':labels.update(bellows='Bell rim',spire='Belfry',malt='Cellar')
            if head=='ember':labels.update(grounds='Gate',way='Arch',walk='Eaves')
            if head=='swamp':labels.update(lantern='Gabled roof',roof='Mast',porch='Porch carving')
            if head=='bright':labels.update(base='Plinth',signal='Tower',stone='Crystal')
            if edition is None:
                edition=next(v[6] for v in plots() if v[5]==kind)
        title=project_name(kind,edition)
        if marker:title+=' · Approach'
        key=(kind,edition)
        stats=[]
        if not marker and b in pairs:
            source,target=[tables[name] for name in pairs[b]]
            if key in source and key in target:
                stats=[source[key],target[key]]
        group=dict(name=title,notes=captions['marker' if marker else head],kind=kind,
                   edition=edition,views=[],geometry=stats)
        for field in angles.split():
            item=('marker_'+head[-1] if marker else head+'_')+field
            jobs.extend([(a,item,'a'),(b,item,'b')])
            group['views'].append([item,labels.get(field,field.title())])
        groups.append(group)
    if args.equipment:add_equipment(args.equipment,jobs,groups)
    if args.goods:
        goods=json.loads((proof/'Validation'/'Island'/'Goods.json').read_text())
        assert goods['source']==args.goods
        for part,title,notes in (
            ('tonic','Tonic','Look at the edge of the green glass and the brass ring just below the stopper.'),
            ('armor','Armor shield','Follow the turquoise ribs as they meet behind the gold pin at the tip.'),
            ('ammo','Ammo cells','Look at how the dark metal tray turns each corner. The three yellow cells sit behind its raised edge.')):
            pre,post=(goods[k][part] for k in ('before','after'))
            assert pre!=post
            values=[[p['total'][k] for k in ('triangles','normal_breaks','sections')] for p in (pre,post)]
            group=dict(name=title,notes=notes,kind=-3,edition=0,views=[],geometry=values)
            fields=dict(face='Front',turn='Three-quarter view',reverse='Back',top='From above',seal='Cap',edge='Side view')
            for field,label in fields.items():
                item=part+'_'+field
                jobs.extend([('shelfref02',item,'a'),(args.goods,item,'b')])
                group['views'].append([item,label])
            groups.append(group)
    if args.shore:
        from littoral import album
        album(*args.shore,jobs,groups)
    if args.crags:crags(*args.crags,jobs,groups)
    assert len(set(q[1] for q in jobs))*2==len(jobs)
    with ThreadPoolExecutor(max_workers=4) as pool:list(pool.map(encode,jobs))
    if not args.images_only:
        publish(groups)
    print(len(groups),'locations',len(jobs)//2,'matched views')

if __name__=='__main__':main()
