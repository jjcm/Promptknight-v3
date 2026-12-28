"""Run isolated, named QA accounts through the public API and real Unreal clients.

Uses private matchmaking pools, temporary lockers and short-lived session files.
No payment, reference submission, or production inventory is involved.
"""
from pathlib import Path
import os,sys,time,subprocess,json,secrets,hashlib,re,argparse

import requests
from smoke import ROOT,OPS,URL,request,login,link

def files(root,tag):
    p=root/'Saved/QA/Online'
    p.mkdir(parents=True,exist_ok=True,mode=0o700)
    return p/(tag+'.session'),p/(tag+'.code')

def configure(n,size,profile):
    names=['indigo','juniper','rust','cobalt','pea','alder','honey','squall'][:n]
    # Leave a hashing slot free on the small VPS for real players.
    accounts=[login(name,True) for name in names]
    for cfg,s in accounts:
        assert cfg['username'].startswith('pkqa_') and cfg['email'].endswith('@example.test')
        view=request(s,'social?game=1')
        if view.get('match'):
            # Recover only our generated fixtures from a previous interrupted run.
            m=view['match']
            assert all(seat["username"].startswith("pkqa_") for seat in m['seats'])
            request(s,'party?game=1',dict(action='finish',match=m['id']),expected=(200,409))
        if view['queued']:request(s,'party?game=1',dict(action='cancel'))
        if len(view['party'])>1:request(s,'party?game=1',dict(action='leave'))
    for i,(profile,s) in enumerate(accounts):
        leader=(i//size)*size
        if leader==i:continue
        target,ls=accounts[leader]
        party=request(ls,'social?game=1')
        relation=next((f['relation'] for f in party['friends'] if f['id']==profile['id']),None)
        if relation=='received':
            request(ls,'friends',dict(action='accept',username=profile['username']))
        elif relation!='friend':
            if not relation:request(ls,'friends',dict(action='add',username=profile['username']))
            request(s,'friends',dict(action='accept',username=target['username']))
        request(ls,'party?game=1',dict(action='invite',username=profile['username']))
        request(s,'party?game=1',dict(action='accept',username=target['username']))
    return accounts

def cli():
    parser=argparse.ArgumentParser()
    parser.add_argument('tag')
    parser.add_argument('--clients',type=int,default=2,choices=range(1,9))
    parser.add_argument('--party',type=int,default=2,choices=range(1,5))
    parser.add_argument('--render',type=int,default=1)
    parser.add_argument('--app',type=Path)
    parser.add_argument('--skin',default='guest_fiddle')
    parser.add_argument('--timeout',type=int,default=205)
    parser.add_argument('--mode',choices=('online','onlineprofile','linkgame','onlinesolo'),default='online')
    parser.add_argument('--fast-return',action='store_true',help='Request the lobby as soon as the host sees results')
    parser.add_argument('--first-party-lead',type=int,default=0,choices=range(0,10),help='Start the opposing team this many seconds later')
    parser.add_argument('--port',type=int,default=17961)
    args=parser.parse_args()
    assert re.fullmatch('[a-z0-9_]{1,22}',args.tag) and re.fullmatch('[a-z0-9_]{1,40}',args.skin)
    assert args.mode=='online' or args.clients==1
    return args

def main(opts):
    os.umask(0o077)
    assert 1024<opts.port<60000
    dest=ROOT/'Saved/QA/LiveGame'/opts.tag
    dest.mkdir(mode=0o700,exist_ok=False,parents=True)
    accounts=configure(opts.clients,opts.party,opts.mode)
    print('Ready',opts.clients,'private test accounts, party size',opts.party,flush=True)
    stats=[request(s,"stats")['matches']for _,s in accounts]
    if opts.mode=='online' and opts.skin.startswith('p') and len(opts.skin)==33:
        # No unowned custom skin may be selected for a test.
        assert any(s['id']==opts.skin and s['state']=='ready' for s in request(accounts[0][1],"skins")['skins'])
    # Pick a trial the fixture hasn't already sent to the Blender. Use the
    # requested lead skin whenever it is available, especially for custom jobs.
    stock=re.findall(r'"([a-z_0-9]+)":\s*true', (ROOT/'Server/stock.go').read_text())
    stock=[key for key in stock if not key.endswith('_meshy')]
    requested=[opts.skin,'sol','guest_fiddle','sumi','kite','guest_fox','dash','kiko']
    selected=[]
    for i,(_,s) in enumerate(accounts):
        lost={r['id'] for r in request(s,'locker')['locker'] if r['wins']==0}
        choice=requested[i]
        if choice in lost and choice in stock:
            choice=next(key for key in stock if key not in lost and key not in selected)
        selected.append(choice)
    entries=[]
    room=secrets.token_hex(16)
    try:
        for i,(profile,s) in enumerate(accounts):
            if i==opts.party and opts.first_party_lead:time.sleep(opts.first_party_lead)
            tag=opts.tag+str(i)
            home=dest/str(i)
            token,code=files(home,tag)
            if opts.mode!='linkgame':link(s,token)
            part=min(opts.clients-(i//opts.party)*opts.party,opts.party)
            skin=selected[i]
            if opts.app:
                binary=opts.app.resolve()/'Contents/MacOS/PromptsNight'
                command=[str(binary),'-RenderOffscreen','-NoSound','-NoFocus','-NoSplash','-NoScreenMessages',
                         '-NoCrashReports','-unattended','-windowed','-ResX=1600','-ResY=900','-stdout']
            else:command=['bash','Tools/ue.sh','exercise']
            command.extend([f'-UserDir={home}/','-NightSandbox',f'-NightOut={tag}',f'-NightCache={tag}',
                            f'-NightSession={tag}',f'-NightExercise={opts.mode}',f'-NightPool={room}',f'-NightCrew={opts.clients}',
                            f'-NightParty={part}','-NightSeed=8179',f'-NightSkin={skin}',f'-port={opts.port+i}',
                            '-NoVSync','-ExecCmds=t.MaxFPS 54',f'-abslog={home}/unreal.log'])
            if opts.fast_return:command.append('-NightFastReturn')
            if i>=opts.render:command.append('-nullrhi')
            out=home/'game.log'
            with out.open('wb') as stream:
                proc=subprocess.Popen(command,cwd=ROOT,stdout=stream,stderr=subprocess.STDOUT)
            entries.append((proc,out,token,code,s))
        until=time.monotonic()+opts.timeout
        while time.monotonic()<until and any(e[0].poll() is None for e in entries):
            for proc,out,token,code,s in entries:
                if code.exists() and code.stat().st_size==10:
                    value=code.read_text()
                    assert re.fullmatch('[0-9a-f]{10}',value)
                    request(s,'link/allow',dict(code=value))
                    code.unlink()
                if proc.poll() not in (0,None):
                    raise RuntimeError(f'Client failed in {out}')
            time.sleep(.35)
        summary=[]
        for i,(proc,out,token,code,s) in enumerate(entries):
            assert proc.poll()==0,(i,proc.poll())
            raw=out.read_text(errors='replace')
            if token.exists():assert token.read_text() not in raw
            assert 'Fatal error:' not in raw and 'Ensure condition failed' not in raw
            if opts.mode=='onlinesolo':
                rank=int(re.search(r'Night online solo saved #(\d+)',raw)[1])
                view=request(s,"stats")
                latest=view["history"][0]
                assert 'Night match score synchronized' in raw and view["matches"]==stats[i]+1
                assert latest["mode"]=="solo" and latest['rank']==rank and rank>1
                print('Confirmed solo withdrawal',rank)
                (dest/'verified.json').write_text(json.dumps(dict(field=100,humans=1,rank=rank,scope="Solo withdrawal during the drop. The account recorded the same rank as the local locker.",signature=hashlib.sha256(out.read_bytes()).hexdigest()),indent=2)+'\n')
                continue
            if opts.mode!='online':
                assert 'Night online profile verified' in raw
                print('Profile approved and loaded',i,flush=True)
                continue
            assert 'Night online rehearsal completed' in raw
            if opts.fast_return:assert 'completed with instant return' in raw
            assert 'Night online verified' in raw
            assert 'Night relay authorized' in raw
            view=request(s,'stats')
            assert view['matches']==stats[i]+1,('missing result',i,view['matches'],stats[i])
            match=view["history"][0]
            assert match["mode"]=="party"
            markers=re.findall(r'Night online verified (\d+) (?:private drop|field) (?:pins|markers)',raw)
            assert len(markers)==2 and all(int(n)==min(opts.clients-i//opts.party*opts.party,opts.party) for n in markers)
            rank=int(re.search(r'Night online verified result #(\d+)',raw)[1])
            assert rank==match['rank']
            packets=re.search(r'Night closed relay slot (\d+), datagrams out (\d+) in (\d+)',raw)
            assert packets and (opts.clients==1 or min(int(packets[2]),int(packets[3]))>35)
            row=dict(slot=int(packets[1]),partyPins=int(markers[0]),gamePins=int(markers[1]),rank=rank,
                sent=int(packets[2]),received=int(packets[3]),eliminations=match['eliminations'],signature=hashlib.sha256(out.read_bytes()).hexdigest())
            print('Confirmed',i,rank,row['sent'],row['received'],flush=True)
            summary.append(row)
        if summary:
            result=dict(fighters=32,humans=opts.clients,groupSize=opts.party,clients=summary,fastReturn=opts.fast_return,
              scope="Scripted endgame with isolated QA accounts on the deployed HTTPS and WSS service. Each client used a separate Unreal instance on the same Mac.")
            (dest/'verified.json').write_text(json.dumps(result,indent=2)+'\n')
    finally:
        for proc,out,token,code,s in entries:
            if proc.poll() is None:proc.terminate()
        for proc,out,token,code,s in entries:
            try:proc.wait(10)
            except subprocess.TimeoutExpired:proc.kill();proc.wait()
            if token.exists():
                try:
                    r=requests.post(URL+'/v1/logout',headers={'Authorization':'Bearer '+token.read_text()},json={},timeout=10,allow_redirects=False)
                except requests.RequestException:pass
                token.unlink()
            if code.exists():code.unlink()
            try:
                current=request(s,"social?game=1")
                if current.get("match"):request(s,"party?game=1",dict(action='finish',match=current['match']['id']),expected=(200,409))
                if current['queued']:request(s,'party?game=1',dict(action='cancel'))
                request(s,'logout',{})
            except (RuntimeError,requests.RequestException):pass

if __name__=='__main__':
    main(cli())
