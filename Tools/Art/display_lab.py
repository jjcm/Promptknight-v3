"""Exercise real Video controls and GameUserSettings with a virtual OS display.

Use a private APFS clone and a private user directory. Suppress only the
platform mode switch and substitute its resulting size in FNightVideo.Open.
Run with --prepare before compiling the clone, then --run afterwards.
"""
from seat_meter import cp,ROOT,QA
import argparse,json,re,subprocess
from pathlib import Path

DRILL=r'''
    if(Scenario==TEXT("display") && TestStep>=2)
    {
        static int State=0;
        static double At=0,Before=0;
        static FNightDisplay Initial,Choice;
        const double Now=FPlatformTime::Seconds();
        if(Now<At)return;
        At=Now+.2;
        int Pass=-1;
        FParse::Value(FCommandLine::Get(),TEXT("NightReopen="),Pass);
        auto Check=[&](bool Good,const TCHAR* What)
        {
            UE_LOG(LogTemp,Display,TEXT("Night display %s %s"),Good?TEXT("pass"):TEXT("FAIL"),What);
            if(!Good)FPlatformMisc::RequestExit(false);
            return Good;
        };
        auto* S=GEngine->GetGameUserSettings();
        auto& V=DisplayOptions;
        if(State==0)
        {
            #if NIGHT_TEST_COUNTER
            FNightVideo Fps;
            int Last=0;
            for(int I=0;I<=30;++I)
            {
                Fps.SampleRate(500+I,10.+I/60.);
                Last=Fps.SampleRate(500+I,10.+I/60.);
            }
            if(!Check(Last==60 && Fps.SampleRate(531,12.)==0 && Fps.SampleRate(550,12.5)==38,
                      TEXT("FPS counts once per frame and resets on a long pause")))return;
            #endif
            auto* Branch=GConfig->FindBranch(FName(*GGameUserSettingsIni),GGameUserSettingsIni);
            if(!Check(Branch!=nullptr,TEXT("settings branch")))return;
            FString Full=FPaths::ConvertRelativePathToFull(Branch->IniPath);
            FString Here=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
            UE_LOG(LogTemp,Display,TEXT("Night settings %s"),*Full);
            if(!Check(Pass>=0 && Pass<=4 && FParse::Param(FCommandLine::Get(),TEXT("NightSandbox")) &&
                    FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")) && FPaths::IsUnderDirectory(Full,Here),
                    TEXT("isolated project and profile")))return;
        }
        auto Report=[&](const TCHAR* What)
        {
            UE_LOG(LogTemp,Display,TEXT("Night observed %s mode=%d size=%dx%d rate=%d scale=%d sync=%d confirmed=%d %dx%d"),What,
                V.Current.Mode,V.Current.Size.X,V.Current.Size.Y,V.Current.Rate,V.Current.Scale,int(V.Current.Sync),
                int(S->GetLastConfirmedFullscreenMode()),S->GetLastConfirmedScreenResolution().X,S->GetLastConfirmedScreenResolution().Y);
        };
        const int Modes[]={0,1,2,2};
        const int Rates[]={60,75,90,144};
        const int Scales[]={90,80,70,100};
        auto Matches=[&](int Step)
        {
            #if NIGHT_TEST_COUNTER
            if(V.Current.Counter!=(Step==0 || Step==3))return false;
            #endif
            return V.Current.Mode==Modes[Step] && int(S->GetLastConfirmedFullscreenMode())==Modes[Step] &&
                V.Current.Size==S->GetLastConfirmedScreenResolution() &&
                V.Current.Size==(Modes[Step]==2?FIntPoint(1280,720):V.Desktop) && V.Current.Scale==Scales[Step] &&
                V.Current.Rate==Rates[Step] && V.Current.Sync==(Step%2==0);
        };
        auto Select=[&](int Mode){ Invoke(FString::Printf(TEXT("video.mode.%d"),Mode)); };
        auto Restored=[&](){return V.Draft==Initial && V.Current==Initial && !V.Waiting() &&
            int(S->GetFullscreenMode())==Initial.Mode && S->GetScreenResolution()==Initial.Size;};
        switch(State++)
        {
            case 0:
                // OnViewportResized confirms the forced 1600x900 virtual
                // viewport during startup. Recover the player's profile from
                // disk without applying its window mode to the test machine.
                if(Pass>0)S->LoadSettings(true);
                Invoke(TEXT("options"));
                Invoke(TEXT("video"));
                if(!Check(Modal==ENightPopup::Video && V.Test,TEXT("opened via options")))return;
                V.Test=false;
                Initial=V.Current;
                Report(TEXT("cold"));
                if(Pass>0 && !Check(Matches(Pass-1),TEXT("cold reopen")))return;
                if(Pass==4)State=10;
                else if(Pass>0)State=5;
                break;
            case 1:
                Select(Initial.Mode==1?0:1);
                Invoke(TEXT("video.counter"));
                Invoke(TEXT("video.sync"));
                Invoke(TEXT("video.apply"));
                Check(V.Waiting() && V.Current==Initial,TEXT("unconfirmed draft"));
                break;
            case 2:
                Capture(TEXT("Undo"));
                break;
            case 3:
                Invoke(TEXT("video.undo"));
                if(!Check(Restored(),TEXT("manual revert")))return;
                Select(Initial.Mode==0?1:0);
                Invoke(TEXT("video.counter"));
                Invoke(TEXT("video.rate.next"));
                Invoke(TEXT("video.scale.next"));
                Invoke(TEXT("video.apply"));
                Before=Now;
                Check(V.Waiting() && V.Seconds()==15,TEXT("real countdown"));
                break;
            case 4:
                if(V.Waiting() && Now-Before<17.){--State;return;}
                UE_LOG(LogTemp,Display,TEXT("Night timeout %.3f"),Now-Before);
                if(!Check(Now-Before>=14.99 && Now-Before<17. && Restored(),TEXT("automatic revert")))return;
                Capture(TEXT("Restored"));
                break;
            case 5:
                Select(Modes[Pass]);
                if(Modes[Pass]==2)
                    for(int I=0;I<V.Sizes.Num() && V.Draft.Size!=FIntPoint(1280,720);++I)Invoke(TEXT("video.size.next"));
                for(int I=0;I<15 && V.Draft.Rate!=Rates[Pass];++I)Invoke(TEXT("video.rate.next"));
                for(int I=0;I<8 && V.Draft.Scale!=Scales[Pass];++I)Invoke(TEXT("video.scale.prev"));
                if(V.Draft.Sync!=(Pass%2==0))Invoke(TEXT("video.sync"));
                #if NIGHT_TEST_COUNTER
                if(V.Draft.Counter!=(Pass==0 || Pass==3))Invoke(TEXT("video.counter"));
                #endif
                Choice=V.Draft;
                Check(V.Changed() && Choice.Mode==Modes[Pass],TEXT("select"));
                break;
            case 6:
                Capture(TEXT("Choice"));
                break;
            case 7:
                Invoke(TEXT("video.apply"));
                if(!Check(V.Waiting()==(Choice.Mode!=Initial.Mode || Choice.Size!=Initial.Size),TEXT("confirmation only for display changes")))return;
                break;
            case 8:
                if(V.Waiting())Invoke(TEXT("video.keep"));
                if(!Check(!V.Waiting() && V.Current==Choice && Modal==ENightPopup::Options,TEXT("accepted")))return;
                break;
            case 9:
                Invoke(TEXT("video"));
                Report(TEXT("menu"));
                if(!Check(Matches(Pass) && V.Current==Choice,TEXT("menu reopen")))return;
                break;
            case 10:
                Capture(TEXT("Loaded"));
                break;
            case 11:
                UE_LOG(LogTemp,Display,TEXT("Night display complete %d"),Pass);
                TestStep=-1;
                FPlatformMisc::RequestExit(false);
                break;
        }
        return;
    }
'''

def prepare(target,base):
    target.mkdir(exist_ok=False)
    for name in ('Source','Config','Content','PromptsNight.uproject'):
        path=base/name
        cp(path if path.exists() else ROOT/name,target/name)
    (target/'Tools').mkdir()
    cp(ROOT/'Tools/ue.sh',target/'Tools/ue.sh')
    code=target/'Source/PromptsNight'
    video=code/'NightVideo.cpp'
    s=video.read_text()
    anchor='    auto* Client=World?World->GetGameViewport():nullptr;\n    FViewport* View=Client?Client->Viewport:nullptr;'
    assert s.count(anchor)==1 and s.count('Settings->ApplyResolutionSettings(false);')==1
    video.write_text(s.replace(anchor,'    FViewport* View=nullptr;').replace('Settings->ApplyResolutionSettings(false);',
        'UE_LOG(LogTemp,Display,TEXT("Night request %d %dx%d"),Value.Mode,Value.Size.X,Value.Size.Y);'))
    p=code/'NightExercise.cpp'
    inc='#include "Engine/Engine.h"\n#include "GameFramework/GameUserSettings.h"\n#include "Misc/ConfigCacheIni.h"\n'
    s=p.read_text()
    anchor='    if(Scenario==TEXT("joints") && TestStep>=2)'
    assert s.count(anchor)==1
    inc+='#define NIGHT_TEST_COUNTER '+str(int('::LoadCounter()' in video.read_text()))+'\n'
    p.write_text(s.replace('#include "NightPilot.h"\n','#include "NightPilot.h"\n'+inc).replace(anchor,DRILL+anchor))

def check(report):
    passes=report['runs']
    assert len(passes)==5
    expected=[(0,60,90,True),(1,75,80,False),(2,90,70,True),(2,144,100,False),(2,144,100,False)]
    fields=0
    defaults=(QA/report['base']/'Config/DefaultGameUserSettings.ini').read_text()
    default_sync=re.search(r'(?m)^bUseVSync=(.+)$',defaults)[1]
    report['defaultVSync']=default_sync
    for row,(mode,rate,scale,sync) in zip(passes,expected):
        saved=row['persisted']
        assert int(saved['FullscreenMode'])==int(saved['LastConfirmedFullscreenMode'])==mode
        x=int(saved['ResolutionSizeX'])
        y=int(saved['ResolutionSizeY'])
        assert x==int(saved['LastUserConfirmedResolutionSizeX'])
        assert y==int(saved['LastUserConfirmedResolutionSizeY'])
        assert saved.get('bUseVSync',default_sync)==str(sync) and float(saved['FrameRateLimit'])==rate
        assert float(saved['sg.ResolutionQuality'])==scale
        event=f'mode={mode} size={x}x{y} rate={rate} scale={scale} sync={int(sync)} confirmed={mode} {x}x{y}'
        i=row['pass']
        if 'ShowFrameRate' in saved or any('FPS counts' in line for line in row['events']):
            assert saved.get('ShowFrameRate','False').lower()==str(i in (0,3,4)).lower(), (i,saved)
        if i<4:
            assert 'observed menu '+event in row['events']
            assert 'observed cold '+event in passes[i+1]['events']
        fields+=len(saved)
    elapsed=float(next(s.split()[-1] for s in passes[0]['events'] if s.startswith('timeout ')))
    assert 14.99<=elapsed<17.
    report.update(timeoutSeconds=elapsed,verifiedIniFields=fields,
       test='Five Mac Unreal development processes share a private GameUserSettings.ini. Each restart reloads settings from disk after the offscreen viewport forces 1600 by 900. The virtual display substitutes the requested size and mode for the viewport and intercepts ApplyResolutionSettings. No physical monitor changes are tested.',
       sequence=['Fullscreen','Borderless','Windowed','Frame cap, render scale and VSync only','Final reopen'])
    return report

def run(target,case):
    profile=target/'Saved'/case
    profile.mkdir(parents=True,exist_ok=False)
    parts=[]
    for i in range(5):
        tag=case+str(i)
        log=profile/f'pass{i}.log'
        with log.open('w') as f:
            p=subprocess.run(['bash','Tools/ue.sh','exercise','-NightExercise=display','-NightLimit=150',
                        '-NightSandbox',f'-NightCache={tag}',f'-NightOut={tag}',f'-NightReopen={i}',
                        f'-UserDir={profile}/'],stdout=f,stderr=subprocess.STDOUT,cwd=target,timeout=180)
        events=re.findall(r'LogTemp: Display: Night (display .+|observed .+|timeout .+|request .+|settings .+)',log.read_text(errors='replace'))
        print(tag,p.returncode,*events,sep='\n',flush=True)
        if p.returncode or f'display complete {i}' not in events or any('FAIL' in x for x in events):
            raise RuntimeError(log)
        path=Path(next(e[9:] for e in events if e.startswith('settings ')))
        assert path.resolve().is_relative_to(target.resolve())
        text=path.read_text()
        (profile/f'pass{i}.ini').write_text(text)
        parts.append({'pass':i,'events':[e for e in events if not e.startswith('settings ')],
                      'persisted':dict(re.findall(r'^(FullscreenMode|ResolutionSize[XY]|LastConfirmedFullscreenMode|LastUserConfirmedResolutionSize[XY]|bUseVSync|FrameRateLimit|sg.ResolutionQuality|ShowFrameRate)=(.*)$',text,re.M))})
    report={'test':'Unreal development game. Separate Mac process per pass. Private GameUserSettings.ini. Test substitutes the requested resolution and mode for the viewport and intercepts ApplyResolutionSettings. No physical display changes.','base':target.name,'checks':sum(e.startswith('display pass') for a in parts for e in a['events']),'runs':parts}
    (profile/'Display.json').write_text(json.dumps(check(report),indent=2)+'\n')

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('key',type=str)
    parser.add_argument('--prepare',type=str)
    parser.add_argument('--run',type=str)
    args=parser.parse_args()
    assert all(not v or v.isalnum() for v in (args.key,args.prepare,args.run))
    if args.prepare:
        prepare(QA/args.key,ROOT if args.prepare=='current' else QA/args.prepare)
    if args.run:
        run(QA/args.key,args.run)
