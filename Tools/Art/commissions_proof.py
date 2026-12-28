"""Publish matched 0.3.16 and 0.3.17 captures. Camera plans are in commissions.py."""
from argparse import ArgumentParser
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import subprocess
from PIL import Image

from carving import metrics
from commissions import plot,root

PROOF=root/"Proof"
SAVED=root/"Saved"
STILLS=PROOF/"Landmarks"
TOOLS=Path(__file__).parent
# Use the exact same fixed cameras. Omit a few survey views pointing
# into roof snow, nearby trees or the back of a wall in either build.
TOUR=[
 (42,"Rainspire","rain_brow gold quills rays jets near gate arch lip inside angle shrine rampart top",
  "The sunbird’s feathers now have curved vanes and raised gold ribs. The bronze bands under the arch run through nine separate stones."),
 (52,"Petal Warden","petal_face crown walk chest back warden_face brow gate court crown sentinel",
  "Look along the eyelids and the edges of the stone lips. From the foot of the statue you can follow the necklace around to the carved disk on the back."),
 (51,"Icebell Falls","fall_white ledge sheet pool grotto spire",
  "Trace the separate ribbons of ice into the pool. Narrow icicles hang in the gaps above the passage through the falls."),
 (31,"Aerie","optic_glass wheel scale inside door sky perch_glass dome roof spire upper star yard",
  "The telescope has a graduated dial, a brass wheel and a curved lens. Step inside the dome to see the star chart above the eyepiece."),
 (11,"Beacon Hill","beacon_light mid high lantern",
  "The lighthouse lantern sits in a brass cage over a scalloped base. From above you can see how the galleries connect to the surrounding rooftops."),
 (None,"Beacon Hill · Freight","case1_strap case0_group top edge over case1_group top edge case2_group top strap edge over",
  "Each lid sits above the crate’s frame. The angled boards, slotted studs and rolled iron straps separate in the light as the camera moves around the stack."),
 (41,"Frosthorn","antler_pair fang crown gate court hall count_glass hearth books balance horns",
  "Compare the curves of the antlers above the gable. Inside, look up at the panes of the rose window, then down at the scales and stacks of coins."),
 (1,"Snowcap lodge","lodge_gables clock door lantern yard lobby entry molding side",
  "The clock sits under a snow-covered gable. Pine garlands run above the door and warm light reaches the edge of the hearth."),
 (33,"Foundry","iron_light door disc rim roof spire side yard beams",
  "The roundels now sit in raised bezels on the curved wall. The brass ribs meet at small bosses as they climb the dome."),
 (43,"Coppergate","copper_gate pier toll tower yard basin spray ring",
  "Follow the alternating stones around the gate, then look back from the plaza at the archways and brick piers."),
 (54,"Wrung Arch","strand_skyline shoulder loop saddle underside bridge",
  "Twisted bands of sandstone share the curve of the arch. Look up from the path to see the rock between the seams."),
 (44,"Miraj","miraj_sign shop awning carpets inside high silks_entry portal loft",
  "The camel relief sits over a glazed arch. Walk through the doorway to see the hanging rugs, saddle racks and decorated rafters."),
 (47,"Bayou boathouse","skiff_roof loft tools",
  "From the water, look at the carved trim around the gable. The loft has exposed rafters, a pulley and a boat under repair."),
 (63,"Bonbon","sweets_store porch roof sweet",
  "The striped canopy curls over the storefront. The upper gallery gives a closer look at the candy trim and the roof ornaments."),
 (64,"Cobalt Pottery","glaze_tiles street jars roof",
  "Look at the painted tiles across the arcade, then follow the outdoor stairs to the sunshade. The glazed pots are visible from inside the shop."),
 (66,"Cutglass","cut_front pearls shell patio house crown",
  "Look through the gallery to the pearl in its stand. The same blue and violet glass runs up the sides of the roof lantern."),
]
TITLES={"rain_brow":"Sunbird","rain_rays":"Beak","rain_quills":"Feather edges","rain_gold":"Sun disk","rain_jets":"Water spouts",
        "petal_walk":"Under the hands","petal_chest":"Pendant","petal_back":"Medallion","warden_brow":"Eyelids",
        "optic_glass":"Objective lens","optic_wheel":"Focus wheel","optic_scale":"Inclination dial","optic_sky":"From the slope","optic_inside":"Star chart",
        "count_books":"Counting table","count_balance":"Scales","count_glass":"Rose window","count_hearth":"Hanging bell",
        "fall_white":"Twin curtains","fall_sheet":"Icicles","fall_grotto":"Behind the falls","fall_spire":"Headwaters",
        "beacon_light":"Lantern cage","beacon_mid":"Shingles","beacon_high":"Upper gallery","beacon_lantern":"Brass ribs",
        "lodge_lantern":"Log ends","lodge_lobby":"Hearth","lodge_molding":"Balcony",
        "copper_pier":"Brick piers","iron_light":"Bell","iron_rim":"Roundel","miraj_sign":"Caravan frieze",
        "miraj_carpets":"Threshold","strand_bridge":"Through the arch","strand_loop":"Reverse",
        "glaze_jars":"Jar shelf","sweets_sweet":"Under the stairs","cut_pearls":"Display case","cut_shell":"Pearl"}


def codes(spec):
    for word in spec.split():
        if "_" in word:head,tail=word.split("_",1)
        else:tail=word
        key=head+'_'+tail
        if head.startswith('case'):
            title=['West','Centre','East'][int(head[-1])]+' · '+dict(group='Stack',over='Upper lid',top='Lid',strap='Binding',edge='Edge')[tail]
        else:title=TITLES.get(key,tail.capitalize())
        yield [key,title]


def encode(job):
    key,src,version=job
    opt=dict(os.environ,MAGICK_THREAD_LIMIT='1')
    with Image.open(src) as pic:
        assert pic.size==(1600,900),src
        pic.verify()
    for name,quality in [(key+'-'+version,94)]+([(key,85)] if version=='b' else []):
        dst=STILLS/(name+'.webp')
        if dst.exists() and dst.stat().st_mtime_ns>src.stat().st_mtime_ns:continue
        tmp=dst.with_suffix('.part.webp')
        size=['-resize','264x'] if key==name else ['-define','webp:use-sharp-yuv=true']
        subprocess.run(['magick',src,'-alpha','off','-strip',*size,'-quality',str(quality),tmp],
                       check=True,env=opt)
        tmp.replace(dst)


def main():
    p=ArgumentParser(description=__doc__)
    p.add_argument('--reference',type=Path,default=SAVED/'QA/Look316/Saved')
    p.add_argument('--current',nargs=5,default=['guild317a','detail317a','cargo317g','agate317h','stoneview317i'])
    p.add_argument('--old',nargs=4,default=['guildref316','detailref316','cargoref316','stoneref316'])
    p.add_argument('--model',nargs=2,default=['stonebase316','agate317h'])
    p.add_argument('--rock',type=int,choices=[0,2],default=2)
    p.add_argument('--threads',type=int,default=3)
    p.add_argument('--check-only',action='store_true')
    args=p.parse_args()
    STILLS.mkdir(exist_ok=True)
    left,right=map(metrics,args.model)
    groups=[]
    jobs=[]
    for kind,name,spec,note in TOUR:
        views=list(codes(spec))
        if kind is not None:
            ed=plot(kind)[-1]
            k=kind,ed
            geometry=[left[k],right[k]]
            assert left[k][-1]==right[k][-1] and right[k][0]<=8*left[k][0],(name,geometry)
        else:ed,geometry=0,[]
        groups.append(dict(name=name,notes=note,kind=kind or -2,edition=ed,views=views,geometry=geometry))
        for key,title in views:
            i=2 if key.startswith("case") else int(key.split('_')[0] in ['optic','miraj','petal','strand'])
            a=args.reference/'Shots'/args.old[i]/(key+'.png')
            b=SAVED/'Shots'/args.current[3 if key.startswith("rain_") else i]/(key+'.png')
            jobs.extend([(key,a,'a'),(key,b,'b')])
    if args.rock is not None:
        j=args.rock
        views=[[f'mesa{j}{n}',label] for n,label in enumerate(['Crown','From the trail','Reverse','Drifts','From above','At arm’s length'])]
        groups.insert(8,dict(name="Snowcap · Slate fins",notes="The snow on the crag rests in separate shelves. Look underneath each shelf for patches of exposed slate, broken edges and loose stones.",kind=-5,edition=j,views=views,geometry=[]))
        for key,_ in views:
            jobs.extend([(key,args.reference/'Shots'/args.old[-1]/(key+'.png'),'a'),
                         (key,SAVED/'Shots'/args.current[-1]/(key+'.png'),'b')])
    assert len({g['name'] for g in groups})==len(groups)
    assert len(set(k for k,_,_ in jobs))*2==len(jobs)
    for key,path,_ in jobs:assert path.exists(),(key,path)
    print(len(groups),'subjects',len(jobs)//2,'paired views',flush=True)
    if args.check_only:return
    with ThreadPoolExecutor(max_workers=args.threads) as pool:list(pool.map(encode,jobs))
    data=json.dumps(groups,ensure_ascii=False,separators=(',',':'))
    def template(extension):
        return ((TOOLS/('carving.'+extension)).read_text().replace('Carving/','Landmarks/')
          .replace('Island carvings','Island landmarks').replace('>Before<','>0.3.16<').replace('>After<','>0.3.17<')
          .replace('1920 × 1080','1600 × 900').replace('The model counts cover the whole location.',
               'Counts cover the whole location, including its attached decoration.')
          .replace('Lookouts.html">Island guide','Carving.html">Earlier studies'))
    (STILLS/'viewer.js').write_text(template('js'))
    (PROOF/'Landmarks.html').write_text(template('html').replace('__WORKS__',data))
    (PROOF/'Validation/Island/Landmarks.json').write_text(json.dumps(groups,indent=1,ensure_ascii=False)+'\n')


if __name__=='__main__':
    main()
