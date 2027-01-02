"""Import 48 kHz waves without prompting in the Unreal commandlet."""
from pathlib import Path
import re,wave
import unreal as u
home=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
# These two masters score the proof movie and have no in-game cue.
files=sorted(p for p in (home/'Saved/AudioSource').glob('*.wav')
             if p.stem not in ('HouseLightsLong','Debut'))
lobby={'HarborLights','Sailcloth','LanternCircuit'}
radio={'SlopTide','SlopSwitch','SlopSiren','SlopQuarry','SlopFoil','SlopLagoon',
       'SlopEviction','SlopHologram','SlopRetro'}
workshop={'Anvil','Rush','Splinter','Rubble','Coffer','Shard'}
habitats={f'Vale{i}' for i in range(8)}|{"Brook"}
ground=('Soil','Frost','Leaf','Sand','Salt','Bog','Deck','Tile','Grass','Trail','Surf','Wade',
        'Stone','Pave','Stair','Steps','Steel','Glass','Cloth','Thatch')
shoes=('Heel','Sole','Nail','Pad','Shell','Prong','Curl')
tread={f'{key}{i}' for key in ground+shoes for i in range(5)}|\
      {f'{key}Drop{i}' for key in ground for i in range(3)}|{f'Weight{i}' for i in range(3)}
motor_loops={'MotorLow','MotorHigh','TyreRush'}
slides={'PowderGlide','TrailGlide'}
glides={f'Glide{k}' for k in ground}
recorded=tread|glides|{f'Slide{k}' for k in ground}|{f'Walk{k}{i}' for k in ground for i in range(5)}
landscape={'CofferNear','Squall'}|slides|motor_loops|set('MotorBreak MotorBump MotorOff MotorOn Handhold VaultTop WindBack PowerSlide'.split())
impacts=set('WoodTick GlassTick MasonTick SoftTick FellWood FellReed FellSalt FellCap'.split())
catalog=(home/'Source/PromptsNight/NightSoundBank.inl').read_text()
mix=re.findall(r'^NIGHT_CUE\((\w+), (Mono|Stereo), (Once|Loop)\)$',catalog,re.M)
mix_names={name for name,channels,play in mix}
assert mix and len(mix_names)==len(mix)==catalog.count('NIGHT_CUE(')
cmd=u.SystemLibrary.get_command_line()
selected=set()
if '-NightRadioAudio' in cmd:selected.update(radio)
if '-NightWorkshopAudio' in cmd:selected.update(workshop)
if '-NightHabitatAudio' in cmd:selected.update(habitats)
if '-NightTreadAudio' in cmd:selected.update(tread)
if '-NightRecordedAudio' in cmd:selected.update(recorded)
if '-NightTravelAudio' in cmd:selected.update(landscape)
if '-NightSlideAudio' in cmd:selected.update(slides)
if '-NightLobbyAudio' in cmd:selected.update(lobby)
if '-NightDuelAudio' in cmd:selected.update({'LanternA','LanternB'})
if '-NightMixAudio' in cmd:selected.update(mix_names)
if '-NightMixOnly' in cmd:
    # Reimporting a package can change the binary even for identical PCM.
    # Limit a small sound fix to the requested packages and fail closed.
    subset=re.search(r'(?:^|\s)-NightMixOnly=([A-Za-z0-9]+(?:,[A-Za-z0-9]+)*)(?:\s|$)',cmd)
    if not subset or '-NightMixAudio' in cmd:
        raise ValueError('Use -NightMixOnly=CueA,CueB by itself')
    keys=set(subset[1].split(','))
    known=mix_names|radio
    if not keys<=known:raise ValueError(f'Unknown sound cues {sorted(keys-known)}')
    selected.update(keys)
if '-NightPingAudio' in cmd:selected.add('Signal')
if '-NightChestAudio' in cmd:selected.add('CofferNear')
if '-NightStreamAudio' in cmd:selected.update({'Vale2','Brook'})
if '-NightImpactAudio' in cmd:selected.update(impacts)
if '-NightReportAudio' in cmd:
    selected.update({f'Shot{g}{s}' for g in range(5) for s in ('','B','C')}|{f'Distant{i}' for i in range(5)})
if '-NightCombatAudio' in cmd:selected.update({'WardTap','WardCrack','HealthHit','NovaOut','GoldRise'})
if selected:
    if '-NightMixOnly' in cmd and selected!=keys:
        raise ValueError('Do not combine partial and group import flags')
    files=[f for f in files if f.stem in selected]
    absent=selected-{f.stem for f in files}
    if absent:raise FileNotFoundError(f'Missing source WAVs {sorted(absent)}')
dest='/Game/Sound'
stereo={'HouseLights','LastFerry','LanternA','LanternB','Shoreline','Aloft','Squall'}|habitats
loop=stereo|motor_loops|slides|glides|{'CofferNear'}
stereo.update(radio)
stereo.update(lobby)  # Single-play tracks. The game overlaps consecutive cues.
stereo.update(name for name,channels,play in mix if channels=='Stereo')
loop.update(name for name,channels,play in mix if play=='Loop')
lib=u.EditorAssetLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
lib.make_directory(dest)
tasks=[]
names=[]
for file in files:
    with wave.open(str(file)) as w:
        assert w.getsampwidth()==2 and w.getframerate()==48000
        assert w.getnchannels()==(2 if file.stem in stereo or file.stem in ('Trophy','IntoTheMix') else 1)
    task=u.AssetImportTask()
    for k,v in dict(filename=str(file),automated=True,replace_existing=True,save=False,
                  destination_name=file.stem,destination_path=dest).items():
        task.set_editor_property(k,v)
    tasks.append(task)
tools.import_asset_tasks(tasks)
for task,file in zip(tasks,files):
    path=dest+'/'+file.stem
    assets=task.get_editor_property('imported_object_paths')
    assert len(assets)==1,(file,assets)
    sound=lib.load_asset(path)
    assert isinstance(sound,u.SoundWave),(path,sound)
    sound.set_editor_property('looping',file.stem in loop)
    sound.set_editor_property('compression_quality',93 if file.stem in loop or file.stem in lobby or file.stem in radio else 87)
    assert lib.save_loaded_asset(sound,False)
    names.append(file.stem)
if selected:assert selected==set(names)
else:assert (workshop|loop|recorded|landscape|impacts|mix_names|lobby|radio).issubset(names) and len(names)>=104
u.log('Sounds verified '+str(len(names))+' cues')
