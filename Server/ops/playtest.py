"""Run isolated, named QA accounts through the public API and real Unreal clients.

Uses private matchmaking pools, temporary lockers and short-lived session files.
No payment, reference submission, or production inventory is involved.
"""
from pathlib import Path
import os,sys,time,subprocess,json,secrets,hashlib,re,argparse

import plistlib
import requests
from smoke import ROOT,OPS,URL,request,login,link

def files(root,tag):
    p=root/'Saved/QA/Online'
    p.mkdir(parents=True,exist_ok=True,mode=0o700)
    return p/(tag+'.session'),p/(tag+'.code')

def fixture_names(count):
    # Keep the existing eight profiles and give each extra seat its own
    # stable test identity. Slicing a short list silently launched too few.
    if not 1 <= count <= 100:
        raise ValueError('Expected between 1 and 100 clients')
    names=['indigo','juniper','rust','cobalt','pea','alder','honey','squall']
    return names[:count]+[f'field_{i:03}' for i in range(len(names)+1,count+1)]

def configure(n,size,accounts):
    names=fixture_names(n)
    # Leave a hashing slot free on the small VPS for real players.
    for name in names:
        accounts.append(login(name,True))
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

def launch_gap(clients, lead):
    return min(1.25, max(1., 6. - lead) / max(1, clients - 1 - bool(lead)))


def build_for(opts, index):
    return opts.peer_app if index == 1 and opts.peer_app else opts.app

def version_of(app):
    path = app.resolve() / 'Contents'
    if not (path / 'MacOS/PromptsNight').is_file():
        raise ValueError('Expected a packaged Mac Development client')
    with (path / 'Info.plist').open('rb') as stream:
        label = plistlib.load(stream)['CFBundleShortVersionString']
    if not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+', label):
        raise ValueError('Invalid development build version')
    return label

def cli(argv=None):
    parser=argparse.ArgumentParser()
    parser.add_argument('tag')
    parser.add_argument('--relay-outage-ms',type=int,help="Reject new connections for 1–15000 ms after each local interruption (default 1300)")
    parser.add_argument('--interrupt-relay',action='store_true',help="Disconnect host and guest in succession during isolated play, then require both to recover")
    parser.add_argument('--loopback',action='store_true',help="Run a disposable local service with synthetic accounts and no production connections")
    parser.add_argument('--clients',type=int,default=2,choices=range(1,101))
    parser.add_argument('--party',type=int,default=2,choices=range(1,5))
    parser.add_argument('--large-party',action='store_true',
                        help='Seven loopback clients, an observing leader, two trios, a wipe and a breakaway queue')
    parser.add_argument('--substitution',choices=('auto','manual','expire'),help='Exercise an observer taking over a departing player or declining')
    parser.add_argument('--contested',action='store_true',help='Add a second eligible observer and a rival observer')
    parser.add_argument('--abrupt',action='store_true',help='Kill the local departing editor client instead of leaving')
    parser.add_argument('--lag-ms',type=int,default=0,help='Unreal packet delay in each direction on each guest')
    parser.add_argument('--force-start',action='store_true',help='Exercise the party host override with two unready players')
    parser.add_argument('--screening',action='store_true',help='Test moderator consent to watch other party squads before a wipe')
    parser.add_argument('--render',type=int,default=1)
    parser.add_argument('--app',type=Path)
    parser.add_argument('--peer-app',type=Path,help='Use a second Mac Development build for the second client')
    for os_name in ('windows', 'linux'):
        parser.add_argument('--'+os_name+'-stage',help='Absolute '+os_name+' Development directory on Sabin')
        parser.add_argument('--'+os_name+'-client',type=int,help='Zero-based index of the '+os_name+' player')
        parser.add_argument('--'+os_name+'-cpus',help='CPU list for the '+os_name+' player')
    parser.add_argument('--skin',default='guest_fiddle')
    parser.add_argument('--timeout',type=int,default=205)
    parser.add_argument('--mode',choices=('online','onlineprofile','linkgame','onlinesolo'),default='online')
    parser.add_argument('--fast-return',action='store_true',help='Request the lobby as soon as the host sees results')
    parser.add_argument('--first-party-lead',type=int,default=0,choices=range(0,10),help='Start the opposing team this many seconds later')
    parser.add_argument('--port',type=int,default=17961)
    parser.add_argument('--seed',type=int,default=8179,help='Development match seed. Even seeds play LanternA, odd seeds play LanternB.')
    parser.add_argument('--inbox',action='store_true',help='Exercise friend requests and one-click invitations on a disposable local service')
    parser.add_argument('--friends',action='store_true',help='Test the party context menu and long friend lists against a disposable local service')
    parser.add_argument('--interrupt-skin',action='store_true',help='Refuse one model fetch, then damage one portrait on the isolated trial')
    parser.add_argument('--imperfect-trial',action='store_true',help='Forfeit a graded copy of the stock octopus on the disposable service')
    parser.add_argument('--weapon-check',action='store_true',help='Verify end-of-match balance counters against a loopback service')
    parser.add_argument('--update-party',choices=('leader','member','ready','queued'),help='Click a simulated update and verify departure before restart on loopback')
    parser.add_argument('--quit-party',action='store_true',help='Close the application in a two-person lobby and verify immediate departure')
    parser.add_argument('--retire',choices=('host','guest'),help='Confirm a dead player can leave without ending play for the other client')
    parser.add_argument('--road-test',action='store_true',help='Two local opponents exchange a weapon and verify a vehicle impact')
    parser.add_argument('--group-aid',action='store_true',help='Revive a downed host with two remote E holds in a local trio')
    parser.add_argument('--medic',action='store_true',help='Exercise a knockdown and an ambulance return as a duo')
    parser.add_argument('--travel',choices=('auto','reload','cold'),default='auto',
                        help='Mac timing runs can reload the host map or additionally discard shared art')
    comparison=parser.add_mutually_exclusive_group()
    comparison.add_argument('--keep-lobby-bodies',action='store_true',
                        help='Retain all lobby collision until LoadMap on rendered Mac guests during --timing')
    comparison.add_argument('--immediate-sites', action='store_true',
                        help='Build incoming sites in one burst on rendered Mac guests during --timing')
    parser.add_argument('--guest-120',action='store_true',
                        help='Profile one rendered Mac guest at the normal 120 FPS cap without memory tracking')
    parser.add_argument('--insights',action='store_true',help='Record a private Unreal trace on rendered Mac clients during --timing')
    parser.add_argument('--timing',action='store_true',help='Verify frame summaries without capturing screenshots')
    parser.add_argument('--report',action='store_true',help='Verify the squad stats screen with Tab')
    parser.add_argument('--closing',action='store_true',help='Knockdown, team wipe and recorded final duel on a host with two private duos')
    parser.add_argument('--wide',action='store_true',help='Use an ultrawide display for the first client')
    args=parser.parse_args(argv)
    if args.substitution and not args.large_party:parser.error('--substitution requires --large-party')
    if args.force_start and not args.large_party:parser.error('--force-start requires --large-party')
    if args.screening and not args.large_party:parser.error('--screening requires --large-party')
    if not 0<=args.lag_ms<=300:parser.error('--lag-ms must be between 0 and 300')
    if (args.contested or args.abrupt or args.lag_ms) and (not args.substitution or args.app):
        parser.error('--contested, --abrupt and --lag-ms require a local editor --substitution test')
    if args.large_party:
        if not args.loopback or args.mode!='online' or any((args.timing,args.closing,args.retire,args.group_aid,
                args.weapon_check,args.medic,args.fast_return,args.report)):
            parser.error('--large-party is a standalone loopback match')
        args.clients=args.party=9 if args.contested else 7
        args.render=3
    if args.inbox:args.friends=True
    if not 1<=args.seed<=2147483647:parser.error('--seed must be between 1 and 2147483647')
    args.remotes={}
    for os_name in ('linux','windows'):
        stage=getattr(args,os_name+'_stage')
        index=getattr(args,os_name+'_client')
        cpus=getattr(args,os_name+'_cpus')
        if stage is None and index is None and cpus is None:continue
        if (not args.app or not stage or index not in range(args.clients) or args.clients<2
                or args.mode!='online' or args.closing or args.peer_app):
            parser.error(f'--{os_name}-stage and --{os_name}-client need a distinct slot, --app and two or more online clients without --closing or --peer-app')
        if index in args.remotes:
            parser.error('Use a different player index for each platform')
        if cpus is None:
            cpus='8-11' if os_name=='linux' and args.windows_stage else '12-15'
        if os_name=='linux':
            import relay_linux as relay
        else:
            import relay_windows as relay
        try:
            relay.validate(stage,cpus)
        except ValueError as exc:
            parser.error(str(exc))
        args.remotes[index]=(os_name,stage,cpus)
    if args.peer_app:
        if not args.app or args.clients!=2 or args.mode!='online':
            parser.error('--peer-app requires two local online clients and --app')
        version_of(args.app)
        version_of(args.peer_app)
    if args.closing:
        assert args.mode=='online' and args.clients==4 and args.party==2 and args.render>=1
        args.report=True
        args.first_party_lead=args.first_party_lead or 4
    if args.travel!='auto' and not args.timing:parser.error('--travel comparisons need --timing')
    if (args.immediate_sites or args.keep_lobby_bodies) and (not args.timing or not any(
            i not in args.remotes for i in range(1,min(args.clients,args.render)))):
        parser.error('Guest comparisons require --timing and a rendered local guest')
    if args.guest_120 and not (args.timing and args.clients==args.party==args.render==2 and
            args.remotes.keys()=={0} and args.remotes[0][0]=='linux' and args.travel=='auto' and
            not args.immediate_sites):
        parser.error('--guest-120 requires --timing with one rendered local guest and a Linux host')
    if args.insights and not args.timing:parser.error('--insights needs --timing')
    if args.timing and (not args.app or args.mode!='online' or args.peer_app or
                        not any(i not in args.remotes for i in range(min(args.clients,args.render)))):
        parser.error('--timing requires a rendered local Development client in an online run')
    if args.report:assert not args.fast_return and args.mode=='online'
    if args.friends and not (args.loopback and args.mode=='onlineprofile' and args.clients==args.render==1 and args.party==2 and not args.quit_party):
        parser.error('--friends needs one rendered loopback profile with a two-person party')
    if args.interrupt_skin and not args.imperfect_trial:
        parser.error('--interrupt-skin requires --imperfect-trial on the local rehearsal server')
    if args.imperfect_trial and not (args.loopback and args.mode=='onlinesolo' and args.clients==args.party==1):
        parser.error('--imperfect-trial requires --loopback --clients 1 --party 1 --mode onlinesolo')
    if args.weapon_check:
        assert args.loopback and args.mode=='online' and args.clients==2 and args.party==2 and not (args.closing or args.medic)
    if args.update_party:
        assert args.loopback and args.mode=='onlineprofile' and args.clients==args.render==1 and args.party==2 and not args.quit_party and not args.friends
    if args.quit_party:assert args.mode=='onlineprofile' and args.clients==1 and args.party==2
    if args.road_test and not (args.loopback and args.mode=='online' and args.clients==args.render==2
                               and args.party==1 and not args.fast_return):
        parser.error('--road-test requires --loopback --clients 2 --render 2 --party 1')
    if args.group_aid and not (args.loopback and args.mode=='online' and args.clients==args.party==3 and
                               not any((args.medic,args.closing,args.retire,args.fast_return,args.timing,args.road_test))):
        parser.error('--group-aid requires --loopback --clients 3 --party 3')
    if args.medic or args.retire:assert args.mode=='online' and args.clients==args.party==2
    if args.interrupt_relay and not (args.loopback and args.mode=='online' and args.clients>=2):
        parser.error('--interrupt-relay needs a loopback match with two or more clients')
    if args.relay_outage_ms is not None and not (args.interrupt_relay and 1<=args.relay_outage_ms<=15000):
        parser.error('--relay-outage-ms requires --interrupt-relay and 1 to 15000 milliseconds')
    if args.interrupt_relay and args.relay_outage_ms is None:args.relay_outage_ms=1300
    if args.retire:assert not any((args.medic,args.closing,args.fast_return,args.report))
    assert re.fullmatch('[a-z0-9_]{1,22}',args.tag) and re.fullmatch('[a-z0-9_]{1,40}',args.skin)
    assert args.mode=='online' or args.clients==1
    return args

def check_frame_log(saved):
    """Keep only aggregate counts from private, fully rendered QA runs."""
    assert not next((saved/'Shots').rglob('*.png'),None), 'Screenshots add render stalls'
    result={}
    for line in (saved/'Logs/PromptKnight-Crash.log').read_text(errors='replace').splitlines():
        if ' pacing ' not in line:continue
        phase,*fields=line.split(' pacing ',1)[1].split()
        assert phase in ('countdown','drop','battle')
        sample=dict(field.split('=',1) for field in fields)
        count=int(sample['n'])
        total,peak=float(sample['ms']),float(sample['peak'])
        slow,late,stall=(int(sample[name]) for name in ('over25','over50','over100'))
        assert count>0 and 0<peak<=total<1e10 and count>=slow>=late>=stall>=0
        row=result.setdefault(phase,dict(frames=0,ms=0,peak=0,over25=0,over50=0,over100=0))
        row['frames']+=count
        row['ms']=round(row['ms']+total,3)
        row['peak']=max(row['peak'],peak)
        row['over25']+=slow
        row['over50']+=late
        row['over100']+=stall
    assert set(result)=={'countdown','drop','battle'}, 'Missing live playtest frame data'
    return result


def check_report_frames(directory, members):
    """Catch correct counters captured under a blank podium transition."""
    import numpy as np
    from PIL import Image
    # The profile runs at 900 px high, even on the 21:9 viewport. Each
    # results view has an independent primary button on the centered canvas.
    foot=125+(4-members)*18+75+157+50+(members if members>1 else 0)*56+79
    result={}
    for key,left,top in (('Result',99,715),('Stats',1103,foot-30)):
        file=directory/(key+'.png')
        with Image.open(file) as image:
            w,h=image.size
            assert h==900 and w>=1600,(key,w,h)
            x=(w-1600)//2+left
            rgb=np.asarray(image.convert('RGB').crop((x,top,x+294,top+58)))
            fraction=((rgb[:,:,0]>176)&(rgb[:,:,1]>210)&(rgb[:,:,2]<135)).mean()
            assert fraction>.55,(key,'missing control or captured during transition',round(float(fraction),3))
            result[key.lower()]=dict(width=w,height=h,sha256=hashlib.sha256(file.read_bytes()).hexdigest())
    return result

def verify_parties(summary, size, medic=False):
    """Compare independent results, keeping party order separate from relay slot order."""
    assert sorted(row['slot'] for row in summary)==list(range(len(summary))), 'Duplicate or missing relay slot'
    for start in range(0,len(summary),size):
        party=summary[start:start+size]
        for row in party:
            assert row['partyPins']==1 and row['gamePins']==len(party)
            assert row['rank']==party[0]['rank'], 'Split party placement'
            if row['slot']!=0:assert 7.0<=row['dropSeconds']<=8.01
            if 'team' in row:
                assert row['team']['players']==len(party)
                assert row['team']==party[0]['team'], 'Mismatched squad totals'
                if medic:assert row['team']['revives']==row['team']['returns']==1
            if medic:assert row['rescue']

def sign_out(dest,tag,accounts):
    # Also clean up a session written by link() if starting the process failed.
    for i,(profile,s) in enumerate(accounts):
        if not profile['username'].startswith('pkqa_') or not profile['email'].endswith('@example.test'):
            continue
        token,code=files(dest/str(i),tag+str(i))
        if token.exists():
            try:
                with requests.Session() as session:
                    session.trust_env=False
                    session.post(URL+'/v1/logout',headers={'Authorization':'Bearer '+token.read_text()},json={},timeout=10,allow_redirects=False)
            except requests.RequestException:pass
            token.unlink(missing_ok=True)
        code.unlink(missing_ok=True)
        try:
            current=request(s,"social?game=1")
            match=current.get("match")
            if match and all(v["username"].startswith("pkqa_") for v in match["seats"]):
                request(s,"party?game=1",dict(action='finish',match=match['id']),expected=(200,409))
            if current['queued']:request(s,'party?game=1',dict(action='cancel'))
        except (RuntimeError,requests.RequestException):pass
        try:request(s,'logout',{})
        except (RuntimeError,requests.RequestException):pass
        s.close()

def snapshot_editor_log(out):
    # The editor's trace service can inherit stdout and keep writing its
    # shutdown log after the client exits. Keep that stream intact and
    # verify a single immutable snapshot of what the client returned.
    stream=out.with_name('editor-console.log')
    out.rename(stream)
    with out.open('xb') as snapshot:
        snapshot.write(stream.read_bytes())


def main(opts):
    os.umask(0o077)
    assert 1024<opts.port<60000
    dest=ROOT/'Saved/QA/LiveGame'/opts.tag
    dest.mkdir(mode=0o700,exist_ok=False,parents=True)
    accounts=[]
    try:
        configure(1 if opts.inbox else 2 if opts.quit_party or opts.friends or opts.update_party else opts.clients,opts.party,accounts)
        if opts.large_party:
            assert opts.loopback and getattr(opts,'local_port',0)
            route='party?game=1&wire=21'
            observers={0:2,7:2,8:1} if opts.contested else {0:2}
            for i in observers:request(accounts[i][1],route,dict(action='observe'))
            request(accounts[0][1],route,dict(action='arrange',mode='auto'))
            for i,squad in observers.items():
                session=accounts[i][1]
                if request(session,'social?game=1')['party'][i]['squad']!=squad:
                    request(session,route,dict(action='observe',squad=squad))
            run_game(opts,dest,accounts)
        elif opts.inbox:
            assert opts.loopback and getattr(opts,'local_port',0)
            own,s=accounts[0]
            for i,name in enumerate(fixture_names(5)[1:],start=1):
                cfg,user=login(name,True)
                accounts.append((cfg,user))
                request(user,'friends',dict(action='add',username=own['username']))
                if i==4:continue
                request(s,'friends',dict(action='accept',username=cfg['username']))
                if i<=2:request(user,'party?game=1',dict(action='invite',username=own['username']))
            assert len(request(s,'social?game=1')['invites'])==2
            run_game(opts,dest,accounts[:1])
            assert 'Night inbox verified' in (dest/'0'/'game.log').read_text(errors='replace')
            fourth=request(accounts[4][1],'social')['friends']
            assert any(f['id']==own['id'] and f['relation']=='friend' for f in fourth)
            print('Inbox, friend request, direct join and member invite passed',flush=True)
        elif opts.friends:
            if not opts.loopback or not getattr(opts, 'local_port',0):raise ValueError('Temporary local service only')
            own,s=accounts[0]
            peer,other=accounts[1]
            request(s,'friends',dict(action='remove',username=peer['username']))
            for name in fixture_names(12)[2:]:
                cfg,user=login(name,True)
                accounts.append((cfg,user))
                request(s,'friends',dict(action='add',username=cfg['username']))
                request(user,'friends',dict(action='accept',username=own['username']))
            guest=fixture_skin(1,opts.skin,request(other,'locker?draw=1'))
            request(other,'party?game=1',dict(action='ready',skin=guest,ready=False))
            # The third and last fixtures are online, including one name
            # deliberately below the fold in an alphabetic-only list.
            for i in (2,-1):request(accounts[i][1],'social?game=1')
            request(s,'party?game=1',dict(action='invite',username=accounts[2][0]['username']))
            assert len(request(s,'social?game=1')['party'])==2
            run_game(opts,dest,accounts[:1])
            friends=request(other,'social?game=1')['friends']
            assert any(f['id']==own['id'] and f['relation']=='received' for f in friends), 'Missing request'
            print('Right-click sent one request to the correct party member',flush=True)
        elif opts.update_party:
            assert opts.loopback and getattr(opts,'local_port',0)
            which=int(opts.update_party in ('member','ready'))
            _,peer=accounts[1-which]
            assert len(request(peer,'social?game=1')['party'])==2
            if opts.update_party=='queued':
                pick=fixture_skin(1,opts.skin,request(peer,'locker?draw=1'))
                request(peer,'party?game=1&wire=21',dict(action='ready',ready=True,skin=pick))
            run_game(opts,dest,[accounts[which]])
            assert 'Restart after party departure '+opts.update_party in (dest/'0'/'game.log').read_text(errors='replace')
            for account,s in accounts:
                after=request(s,'social?game=1')
                assert after['leader']==account['id'] and len(after['party'])==1 and not after.get('queued') and not after.get('match')
            print('Restart after confirmed departure:',opts.update_party,flush=True)
        elif opts.quit_party:
            assert len(request(accounts[1][1],'social?game=1')['party'])==2
            run_game(opts,dest,accounts[:1])
            assert len(request(accounts[1][1],'social?game=1')['party'])==1, 'Game exit left a stale party member'
            print('Lobby exit removed the player before cleanup',flush=True)
        else:run_game(opts,dest,accounts)
    finally:
        sign_out(dest,opts.tag,accounts)

def fixture_skin(slot, primary, page):
    pool=['sol','guest_fiddle','sumi','kite','guest_fox','dash','kiko']
    prefer=primary if slot==0 else pool[(slot-1)%len(pool)]
    earned={r['id'] for r in page['locker'] if r['wins']>0}
    if prefer in earned:return prefer
    choice=page['assigned']['id']
    if choice:return choice
    if not earned:raise ValueError('Test player has no trial or earned skin')
    return min(earned)

def run_game(opts,dest,accounts):
    print('Ready',opts.clients,'private test accounts, party size',opts.party,flush=True)
    stats=[request(s,"stats")['matches']for _,s in accounts]
    if opts.mode=='online' and opts.skin.startswith('p') and len(opts.skin)==33:
        # No unowned custom skin may be selected for a test.
        assert any(s['id']==opts.skin and s['state']=='ready' for s in request(accounts[0][1],"skins")['skins'])
    # A requested skin is selectable only if the account has won with it.
    selected=[fixture_skin(i, opts.skin, request(s,'locker?draw=1')) for i, (_,s) in enumerate(accounts)]
    if opts.large_party:
        selected=[('sumi','sol','kiko')[i%3] for i in range(opts.clients)]
    if opts.imperfect_trial:
        listing=request(accounts[0][1],'skins')['skins']
        assert len(listing)==1 and listing[0]['id']==selected[0] and listing[0]['grade']=='imperfect'
    entries=[]
    room=secrets.token_hex(16)
    try:
        for i,(profile,s) in enumerate(accounts):
            if i==opts.party and opts.first_party_lead:time.sleep(opts.first_party_lead)
            elif i and opts.app:
                # AppKit needs a gap between instances. Bound total startup
                # skew so the first squad cannot spend the whole 12 s
                # matchmaking window in queue before the last squad spawns.
                time.sleep(launch_gap(opts.clients, opts.first_party_lead))
            tag=opts.tag+str(i)
            home=dest/str(i)
            token,code=files(home,tag)
            if opts.mode!='linkgame':link(s,token)
            part=min(opts.clients-(i//opts.party)*opts.party,opts.party)
            skin=selected[i]
            if opts.app:
                binary=build_for(opts,i).resolve()/'Contents/MacOS/PromptsNight'
                # In Development, disabling UE's low-level memory tracker at
                # launch can race another allocation on the AppKit thread.
                # Keep it on throughout the multi-instance rehearsal. Shipping
                # compiles this tracker out.
                command=[str(binary),'-LLM','-RenderOffscreen','-NoSound','-NoFocus','-NoSplash','-NoScreenMessages',
                         '-NoCrashReports','-unattended','-windowed','-ResX=1600','-ResY=900','-stdout']
            else:command=['bash','Tools/ue.sh','exercise']
            guest_profile=opts.guest_120 and i==1
            if guest_profile:command.remove('-LLM')
            cap=120 if guest_profile else 54
            command.extend([f'-UserDir={home}/','-NightSandbox',f'-NightOut={tag}',f'-NightCache={tag}',
                            f'-NightSession={tag}',f'-NightExercise={opts.mode}',f'-NightPool={room}',f'-NightCrew={opts.clients}',
                            f'-NightParty={part}',f'-NightSeed={opts.seed}',f'-NightSkin={skin}',f'-port={opts.port+i}',
                            '-NoVSync',f'-ExecCmds=t.MaxFPS {cap}',f'-abslog={home}/unreal.log'])
            if getattr(opts, "local_port",0):command.append(f"-NightLocalRelay={opts.local_port}")
            env=os.environ.copy()
            if opts.imperfect_trial:command.append('-NightCheckGrade')
            if opts.timing:command.append('-NightNoFrames')
            if opts.travel!='auto' and i<opts.render and i not in opts.remotes:
                command.append('-NightFreshHost')
                if opts.travel=='cold':command.append('-NightColdTravel')
            if 0<i<opts.render and i not in opts.remotes:
                if opts.immediate_sites:command.append('-NightImmediateSites')
                if opts.keep_lobby_bodies:command.append('-NightKeepLobbyBodies')
            if opts.insights and i<opts.render and i not in opts.remotes:
                command.extend(['-trace=cpu,frame,bookmark,gpu',f'-tracefile={home}/profile.utrace'])
            if opts.interrupt_relay:command.append('-NightRelayOutageMs='+str(opts.relay_outage_ms))
            if opts.weapon_check:command.append('-NightWeaponCheck')
            if opts.update_party:command.extend(['-NightPatchPreview','-NightUpdateParty='+opts.update_party])
            if opts.inbox:command.append('-NightInboxCheck')
            elif opts.friends:command.append('-NightFriendCheck')
            if opts.report:command.append('-NightReport')
            if opts.wide and i==0:
                env.update(NIGHT_WIDTH='2100',NIGHT_HEIGHT='900')
                if opts.app:command[command.index('-ResX=1600')]='-ResX=2100'
            if opts.closing:
                command.append('-NightClosing')
                if i%opts.party==0:
                    if opts.app:
                        # The packaged binary skips ue.sh, so select the same
                        # offline mixer explicitly. No speaker output needed.
                        command[command.index('-NoSound')]='-DeterministicAudio'
                    else:env['NIGHT_MIXDOWN']='1'
                    command.append('-NightBounce='+tag.replace('_','')+'mix')
            if opts.retire:
                command.append('-NightRetire')
                if opts.retire=='guest':command.append('-NightRetireGuest')
            if opts.large_party:command.append('-NightPartyTest')
            if opts.screening:command.append('-NightScreeningTest')
            if opts.substitution:command.append('-NightSubTest='+opts.substitution)
            if opts.abrupt:command.append('-NightDropClient')
            # The first fighter (account one) hosts, the party leader observes.
            if opts.lag_ms and i!=1:
                command.extend(f'-Pkt{key}={opts.lag_ms}' for key in ('Lag','IncomingLagMin','IncomingLagMax'))
            if opts.force_start:command.append('-NightForceStartTest')
            if opts.road_test:command.append('-NightRoadTest')
            if opts.group_aid:command.append('-NightGroupAid')
            if opts.medic:command.append('-NightMedic')
            if opts.fast_return:command.append('-NightFastReturn')
            if i>=opts.render:command.append('-nullrhi')
            out=home/'game.log'
            with out.open('wb') as stream:
                if i in opts.remotes:
                    os_name,stage,cpus=opts.remotes[i]
                    if os_name=='windows':
                        from relay_windows import launch
                    else:
                        from relay_linux import launch
                    proc=launch(stage,cpus,tag,command,token,stream)
                else:
                    proc=subprocess.Popen(command,cwd=ROOT,env=env,stdout=stream,stderr=subprocess.STDOUT)
            entries.append((proc,out,token,code,s))
        stopped=False
        until=time.monotonic()+opts.timeout
        while time.monotonic()<until and any(e[0].poll() is None for e in entries):
            for proc,out,token,code,s in entries:
                if opts.abrupt and proc is entries[6][0]:
                    if stopped:continue
                    if b'Night ready for abrupt disconnect slot 5' in out.read_bytes():
                        assert proc.poll() is None
                        proc.kill()
                        status=proc.wait(timeout=8)
                        assert status==-9,status
                        stopped=True
                        continue
                if code.exists() and code.stat().st_size==10:
                    value=code.read_text()
                    assert re.fullmatch('[0-9a-f]{10}',value)
                    request(s,'link/allow',dict(code=value))
                    code.unlink()
                if proc.poll()==75 and int(out.parent.name) in opts.remotes:
                    raise RuntimeError('Remote Development build in progress. Retry once staging finishes.')
                if proc.poll() not in (0,None):
                    raise RuntimeError(f'Client exited with status {proc.returncode} in {out}')
            time.sleep(.35)
        assert stopped==opts.abrupt
        summary=[]
        winners=[]
        for i,(proc,out,token,code,s) in enumerate(entries):
            killed=stopped and i==6
            assert proc.poll()==(-9 if killed else 0),(i,proc.poll())
            if not opts.app:snapshot_editor_log(out)
            raw=out.read_text(errors='replace')
            if token.exists():assert token.read_text() not in raw
            assert 'Fatal error:' not in raw and 'Ensure condition failed' not in raw
            if opts.large_party:
                if opts.interrupt_relay:
                    resumed=re.findall(r'Night relay resumed slot (\d+) on attempt \d+',raw)
                    assert resumed==({1:['0'],2:['1']}.get(i,[])),(i,resumed)
                if opts.lag_ms and i!=1:
                    net=(out.parent/'unreal.log').read_text(errors='replace')
                    for key in ('Lag','IncomingLagMin','IncomingLagMax'):
                        assert f'Pkt{key} set to {opts.lag_ms}' in net
                if not killed:assert 'Night party rehearsal passed' in raw
                assert 'Night verified private drop team' in raw and 'Night verified deployment slot' in raw
                if i in (0,7,8):
                    assert 'team 0 pins 0' in raw and 'observer 1' in raw
                    assert f'Night verified observer targets {6 if opts.screening else 3}' in raw
                    assert ('Night verified opposing observer still restricted' if i==8 else 'Night verified observer after wipe') in raw
                    if 'Night verified substitute controls' in raw:
                        winners.append(i)
                        assert 'Night verified substitute controls '+opts.substitution in raw and 'Night substitute ping echo' in raw
                    if opts.substitution=='manual' and i!=8:assert 'Night substitute E slot' in raw
                    if i==0 and opts.force_start:assert 'Night verified host override with two unready members' in raw
                    assert request(s,'stats')['matches']==stats[i]
                if i==1:
                    assert 'Night party field 100 players 6 bots 94' in raw
                    if opts.abrupt:assert 'Night relay confirmed guest departure' in raw
                    if opts.substitution:
                        expected=int(opts.substitution!='expire')
                        assert f'Night verified vacancy outcome {opts.substitution} owners {expected}' in raw
                        # Later departures during client teardown can open other seats.
                        before_wipe=raw.split('Night verified vacancy outcome',1)[0]
                        assert before_wipe.count('Night substitution accepted')==expected
                if i==2:
                    assert any(f['relation']=='sent' for f in request(s,'social')['friends'])
                    assert f'Night verified pre-wipe screening {int(opts.screening)} targets {5 if opts.screening else 2}' in raw
                if i==6 and opts.substitution:
                    if not killed:assert 'passed after departure' in raw
                    owner=request(s,'stats')
                    assert owner['matches']==stats[i]+1
                    result=owner['history'][0]
                    assert result['mode']=='party' and result['skin']==selected[i] and result['eliminations']==2
                elif i in (2,4,6):assert 'Night wiped squad watching opposing friends' in raw
                if i in (2,4):assert 'passed after requeue' in raw
                continue
            if opts.mode=='onlinesolo':
                rank=int(re.search(r'Night online solo saved #(\d+)',raw)[1])
                view=request(s,"stats")
                latest=view["history"][0]
                assert 'Night match score synchronized' in raw and view["matches"]==stats[i]+1
                assert latest["mode"]=="solo" and latest['rank']==rank and rank>1
                if opts.imperfect_trial:
                    assert 'Night private trial retired' in raw and latest['skin']==selected[i]
                    assert abs(view['averagePlace']-(stats[i]+rank)/(stats[i]+1))<1e-8
                    assert request(s,'skins')['skins']==[]
                    next_turn=request(s,'locker?draw=1')
                    assert next_turn['assigned']['id']!=selected[i]
                    assert not any(x['id']==selected[i] for x in next_turn['locker'])
                    print('Verified private trial removal, new draw and average place',round(view['averagePlace'],2))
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
            assert markers==['1',str(min(opts.clients-i//opts.party*opts.party,opts.party))]
            rank=int(re.search(r'Night result #(\d+)' if opts.retire else r'Night online verified result #(\d+)',raw)[1])
            assert rank==match['rank']
            packets=re.search(r'Night closed relay slot (\d+), datagrams out (\d+) in (\d+)',raw)
            assert packets and (opts.clients==1 or min(int(packets[2]),int(packets[3]))>35)
            row=dict(slot=int(packets[1]),partyPins=int(markers[0]),gamePins=int(markers[1]),rank=rank,
                sent=int(packets[2]),received=int(packets[3]),eliminations=match['eliminations'],signature=hashlib.sha256(out.read_bytes()).hexdigest())
            if opts.interrupt_relay:
                resumed=re.findall(r'Night relay resumed slot (\d+) on attempt (\d+)',raw)
                assert [int(s) for s,_ in resumed]==([row['slot']] if row['slot']<2 else []), "Incorrect seat recovery"
                if resumed:row['resumeAttempts']=int(resumed[0][1])
                marker=re.search(r'Night recovered field markers ([0-9.]+) s after ping',raw)
                assert marker,"Missing marker receipt"
                row['markersObservedSeconds']=float(marker[1])
            if opts.peer_app:
                row['build']=version_of(build_for(opts,i))
            if opts.remotes:
                row['platform']=opts.remotes[i][0].title()+' x86_64' if i in opts.remotes else 'Mac arm64'
            if row['slot']!=0:
                clock=re.search(r'Night drop clock ([0-9.]+) ready',raw)
                assert clock and 7.0<=float(clock[1])<=8.01, 'Late or missing drop clock'
                row['dropSeconds']=round(float(clock[1]),3)
            if opts.timing and i<opts.render and i not in opts.remotes:
                row['timing']=check_frame_log(out.parent/'Saved')
                row['preparedHost']='Night hosting prepared lobby in ' in raw
                row['sharedArt']='Night travel reused shared island assets' in raw
                if row['preparedHost']:assert row['slot']==0 and opts.travel=='auto'
                if opts.travel=='cold':assert not row['sharedArt']
                if opts.immediate_sites and i>0:
                    assert row['slot']>0 and '-NightImmediateSites' in raw
                    assert not re.search(r'Night staged \d+ incoming sites',raw)
                if opts.keep_lobby_bodies and i>0:
                    assert row['slot']>0 and '-NightKeepLobbyBodies' in raw
                    assert 'Night travel bodies ' not in raw
                if opts.insights:
                    assert (out.parent/'profile.utrace').stat().st_size>0
                    row['traced']=True
            if opts.report:
                m=re.search(r'Night report verified (\d+) players, (\d+) elims, (\d+) downs, (\d+) dealt, (\d+) taken, (\d+) revives, (\d+) returns',raw)
                assert m and int(m[1])==row['gamePins']
                row['team']=dict(zip(('players','eliminations','knockdowns','dealt','taken','revives','returns'),map(int,m.groups())))
                if opts.app and i<opts.render and i not in opts.remotes and not opts.timing:
                    row['screens']=check_report_frames(out.parent/'Saved/Shots'/(opts.tag+str(i)),row['gamePins'])
            if opts.closing and row['slot']==0:
                assert 'Night closing verified' in raw and 'Night closing heard LastFerry' in raw
                cue=re.search(r'Night closing heard (Lantern[AB]) ',raw)
                assert cue and 'Night mixer finished' in raw
                expected='LanternB' if opts.seed%2 else 'LanternA'
                assert re.search(rf'Night launch {opts.clients} humans on seed {opts.seed}\b',raw), 'Incorrect match seed'
                assert cue[1]==expected, (cue[1],expected,opts.seed)
                row['closingCue']=cue[1]
                import wave
                from array import array
                sample=out.parent/'Saved/BouncedWavFiles'/(opts.tag.replace('_','')+str(i)+'mix.wav')
                with wave.open(str(sample),'rb') as wav:
                    assert wav.getsampwidth()==2 and wav.getnchannels()==2
                    row['recordedSeconds']=round(wav.getnframes()/wav.getframerate(),2)
                    samples=array('h',wav.readframes(wav.getnframes()))
                    assert row['recordedSeconds']>=8 and max(map(abs,samples))>512
                row['mixHash']=hashlib.sha256(sample.read_bytes()).hexdigest()
            if opts.road_test:
                side='host' if row['slot']==0 else 'guest'
                assert 'Night transfer verified '+side in raw and 'Night road verified '+side in raw, 'Missing '+side+' proof'
                assert 'Night horn verified '+side in raw, 'Missing horn '+side
                row['road']=row['horn']=True
            if opts.group_aid:
                side='guest '+str(row['slot']) if row['slot'] else 'host'
                assert 'Night shared rescue verified '+side in raw
                if opts.report:assert row['team']['revives']==1
                row['sharedRescue']=True
            if opts.medic:
                if row['slot']==0:assert 'Night rescue verified' in raw
                else:assert 'Night rescue step 9 at' in raw
                row['rescue']=True
            print('Confirmed',i,rank,row['sent'],row['received'],flush=True)
            summary.append(row)
        if opts.large_party:
            if opts.substitution=='auto':assert winners==[0]
            elif opts.substitution=='manual':assert winners in ([0],[7])
            else:assert not winners
            proof=dict(loopback=True,fighters=100,humans=6,bots=94,observers=opts.clients-6,squads=[3,3],requeued=2,
                       screening=opts.screening,forceStart=opts.force_start,substitution=opts.substitution,
                       abrupt=stopped,lagMs=opts.lag_ms,substitutes=winners,outagePerSeatMs=opts.relay_outage_ms)
            (dest/'verified.json').write_text(json.dumps(proof,indent=2)+'\n')
            print(f'Verified two trios, {opts.clients-6} observing, a friend request and a two-player requeue',flush=True)
        if opts.closing:
            assert sum(s['rank']==1 for s in summary)==2
            for won in (True,False):
                a,b=[s for s in summary if (s['rank']==1)==won]
                assert a['team']==b['team'] and a['rank']==b['rank']
        if summary:
            if opts.retire:
                first=int(opts.retire=='guest')
                host=next(i for i,row in enumerate(summary) if row['slot']==0)
                assert 'Night verified live teammate after retirement, first '+str(first) in entries[host][1].read_text(errors='replace')
                assert sorted(row['slot'] for row in summary)==[0,1]
                for row,entry in zip(summary,entries):
                    assert row['rank']>1 and 'completed with early departure' in entry[1].read_text(errors='replace')
                    assert not request(entry[4],'social?game=1').get('match')
                    row['leftFirst']=row['slot']==first
            else:
                verify_parties(summary,opts.party,opts.medic)
            result=dict(fighters=100,humans=opts.clients,groupSize=opts.party,seed=opts.seed,clients=summary,fastReturn=opts.fast_return,
              scope="Scripted endgame with isolated QA accounts on the deployed HTTPS and WSS service. Each client used a separate Unreal instance on the same Mac.")
            if opts.loopback:
                result.update(loopback=True,editor=not bool(opts.app),
                    scope="Scripted local game with temporary accounts and a disposable loopback server.")
            if opts.remotes:
                scope=["Scripted game on the deployed HTTPS and WSS service with private QA accounts."]
                if opts.windows_stage:scope.append("Windows runs headless under Wine.")
                if opts.linux_stage:scope.append("Linux runs headless on the Linux builder.")
                result['scope']=" ".join(scope)
            if opts.interrupt_relay:
                assert {x['slot'] for x in summary if x.get('resumeAttempts')}=={0,1}
                result['outagePerSeatMs']=opts.relay_outage_ms
            (dest/'verified.json').write_text(json.dumps(result,indent=2)+'\n')
    finally:
        for proc,out,token,code,s in entries:
            if proc.poll() is None:proc.terminate()
        for proc,out,token,code,s in entries:
            try:proc.wait(10)
            except subprocess.TimeoutExpired:proc.kill();proc.wait()

if __name__=='__main__':
    options=cli()
    if options.loopback:
        import local_field
        local_field.run(sys.modules[__name__],options)
    else:main(options)
