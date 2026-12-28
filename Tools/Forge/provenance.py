"""Confirm every packed action really came from this skin's local capture."""
import hashlib,json,sys
from pathlib import Path
from direct import ACTIONS,GUNS

def require(condition,message):
    if not condition:raise ValueError(message)

def digest(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()

def read(p):return json.loads(p.read_text())

def verify(role,folder='cut',complete=True):
    root=Path('runs')/role
    bank=root/folder
    keys=set(ACTIONS)|{tag+'_'+g for g in GUNS for tag in ['ready','aim','fire']}
    tracks={p.stem:read(p) for p in sorted(bank.glob('*.json'))}
    observed={record['source'] for record in tracks.values()}
    if complete:
        require(len(keys)==51 and set(tracks)==keys,'Missing or unexpected tracks '+str(set(tracks)^keys))
        require(observed==set(ACTIONS),'Unexpected takes '+str(observed^set(ACTIONS)))
    readers={digest(f):f.stem for f in Path("Readers").glob("*.pt")}
    captures={};mapping={};stats=[]
    for source in sorted(observed):
        fit=read(root/'clips'/source/'fit.json')
        receipt=read(root/'films'/(source+'.json'))
        actual=digest(root/'films'/(source+'.mp4'))
        require(fit['role']==role==receipt['role'] and fit['action']==receipt['action']==source,source+' wrong cast or action')
        require(receipt['frames']==fit['frames']==124 and fit['hz']==24,source+' incomplete shot')
        require(actual==fit['film'],source+' changed since fit')
        require(fit['reader'] in readers,source+' reader changed')
        error=fit['error']
        scores=[s['weighted'] for k,s in error.items() if isinstance(s,dict) and 'weighted' in s]
        weighted=round(sum(scores)/len(scores),4)
        stats.append(weighted)
        captures[source]=dict(seed=receipt['seed'],film=actual,reader=fit['reader'],model=readers[fit['reader']],
                              frames=fit['frames'],hz=fit['hz'],weighted_projection_error_px=weighted)
    require(len(set(x['film'] for x in captures.values()))==len(captures),'Duplicate source films')
    for k,track in tracks.items():
        source=k.split('_',1)[1] if k.partition('_')[0] in ['aim','fire','ready'] else k
        t=captures[source]
        require(track['source']==source and track.get('stage')=='clips',k+' wrong take')
        require(t['film']==track['film'] and t['reader']==track['reader'],k+' stale edit')
        require(track['length']>0 and len(track['clock']['frames'])==track['frames']>=12,k+' invalid length')
        gun=source.split('_')[-1] if source not in ('swap','reload') else 'rifle'
        expected=GUNS.index(gun) if gun in GUNS else -1
        require(track['weapon']==expected,(k,track['weapon'],expected))
        mapping[k]=dict(source=source,frames=track['frames'],loop=track['loop'],weapon=track['weapon'],
                        duration=round(track['length'],4))
    return dict(key=role,takes=len(captures),samples=sum(q['frames'] for q in mapping.values()),
                tracks=len(mapping),seconds=round(sum(q['duration'] for q in mapping.values()),3),
                mean_projection_error_px=round(sum(stats)/len(stats),3),films=captures,library=mapping)

if __name__=='__main__':
    for key in sys.argv[1:]:
        row=verify(key)
        print(key,row['tracks'],'verified from',row['takes'],'films')
