"""Compare full 100-player rounds, with a street view of the first chest chosen by each rival."""
import argparse, json, re, statistics
from flight_checks import study,compare,METRICS,CONTACTS
from flight_map import PROOF,VALIDATION,DIR,pack,compact,WIDTH
from opener import HERE
from collections import defaultdict

def axis(dx,dy):
    return [round((WIDTH/2+dy)/10),round((WIDTH/2-dx)/10)]

def buildings():
    raw=(PROOF/'Rooms.html').read_text().partition('const data=')[2]
    book=json.JSONDecoder().raw_decode(raw)[0]
    assert book['half']*2==WIDTH
    rooms={}
    parts={}
    for row in book['buildings'].values():
        x,y=row['x'],row['y']
        for r in row['rooms']:
            rooms[r['id']]=axis(x+r['pos'][0],y+r['pos'][1])
        if row['guaranteed']:
            for typ,panel,hp,*p in row['floors'][0]['shape']:
                if panel in parts:continue
                xy=[axis(x+a,y+b) for a,b in zip(p[::2],p[1::2])]
                parts[panel]=[typ,*sum(xy,[])]
    assert sorted(rooms)==list(range(836))
    return rooms,list(parts.values())

def collect(tag,rooms):
    log=(HERE/'Saved'/(tag+'.log')).read_text()
    run,trace=study(tag,100)
    assert run['route'] is None and len(trace[0][-1])==100 and trace[0][0]<1.2
    assert '100 contestants,' in log and '0 loose pickups.' in log
    assert run['plans']==99 and run['landed']==99
    run['route']=18
    run['chests']=int(re.search(r'Night drop. 100 contestants, (\d+) sealed',log)[1])
    start=float(re.search(r'Night journey ([\d.]+)',log)[1])
    info=defaultdict(dict)
    for who,room,home,x,y in re.findall(r'Night approach guest_(\d+) (\d+) (-?\d+) (-?\d+) (-?\d+) ',log):
        d=info[int(who)]
        d.update(room=int(room),door=axis(int(x),int(y)),chest=rooms[int(room)])
    for who,t in re.findall(r'Night touchdown guest_(\d+) ([\d.]+)',log):
        info[int(who)]['touch']=float(t)
    for who,r in re.findall(r'Night entry guest_(\d+) (\d+) ',log):
        info[int(who)].setdefault('first',int(r))
    for who,t in re.findall(r'Night first weapon guest_(\d+) ([\d.]+)',log):
        d=info[int(who)]
        d.setdefault('gun',round(float(t)-d['touch'],3))
    assert sorted(info)==list(range(1,100))
    for d in info.values():
        assert 'touch' in d and 'room' in d
        d['touch']=round(d['touch']-start,3)
    run['followed']=sum(v.get('first')==v['room'] for v in info.values()) if 'Night entry guest_' in log else None
    return run,dict(end=run['duration'],frames=pack(trace),intents=info)

def publish(first,second,letters,preview):
    rooms,buildings_data=buildings()
    out=HERE/'Saved/QA/Opening' if preview else PROOF
    folder=out/'Solo'
    validation=out/'Validation/Island'
    folder.mkdir(parents=True,exist_ok=True)
    validation.mkdir(parents=True,exist_ok=True)
    series=defaultdict(dict)
    groups={}
    keys=METRICS+CONTACTS+['guns','guns30','distinctChests','distinctHouses','medianGear','chests']
    for number,prefix in [(318,first),(319,second)]:
        samples=[]
        for letter in letters:
            run,frames=collect(prefix+letter,rooms)
            seed=run['seed']
            assert number not in series[seed]
            series[seed][number]=frames
            samples.append(run)
        groups[str(number)]=dict(
            median={k:round(statistics.median(r[k] for r in samples),3) for k in keys},
            mean={k:round(statistics.mean(r[k] for r in samples),3) for k in keys},
            runs=samples)
    data=compare(groups)
    data.update(sampleCount=len(series),primary=319,
      setup='Two full-length Solo matches for each seed, with 100 contestants, 18 districts and 99 server bots. The two sets use the previous and revised entrance timers. Each runs at 30 Hz, normal time, on a separate test profile.',
      seconds='Times run from the first deployment sample except for the time to the first gun, which starts at touchdown. Only bots that acquired a firearm count toward medianGear.',
      limitations='One-second samples miss some shots. Positions interpolate. Floor outlines show the original ground floor, including rooms that might later be destroyed. The intended chest is a plan, not a reservation.')
    data['terms'].update(guns='Number of bots to obtain their first firearm at any time.',
       followed='First recorded interior route used the planned chest. First-route logging was added with the revised timer.',
       distinctChests='Distinct closed chests in the 99 landing plans.',chests='Sealed chests at drop.',
       distinctHouses='Buildings in the initial plans, excluding roadside chests.')
    (validation/'SoloOpening.json').write_text(json.dumps(data,indent=1)+'\n')
    for seed,pair in series.items():
        assert set(pair)=={318,319}
        same=sum(v['room']==pair[319]['intents'][i]['room'] for i,v in pair[318]['intents'].items())
        print('seed',seed,'same planned rooms',same,'of 99')
        (folder/f'{seed}.js').write_text(f'window.loadFlights({seed},{compact(pair)})\n')
    (folder/'buildings.js').write_text('window.streets='+compact(buildings_data)+'\n')
    meta=dict(seeds=list(series),routes=[318,319],selected=319,field=100,size=round(WIDTH/10),
       labels={318:'Before',319:'After'},folder='Solo',street=True,
       columns=[['Armed in 15s','guns15'],['First gun','medianGear'],['Alive at 1m','after60'],
                ['Alive at 2m','after120'],['Alive at 6m','after360'],['Alive at 9m','after540']],
       metrics={n:g['median'] for n,g in groups.items()})
    page=(DIR/'flights.html').read_text().replace('__META__',compact(meta)).replace('__REPORT__','SoloOpening')
    for a,b in [
        ('The drop','Solo 100'),
        ('One island, 31 bots and a test pilot. Watch how the number of landing areas changes the first fights and the final circle.',
         'Follow 99 bots and one test pilot. Watch the first few seconds after landing to see how a new timer helps rivals find their chosen chest.'),
        ('Compare with<select id="route" aria-label="Comparison landing areas"></select>',
         'Street view<select id="focus" aria-label="Follow a bot"><option value="0">Whole island</option></select><select id="route" hidden aria-label="Comparison" style="display:none"></select>'),
        ('Five landing areas','Original timer'),('Wider landing pattern','Revised timer'),
        ('5 areas','Before'),('>32<','>100<'),('>Time from drop<','>Measure<'),('Field size','First fights'),
        ('Select a dot to follow a route. Drag the chart to seek. The lines show how many players remain in the two rounds above.',
         'Pick a bot to zoom in. The dashed line joins the planned entrance and chest. Press Esc for the island. The chart tracks survivors.'),
        ('Flights/viewer.js','Solo/viewer.js'),
        ('<script>window.flightData=','<script src="Solo/buildings.js"></script><script>window.flightData='),
        ('Recorded in Unreal at one sample per second.','Recorded at 1 Hz in Unreal. The first gun time is the median among armed bots, measured from landing.'),
        ('Quiet spells count the seconds without gunfire after the two-minute mark. Short exchanges can be missed.',
         'The bot view shows original ground floor walls. Upstairs movement can cross them. Short exchanges can be missed.'),
        ('<a href="Outing.html">Watch a match','<a href="Rooms.html">Floor plans')]:
        assert a in page,a
        page=page.replace(a,b)
    if preview:page=page.replace('<head>','<head><base href="'+PROOF.as_uri()+'/">').replace('src="Solo/',f'src="{folder.as_uri()}/')
    js=(DIR/'flights.js').read_text().replace("map.onload=paint;",(DIR/'landing_close.js').read_text()+"\nmap.onload=paint;")
    if preview:js=js.replace("(meta.folder||'Flights')",repr(folder.as_uri()))
    (folder/'viewer.js').write_text(js)
    (out/'Solo.html').write_text(page)
    print(len(series),'pairs in',out)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--before',default='bastion318')
    p.add_argument('--after',default='gate319')
    p.add_argument('--letters',default='abcdefgh')
    p.add_argument('--preview',action='store_true')
    a=p.parse_args()
    publish(a.before,a.after,a.letters,a.preview)
