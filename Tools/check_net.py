"""Audit a closed loopback session recorded by NightExercise."""
from pathlib import Path
import sys,hashlib,re,json
live="--live" in sys.argv
label=sys.argv[1] if len(sys.argv)>1 else 'lan02'
read=lambda s:Path(f'Saved/{label}{s}.log').read_text()
host,guest=read('h'),read('c')
def fields(msg,where):
    hit=re.search(msg,where)
    if not hit:raise ValueError('Missing '+msg)
    return hit.groups()
report={'topology':'Two independent Unreal processes on IPv4 loopback. Separate temporary lockers and skin caches.',
        'fixture':'Two separate TRELLIS.2 prompts on Sabin. 14 computer-controlled opponents.' if live else 'Generated skins repacked on Sabin with non-house IDs. 14 computer-controlled opponents.',
        'checks':{},'packages':[]}
def check(name,ok):
    if not ok:raise AssertionError(name)
    report['checks'][name]=True

check('room launched with two remote processes', 'Night launch 2 humans' in host and 'Role 3' in guest)
for log,s in [(host,'host'),(guest,'guest')]:
    check(s+' received package before deployment',0<log.index('Night received verified skin')<log.index('Night deployed with p'))
    check(s+' played through the final circle','phase 5' in log and 'alive 1 ' in log)
    check(s+' movement base stable','FNetGUIDCache::SupportsObject' not in log)
    check(s+' clean teardown','Fatal error' not in log and 'Ensure condition failed' not in log and 'Error:' not in log)
    rank,field,tags,wins,pool=map(int,fields(r'Night result #(\d+) of (\d+), (\d+) tags. Wins (\d+) Blender (\d+)',log))
    report[s]=dict(placement=rank,players=field,eliminations=tags,wins=wins,blender_at_settlement=pool)
    check(s+' award or release',field==100 and ((rank==1 and wins==1) or (rank>1 and wins==0 and pool>=1)))
check('assets arrived before host countdown',host.index('Night received verified skin')<host.index('Night launch 2 humans'))
for s in 'hc':
    path=Path(f'Saved/QA/{label}{s}/Skins')
    other=Path(f'Saved/QA/{label}{"c" if s=="h" else "h"}/Skins')
    key=fields(r'Night deployed with (p[a-f0-9]{32})',read(s))[0]
    src=path/(key+'.pns')
    dst=other/src.name
    check('identical bytes for '+s,src.read_bytes()==dst.read_bytes())
    if live:
        check('exact local generation '+s,src.read_bytes()==(Path('Art/Live')/src.name).read_bytes())
        profile=json.loads((Path('Saved/Locker')/(label+s+'.json')).read_text())
        match=profile['results'][0]
        actor=next(q for q in profile['skins'] if q['skin']==key)
        check('single match '+s,profile['games']==1 and len(profile['results'])==1 and not profile['ticket'] and not match['left'])
        check('ownership persisted '+s,(actor['state'],match['kept'])==((1,True) if match['place']==1 else (2,False)))
        check('closed cleanly '+s,('Night exercise settled '+('host, seats 1' if s=='h' else 'guest, seats 2')) in read(s))
        check('one deployment '+s,read(s).count('Night deployed with ')==1)
        check('both generated trials circulated '+s,set(z['skin'] for z in profile['skins'] if z['state']==2 and z['skin'].startswith('p'))==
              set(fields(r'Night deployed with (p[a-f0-9]{32})',read(i))[0] for i in 'hc' if 'Night result #1 of ' not in read(i)))
    amount,seconds=fields(r'Night synced (\d+) bytes in (.+?) s',read(s))
    assert int(amount)==src.stat().st_size
    report['packages'].append(dict(direction='host to guest' if s=='h' else 'guest to host',
                      bytes=int(amount),seconds=float(seconds),sha256=hashlib.sha256(src.read_bytes()).hexdigest()))
check('exactly one first place',len(re.findall('Night champion ',host))==1 and len(re.findall('Night finish #',host))==31)
report['champion']=fields('Night champion (.*?) with',host)[0]
Path('Proof/Network.json').write_text(json.dumps(report,indent=2)+'\n')
print(len(report['checks']),'checks passed')
