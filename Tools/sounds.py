"""Import original 48 kHz waves without prompting in the Unreal commandlet."""
from pathlib import Path
import json,wave
import unreal as u
home=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
# These two masters score the proof movie and have no in-game cue.
files=sorted(p for p in (home/'Saved/AudioSource').glob('*.wav')
             if p.stem not in ('HouseLightsLong','Debut'))
workshop={'Anvil','Rush','Splinter','Rubble','Coffer','Shard'}
habitats={f'Vale{i}' for i in range(8)}|{"Brook"}
ground=('Soil','Frost','Leaf','Sand','Salt','Bog','Deck','Tile','Grass','Trail','Surf','Wade',
        'Stone','Pave','Stair','Steps','Steel','Glass','Cloth','Thatch')
shoes=('Heel','Sole','Nail','Pad','Shell','Prong','Curl')
tread={f'{key}{i}' for key in ground+shoes for i in range(5)}|\
      {f'{key}Drop{i}' for key in ground for i in range(3)}|{f'Weight{i}' for i in range(3)}
motor_loops={'MotorLow','MotorHigh','TyreRush'}
slides={'PowderGlide','TrailGlide'}
landscape={'CofferNear','Squall'}|slides|motor_loops|set('MotorBreak MotorBump MotorOff MotorOn Handhold VaultTop WindBack PowerSlide'.split())
impacts=set('WoodTick GlassTick MasonTick SoftTick FellWood FellReed FellSalt FellCap'.split())
cmd=u.SystemLibrary.get_command_line()
selected=set()
if '-NightWorkshopAudio' in cmd:selected.update(workshop)
if '-NightHabitatAudio' in cmd:selected.update(habitats)
if '-NightTreadAudio' in cmd:selected.update(tread)
if '-NightTravelAudio' in cmd:selected.update(landscape)
if '-NightSlideAudio' in cmd:selected.update(slides)
if '-NightDuelAudio' in cmd:selected.update({'LanternA','LanternB'})
if '-NightChestAudio' in cmd:selected.add('CofferNear')
if '-NightStreamAudio' in cmd:selected.update({'Vale2','Brook'})
if '-NightImpactAudio' in cmd:selected.update(impacts)
if '-NightReportAudio' in cmd:
    selected.update({f'Shot{g}{s}' for g in range(5) for s in ('','B','C')}|{f'Distant{i}' for i in range(5)})
if '-NightCombatAudio' in cmd:selected.update({'WardTap','WardCrack','HealthHit','NovaOut','GoldRise'})
if selected: files=[f for f in files if f.stem in selected]
dest='/Game/Sound'
stereo={'HouseLights','LastFerry','LanternA','LanternB','Shoreline','Aloft','Squall'}|habitats
loop=stereo|motor_loops|slides|{'CofferNear'}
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
    sound.set_editor_property('compression_quality',93 if file.stem in loop else 87)
    assert lib.save_loaded_asset(sound,False)
    names.append(file.stem)
if selected:assert selected==set(names)
else:assert (workshop|loop|tread|landscape|impacts).issubset(names) and len(names)>=104
u.log('Sounds verified '+str(len(names))+' original cues')
