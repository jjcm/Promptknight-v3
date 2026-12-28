"""Registered building details added since 0.3.17. Use --plan before changing the models."""
from argparse import ArgumentParser
from concurrent.futures import ThreadPoolExecutor
from math import radians, cos, sin
import json
import commissions_proof as book
from commissions import plot, camera
from carving import metrics

TOOLS=book.TOOLS
SHOTS=book.SAVED/'Shots'
book.STILLS=book.PROOF/'Details'

# Each group lists the survey plan first and the closer angles second.
PAIRS={
    'spires': ('pearlref319a','precious322a','pillar322b'),
    'flats': ('brocaderef320a','precious322a','pillar322b'),
    'satin': ('satinref320a','satin321a','satin321a'),
    'trim': ('satinextraref320a','satinextra321a','satin321a'),
    'chime': ('chimeref320a','chime321a','satin321a'),
    'volume': ('brocaderef317a','brocade321a','satin321a'),
    'pearls': ('pearlref319a','pearl320a','pearl320a'),
    'inlay': ('brocaderef320a','brocade320a','pearl320a'),
    'brocade': ('brocaderef317a','brocade318a','hand318a'),
    'hand': ('handref317a','hand318a','hand318a'),
    'troupe': ('trouperef317a','troupe319a','jewel319a'),
    'jewels': ('jewelref318a','jewel319a','jewel319a'),
}
SITES=[
    (45,'Barley Abbey',
     'Pick out the two rows of pointed slates beneath the dormer. Follow the copper bell up to its wheel, then follow the rope down through the floor. On the ground level the old cracked bell has a much greener finish.',
     [('satin','barley','dormer bells wheel spout vane'),('chime','barley','hip louvres waist loft sheave pier rope crack'),('trim','barley','beast weather'),('volume','abbey','bell spire')]),
    (40,'Emberhall',
     'A bronze lantern hangs under each corner of the lookout. Look for the same flame at the end of the roof ridge and on the canopy over the door. The bars behind it belong to the lantern room at the top of the keep.',
     [('trim','fire','skirt altar copper gate flank'),('satin','fire','gable lantern ridge eave cage finial'),('volume','ember','roof deck')]),
    (46,'Opalguard',
     'Gold ribs cup the two halves of the beacon. Stand on the lookout and look up past the hanging crystals. The shapes repeat on the pier caps and along the parapet facing the sea.',
     [('satin','opal','approach lookout bail bearing shoe stone parapet pennant'),('trim','opal','gleam apex cove bridge'),('volume','bright','signal')]),
    (47,'Tide fort',
     'Two guardians flank the gate in Moonlit Marsh. The tusks curl up past the gold bands to the little ridges along each cheek. Walk underneath to see how each carving sits against the stonework.',
     [('pearls','reef','figurehead gate cheek ivory'),('inlay','swamp','guardian gate')]),
    (56,'Salt bridge',
     'Small fans of salt trace the seams high on the purple spires. Follow the bands of colour from the waterline to the tips, then look under the bridge for two larger fans of crystal.',
     [('spires','salt','spires fans bridge overview pools'),('flats','glass','shards rainbow bridge low')]),
    (36,'Prism observatory',
     'The turquoise lens turns on two jeweled bearings. Follow the rings through the brass braces and find the same pattern on the compass underfoot.',
     [('pearls','solaris','lens fans compass iris kiln silhouette'),('inlay','prism','gear axle molding roof beams')]),
    (9,'Sun Citadel',
     'The clockmaker set Roman numerals into four ivory dials. Stand below the clock on the terrace to see the pinion between the two brass gears, then look up to the cast bell above the hands.',
     [('jewels','hour','dial tower gear bell dome pier'),('troupe','solar','crown gears')]),
    (57,'Drowned Coil',
     'A double eyelid wraps around each amber eye. Look up at the spiral from inside the jaws, then follow the shell past the lily reliefs to the seat of the pearl.',
     [('jewels','coil','eye jaws shell pearl relief'),('troupe','marsh','eye teeth fern')]),
    (30,'The Playhouse',
     'Pass through the smile under the lacquered cheeks. Beyond the door, look up at the gathered curtains and the curling row of sea foam above the players.',
     [('jewels','mask','face eye door swags wave'),('troupe','stage','foil theatre crest eye wave')]),
    (32,'Orchid baths',
     'Look along the thin gold veins of the petals. The fan above the entrance carries the flower motif indoors, where a little brass spout feeds the bath.',
     [('hand','spa','crown dome fan bath ceiling wing'),('brocade','bloom','pond vein petals')]),
    (35,'Air mail hangar',
     'A pair of goggles sits on the parcel by the runway. Follow the painted wings of the postmark up to the basket underneath the balloon.',
     [('hand','flight','parcel front crest entry deck balloon'),('brocade','hangar','letter cart upper brim')]),
    (37,'Nocturne hall',
     'The pipes of the organ split at the brass arch. Look up from the music gallery to see the rosette in the ceiling and the crescent above the roof.',
     [('hand','moonhall','gallery entrance organ moon ceiling roof'),('brocade','nocturne','door back eclipse yard')]),
]

def plan(name):
    groups=json.loads((TOOLS/(name+'.json')).read_text())
    lines=[]
    for group,(kind,shots) in groups.items():
        location=plot(kind)
        for key,eye,*args in shots:
            if len(args)==3:
                yaw,pitch,fov=args
                t,p=map(radians,(yaw,pitch))
                aim=[a+100*b for a,b in zip(eye,[cos(t)*cos(p),sin(t)*cos(p),sin(p)])]
            else:aim,fov=args
            lines.append(camera(group+'_'+key,location,eye,aim,fov))
    assert len(set(s.split(',')[0] for s in lines))==len(lines)
    folder=book.SAVED/'Views'
    folder.mkdir(exist_ok=True)
    (folder/(name+'.csv')).write_text('\n'.join(lines)+'\n')
    print(name,len(lines),'views')

def build(check_only,threads):
    book.STILLS.mkdir(exist_ok=True)
    original=metrics('brocadebase317')
    after={tag:metrics(tag) for _,_,tag in set(PAIRS.values())}
    groups=[]
    jobs=[]
    keys=set()
    for kind,title,note,studies in SITES:
        edition=plot(kind)[-1]
        k=kind,edition
        views=[]
        models={PAIRS[which][2] for which,_,_ in studies}
        assert len(models)==1
        geometry=[original[k],after[models.pop()][k]]
        a,b=geometry
        assert a[-1]==b[-1] and a[0]<b[0]<=8*a[0],(title,geometry)
        for which,group,sequence in studies:
            old,new,_=PAIRS[which]
            for name in sequence.split():
                key=group+'_'+name
                assert key not in keys
                keys.add(key)
                views.append([key,name.replace('-',' ').capitalize()])
                for tag,slot in [(old,'a'),(new,'b')]:
                    path=SHOTS/tag/(key+'.png')
                    assert path.is_file(),path
                    jobs.append((key,path,slot))
        groups.append(dict(name=title,notes=note,kind=kind,edition=edition,views=views,geometry=geometry))
        print(title,len(views),round(b[0]/a[0],3),'x',a[-1],'panels')
    print(len(groups),'sites',len(keys),'pairs')
    if check_only:return
    with ThreadPoolExecutor(max_workers=threads) as pool:list(pool.map(book.encode,jobs))
    data=json.dumps(groups,ensure_ascii=False,separators=(',',':'))
    def template(extension):
        return ((TOOLS/('carving.'+extension)).read_text().replace('Carving/','Details/')
          .replace('Carving folder','Details folder').replace('Island carvings','Island details')
          .replace('1920 × 1080','1600 × 900')
          .replace('The model counts cover the whole location.',
                   'Compare the original 0.3.17 models with the latest detail pass. Counts cover each entire location.')
          .replace('Lookouts.html">Island guide','Landmarks.html">Earlier studies'))
    (book.STILLS/'viewer.js').write_text(template('js'))
    (book.PROOF/'Details.html').write_text(template('html').replace('__WORKS__',data))
    (book.PROOF/'Validation/Island/Details.json').write_text(json.dumps(groups,indent=1,ensure_ascii=False)+'\n')

if __name__=='__main__':
    p=ArgumentParser(description=__doc__)
    p.add_argument('--plan',choices=['detail_views','jewel_views','pearl_views','satin_views','trim_views','chime_views'])
    p.add_argument('--threads',type=int,default=3)
    p.add_argument('--check-only',action='store_true')
    args=p.parse_args()
    if args.plan:plan(args.plan)
    else:build(args.check_only,args.threads)
