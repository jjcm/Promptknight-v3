"""Start the archived Shipping binary in an isolated, offscreen player profile.

Only the child spawned here can be stopped by this check. The Development
build drives gameplay and captures. No test commands are needed in Shipping.
"""
from pathlib import Path
import hashlib,json,os,plistlib,subprocess,tempfile,time,sys
from PIL import Image
import sign_mac
import build_update

ROOT=Path(__file__).resolve().parents[1]
def check_icon(app,meta):
    # Read the icon in the signed product. Xcode can retain a cached app
    # icon even when the loose files in the asset catalogue have changed.
    assert meta['CFBundleIconName']=='AppIcon'
    path=app/'Contents/Resources'/Path(meta['CFBundleIconFile']).with_suffix('.icns')
    reference=ROOT/'Build/Mac/Resources/Assets.xcassets/AppIcon.appiconset/icon_128x128@2x.png'
    with Image.open(path) as icons, Image.open(reference) as master:
        assert (128,128,2) in icons.info['sizes']
        actual=icons.icns.getimage((128,128,2))
        assert actual.size==master.size==(256,256)
        # Xcode may round translucent edges during premultiplication.
        differences=[max(abs(x-y) for x,y in zip(actual.getpixel((i,j)),master.getpixel((i,j))))
                     for i in range(0,256,3) for j in range(0,256,3) if master.getpixel((i,j))[3]>=230]
        assert len(differences)>2000 and sum(differences)/len(differences)<3.,'Unexpected app icon'
    return hashlib.sha256(path.read_bytes()).hexdigest()

def required_files():
    root='PromptsNight/Content/'
    images={'Brand','Wordmark','Cover','sol'}
    images.update(f'gear{k}{v}'+(f'_{t}' if t else '') for k in range(5) for v in ('','b','c') for t in range(5))
    cooked={'Reef/M_Enamel','Reef/M_Regalia','Reef/M_Ward','Reef/M_Fracture',
            'Sound/WardTap','Sound/WardCrack','Sound/NovaOut','Sound/HealthHit','Sound/GoldRise'}
    cooked.update({'Reef/M_Paving','Reef/M_Breeze','Reef/M_Basin','Reef/M_Brook','Reef/M_Spray','Reef/M_Lagoon','Reef/M_SquallLens',
                   'Reef/M_SquallRain','Reef/M_Sunset','Reef/M_Lawn','Reef/M_Scarp','Reef/M_Masonry','Reef/M_Fire'})
    cooked.update('Sound/'+asset.stem for asset in (ROOT/'Content/Sound').glob('*.uasset'))
    cooked.update(f'Sound/Shot{kind}{suffix}' for kind in range(5) for suffix in ('','B','C'))
    cooked.update(f'Sound/Distant{kind}' for kind in range(5))
    models=sorted(root+str(p.relative_to(ROOT/'Content')) for p in (ROOT/'Content/Wardrobe').rglob('*')
                  if p.is_file() and not p.name.startswith('.'))
    return {'pak':sorted(root+'Ink/'+i+'.png' for i in images)+models+[root+'Archipelago/'+name+'.pni' for name in ('LanternPaint','LanternDrifts')],
            'utoc':sorted(root+k+'.uasset' for k in cooked)}

def check_assets(app):
    unreal=Path(os.getenv('UE_ROOT','/Users/Shared/Epic Games/UE_5.9'))
    command=unreal/'Engine/Binaries/Mac/UnrealPak'
    paks=app/'Contents/UE/PromptsNight/Content/Paks'
    entries=required_files()
    entries['pak'].append('Engine/Content/Certificates/ThirdParty/cacert.pem')
    for kind,names in entries.items():
        listing=subprocess.run([command,paks/('PromptsNight-Mac.'+kind),'-List','-unattended',
            '-NoSound','-NoSplash','-stdout'],cwd=ROOT,check=True,stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,text=True,timeout=120).stdout
        missing=[name for name in names if name+'"' not in listing]
        assert not missing,(kind,missing)
    return entries

def returning_player(version):
    """Use only a sandbox profile made by this test, never a player's locker."""
    archive=ROOT/'Saved/Tests/Archive'
    for receipt in sorted(archive.glob('play*/report.json'),key=lambda p:-p.stat().st_mtime):
        if json.loads(receipt.read_text()).get('version')!=version:continue
        files=list((receipt.parent/'Saved/Locker').glob('release*.json'))
        if len(files)!=1:continue
        fixture=json.loads(files[0].read_text())
        if fixture['games'] or fixture['ticket'] or fixture['pending']:continue
        fixture.update(identity=os.urandom(16).hex(),alias='Shoals',selected='sumi',games=2,wins=1,tags=4,
                       sensitivity=1.25,audio=.625,music=.375,shake=False,invert=True)
        rows={row['skin']:row for row in fixture['skins']}
        rows['sumi'].update(state=1,wins=1)
        rows['dash'].update(state=2)
        if fixture.get('assigned')=='sumi':fixture['assigned']='sol'
        if 'plays' in rows['sumi']:
            # 0.7.0 writes both personal and worldwide per-skin totals.
            # Global values deliberately exceed what two local matches could
            # reconstruct. The upgrade must preserve those records exactly.
            rows['sumi'].update(plays=1,tags=3,best=1,games=19,eliminations=31,
                                owners=5,crowns=7,first=1763341432,last=1764678201)
            rows['dash'].update(plays=1,tags=1,best=49,games=12,eliminations=17,
                                owners=3,crowns=4,first=1762736632,last=1764623112)
        fixture['results']=[dict(id=os.urandom(16).hex(),skin=skin,place=place,players=100,tags=tags,
                                 kept=place==1,left=False) for skin,place,tags in [('sumi',1,3),('dash',49,1)]]
        # Through 0.7.9 multiplayer rounds had 32 fighters. Solo had 100.
        # Later versions store an explicit flag even when both fields are 100.
        if tuple(map(int,version.split('.'))) < (0,8,0):
            fixture['results'][0]['players']=32
        else:
            for row in fixture['results']:
                row['multiplayer']=row['place']==1
        return fixture
    raise ValueError(f'No fresh {version} test locker in {archive}')

def check(app,upgrade=None):
    binary=app/'Contents'/'MacOS'
    meta=plistlib.loads((app/'Contents'/'Info.plist').read_bytes())
    bundle=app/'Contents/UE/PromptsNight/Content'
    executable=binary/meta['CFBundleExecutable']
    assert 'Shipping' in executable.name
    assert meta['CFBundleDisplayName']=='PromptKnight'
    assert meta['CFBundleName']=='PromptKnight',meta['CFBundleName']
    icon=check_icon(app,meta)
    settings=(ROOT/'Config/DefaultGame.ini').read_text().splitlines()
    version=next(line.split('=',1)[1] for line in settings if line.startswith('ProjectVersion='))
    assert meta['CFBundleShortVersionString']==version,(meta['CFBundleShortVersionString'],version)
    subprocess.run(['codesign','--verify','--deep','--strict',app],check=True)
    subprocess.run(['lipo','-verify_arch','arm64',executable],check=True)
    assert not (bundle/'Forge/client.py').exists(), 'the development-only LAN submission tool must stay out of the app'
    splash=Path('Splash/Splash.bmp')
    assert (ROOT/'Content'/splash).read_bytes()==(bundle/splash).read_bytes()
    pointers=ROOT/'Content/Pointers'
    for state in ('Arrow','Ready','Press'):
        for suffix in ('.tiff','.png','@2x.png'):
            name=state+suffix
            assert (pointers/name).read_bytes()==(bundle/'Pointers'/name).read_bytes(),name
    staging=ROOT/'Saved/Tests/Archive'
    staging.mkdir(parents=True,exist_ok=True)
    target=Path(tempfile.mkdtemp(prefix='play',dir=staging))
    print('Testing',target.relative_to(ROOT),flush=True)
    profile='release'+os.urandom(6).hex()
    seeded=None
    if upgrade:
        seeded=returning_player(upgrade)
        old_path=target/'Saved/Locker'/(profile+'.json')
        old_path.parent.mkdir(parents=True)
        old_path.write_text(json.dumps(seeded))
        written=old_path.stat().st_mtime_ns
    args=[executable,'-RenderOffscreen','-NoFocus','-NoSplash','-NoCrashReports','-windowed',
          '-unattended','-NoSound','-ResX=1600','-ResY=900','-DefaultViewportMouseCaptureMode=NoCapture',
          '-NightProfile='+profile,'-UserDir='+str(target)]
    env=dict(os.environ,HOME=str(target))
    ack=build_update.expect_lobby(app,version,env,args)
    begin=time.monotonic()
    with (target/'start.log').open('wb') as log:
        proc=subprocess.Popen(args,cwd=target,env=env,stdout=log,stderr=log)
        try:
            report=dict(version=version,build=meta['CFBundleVersion'],mascot='sol',icon_sha256=icon,
                        pointer_states=['Arrow','Ready','Press'],pointer_files=9)
            arrived=False
            while time.monotonic()-begin<90:
                if proc.poll() is not None:raise RuntimeError('Shipping quit early, see '+str(log.name))
                found=list(target.rglob(profile+'.json'))
                if found and not arrived and (not seeded or found[0].stat().st_mtime_ns!=written):
                    print('Loaded',found[0].relative_to(target),flush=True)
                    profile_data=json.loads(found[0].read_text())
                    expected=['sol','sumi','dash','kiko','kite']+[
                      s.split('\t',1)[0] for s in (ROOT/'Content/Wardrobe/Samples.pnt').read_text().splitlines() if s.strip()]
                    assert expected==[slot['skin'] for slot in profile_data['skins']]
                    assigned=profile_data['assigned']
                    assert assigned in expected and not assigned.endswith('_meshy')
                    active=next(row for row in profile_data['skins'] if row['skin']==assigned)
                    assert active['wins']==0 and active['state'] in (0,3)
                    assert all(row['state']!=3 or row['skin']==assigned for row in profile_data['skins'])
                    report['draw_validated']=True
                    if seeded:
                        for key in ('identity','alias','selected','games','wins','tags','ticket','atStake',
                                    'sensitivity','audio','music','shake','invert','followSlope','help','host',
                                    'joined','pending','request'):
                            assert profile_data[key]==seeded[key],('Unexpected locker change',key)
                        expected_results=[dict(row,multiplayer=row.get('multiplayer',row['players']!=100))
                                          for row in seeded['results']]
                        assert profile_data['results']==expected_results,'Unexpected locker history change'
                        prior={row['skin']:row for row in seeded['skins']}
                        assert len(prior)==len(seeded['skins']) and set(prior)<=set(expected)
                        unchanged=[row for row in profile_data['skins'] if row['skin'] in prior]
                        # A blended stock skin may return as the next trial. It
                        # must keep zero victories and be the only assignment.
                        migrated=[dict(row,state=3) if row['state']==2 and row['skin']==assigned else row
                                  for row in seeded['skins']]
                        # Releases before 0.7.0 stored the result ledger only.
                        # Assert every derived field as well as each old right.
                        for i,row in enumerate(migrated):
                            if 'plays' not in row:
                                old=row['skin']
                                plays=int(old in ('sumi','dash'))
                                tags={'sumi':3,'dash':1}.get(old,0)
                                best={'sumi':1,'dash':49}.get(old,0)
                                migrated[i]=dict(row,plays=plays,tags=tags,best=best,games=plays,
                                    eliminations=tags,owners=row['wins'],crowns=row['wins'],
                                    created=False,first=0,last=0)
                        assert unchanged==migrated,'Existing skins, history or rights changed'
                        added=[row for row in profile_data['skins'] if row['skin'] not in prior]
                        assert all(row['state']==0 and row['wins']==0 and row['name'] for row in added)
                        if upgrade=='0.3.25' and version=='0.4.0':
                            assert [row['skin'] for row in added]==['guest_fiddle']
                        report['upgrade']=dict(source=upgrade,fixture='Synthetic progress in a temporary test locker',
                            selected='sumi',owned='sumi',blended='dash',history_rows=2,settings_preserved=True,
                            skin_totals='preserved' if 'plays' in prior['sumi'] else 'derived from history',
                                               preserved_skins=len(unchanged),added_trials=[v['skin'] for v in added])
                    else:
                        assert profile_data['selected']==assigned and profile_data['games']==0
                        assert all(slot['state']==0 and slot['wins']==0 for slot in profile_data['skins'])
                    report['trials']=expected
                    arrived=time.monotonic()
                    report['locker_after_seconds']=round(arrived-begin,2)
                if arrived and 'update_receipt' not in report and ack():
                    report['update_receipt']=True
                    report['lobby_after_seconds']=round(time.monotonic()-begin,2)
                if arrived and report.get('update_receipt') and time.monotonic()-arrived>9.:
                    paths=subprocess.run(['lsof','-nP','-p',str(proc.pid),'-Fn'],capture_output=True,text=True,check=True)
                    report['loaded']=sorted({Path(s[1:]).name for s in paths.stdout.splitlines() if
                             'PromptsNight-Mac.' in s and s.endswith(('.pak','.ucas','.utoc'))})
                    print('Opened files',report['loaded'],flush=True)
                    report['ran_seconds']=round(time.monotonic()-begin,2)
                    report['exe']=executable.name
                    with executable.open('rb') as f:report['executable_sha256']=hashlib.file_digest(f,'sha256').hexdigest()
                    with (app/'Contents/Helpers/PromptKnightUpdate').open('rb') as binary_helper:
                        report['helper_sha256']=hashlib.file_digest(binary_helper,'sha256').hexdigest()
                    report['title']=meta['CFBundleDisplayName']
                    report['platform']='Mac arm64'
                    report['signed_locally']=app!=sign_mac.SIGNED
                    report['fields']=sorted(profile_data.keys())
                    print(report,flush=True)
                    (target/'report.json').write_text(json.dumps(report,indent=2)+'\n')
                    return report
                time.sleep(.35)
            raise TimeoutError('Timed out waiting for the locker and lobby receipt. See '+str(log.name))
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:proc.wait(timeout=8)
                except subprocess.TimeoutExpired:proc.kill();proc.wait()
if __name__=='__main__':
    app=sign_mac.SIGNED if '--developer-id' in sys.argv else sign_mac.SOURCE
    if '--candidate' in sys.argv:
        if '--publish' in sys.argv or '--developer-id' in sys.argv:
            raise ValueError('Local candidates are for testing only')
        app=ROOT/'Saved/Tests/Candidates/PromptKnight.app'
    if app==sign_mac.SIGNED:
        sign_mac.verify(app,ticket=True)
    elif '--publish' in sys.argv:
        sign_mac.check_permissions(app)
    report=check(app)
    assert report['loaded']
    if '--upgrade-from' in sys.argv:
        prior=sys.argv[sys.argv.index('--upgrade-from')+1]
        second=check(app,prior)
        assert second['loaded'] and second['upgrade']['source']==prior
        report['upgrade']=second['upgrade']
    if '--assets' in sys.argv:
        report['required_assets']=check_assets(app)
        print('Verified',sum(map(len,report['required_assets'].values())),'cooked game assets')
    if '--publish' in sys.argv:
        for path in sorted((app/'Contents/UE/PromptsNight/Content/Paks').glob('PromptsNight-Mac.*')):
            with path.open('rb') as data:report[path.name]=hashlib.file_digest(data,'sha256').hexdigest()
        (ROOT/'Proof/Validation/Archive.json').write_text(json.dumps(report,indent=2)+'\n')
