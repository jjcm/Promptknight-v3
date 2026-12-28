"""Build the local, script-free data file for the interactive Unreal review."""
import argparse,csv,hashlib,json,statistics,struct,re
from pathlib import Path

ROOT=Path(__file__).resolve().parents[2]
ART=ROOT/'Art'
PROOF=ROOT/'Proof'
REPORTS=PROOF/'Validation'
NOTES={
    'sol':('Armored knight','local','The helmet, mail and shoulder plates keep a strong silhouette. The local model has convincing hammered silver. Meshy preserves more of the gold trim.'),
    'sumi':('Octopus','local','Meshy produced eight distinct arms on its first pass. The local mesh needed a repair at the rear web to remove an extra branch. Watch the front two arms close around the grips.'),
    'dash':('Corgi','local','The local model retains the scruffy chest fur and upright ears. Meshy separates the turquoise harness more clearly. The shoulder mount leaves all four paws free.'),
    'kiko':('School kid','local','The local model keeps the round backpack and chunky red shoes. Meshy has more sculpted eyes. The sleeves and shoulders show the biggest difference under a two-handed hold.'),
    'kite':('Flying manta','local','Meshy retains the single tapering tail and crisp spots on the fins. The local reconstruction split the tail. The blaster hangs from a gimbal below the body.')
}
def read(p):return json.loads(p.read_text('utf8'))

def gltf(path):
    with path.open('rb') as f:
        magic,version,n,k,kind=struct.unpack('<4sIIII',f.read(20))
        assert magic==b'glTF' and version==2 and path.stat().st_size==n
        doc=json.loads(f.read(k))
    triangle_count=lambda primitive:doc['accessors'][primitive['indices']]['count']//3
    body=sum(map(triangle_count,doc['meshes'][0]['primitives']))
    total=sum(triangle_count(piece) for m in doc['meshes'] for piece in m['primitives'])
    return body,total

def digest(path):
    with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()

def measures(key):
    meta=lambda name:read(REPORTS/name/(key+'.json'))
    tracks=meta("Bundles")
    source=meta("Clips")
    verify=meta("GLB")
    preview=meta('Blender')
    motion=meta('Motion')
    surface=meta("Surface")
    assert tracks['sha256']==source['bundle_sha256']==digest(ROOT/'Content/Wardrobe'/(key+'.pns'))
    assert surface['accepted'] and source['takes']==36 and not tracks['fallback']
    assert len(set(motion)&set(tracks['tracks'])&set(preview['tracks']))==51
    assert verify['issues']['numErrors']==verify['issues']['numWarnings']==0
    assert set(e['film'] for e in source['films'].values())==set(e['digest'] for e in tracks['tracks'].values())
    action=[v['edge_length_ratio']['p99'] for v in motion.values()]
    form=tracks['form']
    origin=ART/'Rigs'/(key+'.glb')
    return dict(skin=key,title=tracks['title'],bones=tracks['bones'],triangles=gltf(origin)[0],
            clips=len(motion),takes=source['takes'],samples=source['samples'],
            megabytes=round(tracks['bytes']/1e6,2),
            surface=round(max(q['p99'] for q in surface['tests']),3),
            midstrain=round(statistics.median(action),3),strain=round(max(action),3),
            grip=round(max(v.get('rear_grip_error_cm',{}).get('max',0) for v in motion.values()),4)
                   if form in ('radial','biped') else None,
            blender=round(max(v['joint_error_cm'] for v in preview['tracks'].values()),5),
            floor=round(min(v.get('gear_floor_cm',1e6) for v in motion.values()),1),
            fitting=source['mean_projection_error_px'])

def bench(strict):
    out=[]
    areas=REPORTS/'Balance.csv'
    if not areas.exists() and not strict:areas=REPORTS/'LeadBalance.csv'
    profiles={}
    with areas.open() as f:
        for r in csv.DictReader(f):profiles[r['skin']]=[float(r[k]) for k in ('body_cm2','head_cm2','body_mult','crit_mult')]
    for key,(display,choice,comment) in NOTES.items():
        meta=lambda name:read(ART/name/(key+'.json'))
        m,l,d,j,concept=map(meta,['Meshy','Local','Local/Dense','Local/Job','Concepts'])
        input_sha=digest(ART/'Concepts'/(key+'.png'))
        assert input_sha==m["input_sha256"]==j["inputs"]["source.png"]
        assert digest(ART/'Meshy'/(key+'.glb'))==m['output_sha256']
        assert l['options']['triangles']==m['settings']['target_polycount']==72000
        assert m['settings']['texture_resolution']=='2k' and l['options']['size']==2048
        assert m['settings']['ai_model']=='meshy-7.5'
        row=dict(key=key,name=key.capitalize(),type=display,pick=choice,notes=comment,hash=input_sha,
            local=dict(seconds=round(l['seconds']+d['seconds'],1),meshSeconds=l['seconds'],detailSeconds=d['seconds'],
                sourceFaces=gltf(ART/'Local'/(key+'.glb'))[1],seed=j['seed']),
            meshy=dict(seconds=round(m['time_seconds'],1),credits=m['consumed_credits'],sourceFaces=gltf(ART/'Meshy'/(key+'.glb'))[1]))
        for source,role in [('local',key),('meshy',key+'_meshy')]:
            if strict or (REPORTS/'Blender'/(role+'.json')).exists():
                row[source].update(measures(role))
                row[source]['area']=profiles[role]
        out.append(row)
    sequence=read(ART.parent/'Tools'/'Art'/'Fittings.json')
    for row in out:
        path=PROOF/'Studio'/(row['key']+'_Pair.json')
        row['paired']=path.is_file()
        if row['paired']:
            proof=read(path)
            assert digest(path.with_suffix('.mp4'))==proof['sha256']
            row['cuts']=proof['shots']
            assert len(row['cuts'])==52 and proof['frames']==sum(c['frames'] for c in row['cuts'])
            assert set(c['clip'] for c in row['cuts'])==set(read(REPORTS/'Bundles'/(row['key']+'.json'))['tracks'])|{'drive'}
        else:
            assert not strict,'Missing comparison film '+str(path)
            start=0
            row['cuts']=[]
            for cut in sequence:
                if cut['actor'].removesuffix('_meshy')==row['key']:
                    name=cut['clip'].replace('_',' ').capitalize()
                    if name=='Win':name='Victory'
                    if name=='Smg':name='SMG'
                    row['cuts'].append(dict(start=start,frames=cut['count'],name=name))
                start+=cut['count']
        assert len(row['cuts'])>1
    for row in out:
        row['lenses']=[name for name in [row['key'],row['key']+'_meshy']
                       if (PROOF/'Captures'/name/'index.json').is_file()]
    result=dict(characters=out,total=sum(x['meshy']['credits'] for x in out))
    (REPORTS/'comparison.json').write_text(json.dumps(result,indent=2,ensure_ascii=False)+'\n')
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--partial',action='store_true')
    p.add_argument('--template',type=Path)
    args=p.parse_args()
    totals=bench(not args.partial)
    print('Verified providers',len(totals['characters']),'paid credits',totals['total'])
    for item in totals['characters']:
        print(item['name'],*[str(item[k].get('midstrain','...')) for k in ['local','meshy']])
    if args.template:
        data=json.dumps(totals,ensure_ascii=False).replace('</','<\\/')
        html=args.template.read_text().replace('%%COMPARISON%%',data)
        (PROOF/'Comparison.html').write_text(html)
