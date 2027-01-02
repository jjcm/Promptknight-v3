#include "NightFighter.h"
#include "NightCanvas.h"
#include "Misc/App.h"
#include "NightPilot.h"
#include "NightOnline.h"
#include "NightBook.h"
#include "NightForge.h"
#include "Engine/Texture2D.h"

namespace Ink
{
void FUI::Dialog()
{
    Rect(L,Y0,R-L,Y1-Y0,Hue(0x040920,.75));
    auto Panel=[&](FString Title,ESign Icon,double W,double Top,double Bottom)
    {
        double X=800-W*.5;
        Box(X-3,Top+7,W+6,Bottom-Top,Tint(Night,.62),28);
        Box(X-1,Top-1,W+2,Bottom-Top+2,Hue(0x54638a),26);
        Box(X,Top,W,Bottom-Top,Hue(0x171e42),25);
        Sign(Icon,X+61,Top+57,39,Sea);
        Text(Title,X+100,Top+55,45,Paper,Tall);
        Small(TEXT("back"),Close,X+W-53,Top+53,46);
    };
    if(P.Modal==ENightPopup::Catalog && P.CanUseMotionLab() && P.Screen==ENightScreen::Studio)
    {
        const auto Cast=P.LabCast();
        const int Count=Cast.Num(),Pages=FMath::Max(1,FMath::DivideAndRoundUp(Count,ANightPilot::CatalogSize));
        const int Page=FMath::Clamp(P.CatalogPage,0,Pages-1);
        Panel(TEXT("ALL SKINS"),Lab,1150,57,843);
        Text(P.Service && P.Service->LabLoading()?TEXT("Syncing…"):FString::Printf(TEXT("%d models"),Count),
            510,114,21,Sea,Bold);
        Text(TEXT("Motion Lab previews only. Your lobby skin stays the same."),270,161,20,Soft,Normal);
        for(int Index=0;Index<ANightPilot::CatalogSize;++Index)
        {
            const int I=Page*ANightPilot::CatalogSize+Index;
            if(!Cast.IsValidIndex(I))break;
            const FString& Key=Cast[I];
            const bool Current=P.StudioKey==Key;
            const auto Tag=TEXT("star.")+Key;
            const double X=268.+Index%5*215.,Y=194.+Index/5*185.;
            Box(X,Y,202,174,Current?Hue(0x404d45):Hot(Tag)?Hue(0x3c4870):Tint(Night,.69),14);
            Portrait(Key,X+43,Y+11,116,Current,Tag);
            Text(P.LabTitle(Key),X+101,Y+151,21,Current?Lime:Paper,Bold,Center,183);
            Tap(Tag,X,Y,202,174);
        }
        if(Page>0)Small(TEXT("catprev"),Prev,661,787,48);
        Text(FString::Printf(TEXT("%d  /  %d"),Page+1,Pages),800,787,23,Paper,Bold,Center);
        if(Page+1<Pages)Small(TEXT("catnext"),Next,939,787,48);
    }
    else if(P.Modal==ENightPopup::Name)
    {
        Panel(TEXT("PLAYER NAME"),Player,600,272,627);
        Field(TEXT("namebox"),P.AliasEdit,TEXT("Name"),549,400,502,71,P.Editing==ENightEdit::Name);
        Text(TEXT("Other players will see this name."),549,504,19,Soft,Normal);
        Button(TEXT("savename"),TEXT("SAVE"),549,541,503,58,true,Check,!P.AliasEdit.TrimStartAndEnd().IsEmpty());
    }
    else if(P.Modal==ENightPopup::Prompt)
    {
        Panel(TEXT("CREATE YOUR SKIN"),Wand,802,166,733);
        Text(TEXT("Describe your character, outfit and colors."),448,286,22,Paper,Normal);
        Field(TEXT("text"),P.Draft,TEXT("A little red fox with a canvas satchel and a blue scarf"),448,320,704,150,
              P.Editing==ENightEdit::Prompt);
        Text(TEXT("Body type is detected automatically."),449,496,18,Soft,Normal,Left,550);
        Text(FString::Printf(TEXT("%d / 240"),P.Draft.Len()),1153,496,17,Soft,Normal,Right);
        if(P.Service && !UNightForge::Local())
        {
            auto& Net=*P.Service;
            Sign(Clock,466,546,28,Lilac);
            Text(Net.QueueLabel(),497,546,21,Paper,Bold,Left,648);
            Text(TEXT("Win a match to keep your skin. You can play while it’s being made."),449,587,20,Soft,Normal,Left,699);
            Button(TEXT("net.studio"),Net.CanPay?TEXT("Image or $5 fast skin"):TEXT("Use a reference image"),448,627,333,64,false,Wand);
            const FString Label=Net.CurrentJob()?TEXT("CHECK PROGRESS"):!Net.SignedIn()?TEXT("SIGN IN TO CREATE"):
                Net.LocalGame()?TEXT("JOIN FREE QUEUE"):TEXT("OPEN STUDIO");
            Button(TEXT("make"),Label,801,622,351,73,true,Arrow,!Net.Submitting &&
                (Net.CurrentJob() || !Net.SignedIn() || P.Draft.TrimStartAndEnd().Len()>=3));
        }
        else
        {
            Sign(Clock,466,548,29,Lilac);
            Text(TEXT("Local studio    /    TRELLIS.2 and motion capture on Sabin"),497,533,20,Paper,Normal,Left,655);
            Text(TEXT("Usually 35–45 min plus queue and retries. Keep playing or come back."),497,565,20,Soft,Normal,Left,655);
            Text(TEXT("Win a match in this skin to keep it."),449,660,19,Soft,Normal,Left,351);
            Button(TEXT("make"),TEXT("CREATE SKIN"),826,622,326,74,true,Star,!P.Forge->Busy()&&P.Draft.TrimStartAndEnd().Len()>=3);
        }
    }
    else if(P.Modal==ENightPopup::Production)
    {
        auto& J=*P.Forge;
        if(J.Screening && J.Take){WatchTake();return;}
        Panel(TEXT("SKIN IN PRODUCTION"),Wand,938,94,806);
        const double X=376.;
        const FString Title=J.Title.IsEmpty()?TEXT("YOUR NEW SKIN"):J.Title.ToUpper();
        Box(X,207,354,354,Hue(0x242f5d),21);
        for(int I=0;I<20;++I)
            Disk(X+177,391,159-I*5,Tint(Sea,.008f));
        const bool Filmed=J.Take && J.Camera>0;
        if(Filmed)
        {
            const int Frame=J.Frame();
            Box(X+11,249,332,254,Hue(0x101735),10);
            SourceView(J.Camera,X+13,253,328,245);
            Tap(TEXT("footage"),X+10,213,334,294);
            Disk(X+22,230,5,J.TakePaused?Soft:Sea);
            Text(TEXT("SOURCE VIDEO"),X+37,230,20,Sea,Tall,Left,125);
            Text(J.TakeName,X+307,230,18,Paper,Tall,Right,143);
            Sign(J.TakePaused?Play:Pause,X+326,230,19,Paper);
            Box(X+13,501,(328.*(Frame+1))/J.Frames(),3,Lime,1);
        }
        else
        {
            if(J.Preview)
            {
                const double W=J.Preview->GetSizeX(),Height=J.Preview->GetSizeY();
                const double Scale=(J.SampleRig?(J.Take?196.:245.):J.Take?268.:324.)/FMath::Max(W,Height);
                Pic(J.Preview,X+177-W*Scale*.5,(J.SampleRig?(J.Take?353.:381.):J.Take?361.:384.)-Height*Scale*.5,W*Scale,Height*Scale);
            }
            else
            {
                Arc(X+177,377,54,Sea,T*.36,T*.36+.73,5);
                Sign(J.Stage==TEXT("queue")?Clock:Wand,X+177,377,56,Paper);
            }
            const bool Drawing=J.Art==TEXT("concept");
            const FString Medium=J.Preview?(Drawing?TEXT("CONCEPT"):TEXT("3D PREVIEW")):TEXT("SABIN");
            Cut(X+15,222,116,35,Drawing?Lilac:Sea,7.,5.);
            Text(Medium,X+73,239,21,Night,Tall,Center);
        }
        if(J.Take)
        {
            const TCHAR* Cams[]={TEXT("Model"),TEXT("Front"),TEXT("Side")};
            for(int I=0;I<3;++I)
            {
                const auto Tag=FString::Printf(TEXT("viewtake.%d"),I);
                const double A=X+11+112.*I;
                const bool Chosen=J.Camera==I;
                Tap(Tag,A,511,107,39);
                Box(A,511,107,39,Chosen?Paper:Hot(Tag)?Hue(0x495b86):Hue(0x334268),10);
                Text(Cams[I],A+53.5,530.5,18,Chosen?Night:Paper,Bold,Center);
            }
        }
        if(J.SampleRig)
        {
            // Enter the native Unreal viewer even while a new video is arriving.
            const double ButtonY=J.Take?457.:507.;
            if(!Filmed)
            {
                Tap(TEXT("inspect3d"),X+12,258,330,ButtonY-258.);
                Button(TEXT("inspect3d"),TEXT("INSPECT IN 3D"),X+73,ButtonY,208,42,true,Lab);
            }
            else
            {
                Tap(TEXT("inspect3d"),X+10,552,162,36);
                Sign(Lab,X+32,571,19,Sea);
                Text(TEXT("Inspect rig"),X+51,571,17,Hot(TEXT("inspect3d"))?Lime:Sea,Bold);
            }
        }
        if(Filmed)
        {
            Tap(TEXT("watchtake"),X+174,552,170,36);
            Sign(Dual,X+189,571,20,Lime);
            Text(TEXT("Full video"),X+207,571,17,Hot(TEXT("watchtake"))?Paper:Lime,Bold);
        }
        Text(Title,778,233,41,Paper,Tall,Left,444);
        Text(J.Line,779,281,22,Sea,Bold,Left,444);
        Box(780,313,441,8,Tint(Paper,.18),4);
        Box(780,313,441*FMath::Max(.016f,J.Progress),8,Lime,4);
        Text(FString::Printf(TEXT("%d%%"),FMath::RoundToInt(J.Progress*100)),780,346,19,Lime,Bold);
        const FString ETA=J.Estimate();
        Text(!ETA.IsEmpty()?ETA:TEXT("Updates automatically"),1222,346,18,Soft,Normal,Right);
        const TCHAR* Steps[]={TEXT("Draw the character"),TEXT("Build the mesh with TRELLIS.2"),
            TEXT("Fit the skeleton and motion tracker"),TEXT("Film movement and weapon poses"),
            TEXT("Fit motion and check contact"),TEXT("Deliver to your locker")};
        const int At=J.Progress<.07?0:J.Progress<.159?1:J.Progress<.30?2:J.Progress<.791?3:J.Progress<.981?4:5;
        bool Waiting=J.Stage==TEXT("queue") || J.Stage==TEXT("reconnect");
        for(int I=0;I<6;++I)
        {
            const double Y=397+I*37.;
            const bool Live=I==At && !Waiting;
            const bool Done=I<At;
            const C Color=Done?Sea:Live?Lime:Soft;
            if(I<5)Line({793,Y+9.},{793,Y+28.},2.,Tint(Color,.42));
            Disk(793,Y,11.,Done?Sea:Live?Lime:Hue(0x36436d));
            if(Done)Sign(Check,793,Y,13,Night);
            else if(Live)Disk(793,Y,4,Night);
            Text(Steps[I],819,Y,19,Live?Paper:Color,Live?Bold:Normal,Left,402);
        }
        const auto Parts=Wrap(Book.PendingText,18,Normal,354,4);
        for(int I=0;I<Parts.Num();++I)Text(Parts[I],X,600+I*20,18,Soft,Normal);
        Line({X,681.},{1224.,681.},2.,Hue(0x37456a));
        Text(TEXT("You can play or close the game."),X,718,20,Paper,Bold);
        Text(TEXT("Your trial will be waiting when the skin is ready."),X,748,19,Soft,Normal,Left,536);
        Button(TEXT("back"),TEXT("BACK TO PLAY"),949,702,274,65,true,Play);
    }
    else if(P.Modal==ENightPopup::Pause)
    {
        Panel(State.Practice?TEXT("ISLAND PRACTICE"):TEXT("MATCH MENU"),Options,536,148,752);
        Text(State.Practice?TEXT("Your trial stays in your locker."):TEXT("The match is still running."),800,266,21,Sea,Bold,Center);
        Button(TEXT("resume"),TEXT("RESUME"),592,323,416,75,true,Play);
        Button(TEXT("help"),TEXT("Controls"),592,424,416,65,false,List);
        Button(TEXT("options"),TEXT("Settings"),592,511,416,65,false,Options);
        Button(TEXT("leave"),State.Practice?TEXT("End practice"):TEXT("Leave match"),592,643,416,58);
    }
    else if(P.Modal==ENightPopup::Depart)
    {
        bool Online=P.GetNetMode()!=NM_Standalone;
        bool Room=Online&&!P.InBattle();
        bool Quitting=!P.InBattle()&&!Online;
        bool Host=Online && P.IsHost();
        Panel(State.Practice?TEXT("END PRACTICE?"):Quitting?TEXT("QUIT GAME?"):Room?(Host?TEXT("CLOSE ROOM?"):TEXT("LEAVE CREW?")):TEXT("LEAVE MATCH?"),Back,652,248,652);
        auto* Skin=Book.Find(Book.Selected);
        FString Body=State.Practice?TEXT("Return to the lobby. Your trial stays available and your match record stays the same."):Quitting?TEXT("Your locker is saved on this device."):Room?
            (Host?TEXT("Everyone in your crew will return to their own lobby."):TEXT("You can rejoin until the match starts.")):
            Skin && Skin->Kept()?TEXT("Your skin is yours to keep. Leaving counts as a loss."):
            Skin && Skin->Imperfect?TEXT("Leaving counts as a loss and deletes this imperfect trial."):
            TEXT("Leaving counts as a loss. Your trial will go into the Blender.");
        const bool Early=P.CanLeaveEarly();
        if(Early)
        {
            Body=TEXT("Leaving counts as a loss. Your squad won’t be able to revive you.");
            if(Skin && !Skin->Kept())Body+=Skin->Imperfect?TEXT(" This imperfect trial will be deleted."):TEXT(" Your trial goes to the Blender.");
            if(!P.PlayingFor.IsEmpty())Body=TEXT("Your squad won’t be able to revive this character. Your locker stays unchanged.");
            if(Host)Body+=TEXT(" Keep the game open to host until the match ends.");
        }
        else if(Online && P.InBattle() && P.Service && P.Service->Matched() && P.Fighter() && P.Fighter()->Alive())
        {
            Body=P.PlayingFor.IsEmpty()?TEXT("A squad observer can take over your character. Otherwise leaving counts as a loss."):
                TEXT("Leave this character to another squad observer. Your own locker is unchanged.");
            if(Host)Body+=TEXT(" Keep the game open to host until the match ends.");
            Host=false;
        }
        else if(Host&&!Room)Body+=TEXT(" This also closes the room for everyone.");
        auto Lines=Wrap(Body,23,Normal,546,4);
        for(int J=0;J<Lines.Num();++J)Text(Lines[J],526,394+J*32,23,Paper,Normal,Left,554);
        Button(TEXT("back"),TEXT("STAY"),530,535,248,66,true);
        Button(TEXT("quitround"),P.LeavingEarly?TEXT("Saving…"):Quitting?TEXT("Quit"):Host&&!Early?TEXT("Close room"):TEXT("Leave"),816,535,253,66,false,-1,!P.LeavingEarly);
    }
    else if(P.Modal==ENightPopup::Options)
    {
        Panel(TEXT("SETTINGS"),Options,746,93,807);
        Tap(TEXT("logs"),741,127,122,48);
        const bool Logs=Hot(TEXT("logs"));
        Box(741,127,122,48,Logs?Paper:Blue,14);
        Text(TEXT("Show logs"),802,151,19,Logs?Night:Paper,Bold,Center,108);
        Tap(TEXT("video"),876,127,195,48);
        const bool HoverVideo=Hot(TEXT("video"));
        Box(876,127,195,48,HoverVideo?Paper:Blue,14);
        Text(TEXT("Video settings"),892,151,19,HoverVideo?Night:Paper,Bold,Left,135);
        Sign(Next,1049,151,18,HoverVideo?Night:Sea);
        auto Slider=[&](const TCHAR* Name,const TCHAR* Label,double Y,float Fraction,FString Value)
        {
            Tap(Name,754,Y-23,280,46);
            Text(Label,481,Y,22,Paper);
            Box(754,Y-4,280,8,Tint(Paper,.21),4);
            Box(754,Y-4,Fraction*280,8,Sea,4);
            Disk(754+Fraction*280,Y,Hot(Name)?13.5:10.,Hot(Name)?Lime:Paper);
            Text(Value,1116,Y,20,Paper,Bold,Right);
        };
        Slider(TEXT("level.volume"),TEXT("Effects"),231,Book.Volume,FString::Printf(TEXT("%.0f%%"),Book.Volume*100.f));
        Slider(TEXT("level.music"),TEXT("Music"),284,Book.Music,FString::Printf(TEXT("%.0f%%"),Book.Music*100.f));
        auto Switch=[&](const TCHAR* Tag,const TCHAR* Label,double Y,bool On)
        {
            Text(Label,481,Y,22,Paper);
            Tap(Tag,473,Y-27,646,54);
            Box(1032,Y-18,81,36,On?(Hot(Tag)?Paper:Lime):(Hot(Tag)?Hue(0x49557d):Blue),18);
            Disk(1051+(On?43:0),Y,12,On?Night:Soft);
        };
        Switch(TEXT("mute.blur"),TEXT("Mute when unfocused"),337,FApp::GetUnfocusedVolumeMultiplier()<=0.f);
        Rect(479,372,640,1,Tint(Paper,.16));
        Slider(TEXT("level.mouse"),TEXT("Look sensitivity"),408,(Book.Sensitivity-.15f)/3.85f,FString::Printf(TEXT("%.2f"),Book.Sensitivity));
        Switch(TEXT("invert"),TEXT("Invert vertical look"),461,Book.Invert);
        Switch(TEXT("shake"),TEXT("Camera kick"),515,Book.Shake);
        Switch(TEXT("slopes"),TEXT("Follow steep slopes"),569,Book.FollowSlope);
        Switch(TEXT("hints"),TEXT("Control hints"),623,Book.ShowHints);
        Rect(479,658,640,1,Tint(Paper,.16));
        Button(TEXT("back"),TEXT("DONE"),489,690,290,69,true,Check);
        if(!P.HostingOnly)Button(TEXT("leave"),State.Practice?TEXT("End practice"):P.InBattle()?TEXT("Leave match"):State.InRoom()?TEXT("Leave crew"):TEXT("Quit game"),831,690,281,69);
    }
    else if(P.Modal==ENightPopup::Video)
    {
        const auto& Video=P.DisplayOptions;
        const auto& Choice=Video.Draft;
        if(Video.Waiting())
        {
            Panel(TEXT("KEEP THIS DISPLAY?"),Timer,790,241,660);
            Text(FString(FNightVideo::ModeName(Choice.Mode))+TEXT("   ·   ")+Video.SizeLabel(),
                800,378,31,Paper,Tall,Center,620);
            Text(FString::Printf(TEXT("Reverting to your previous display in %d seconds."),Video.Seconds()),
                800,443,22,Sea,Bold,Center,638);
            Box(506,496,588,7,Blue,3);
            if(Video.Seconds()>0)Box(506,496,588.*Video.Seconds()/15.,7,Sea,3);
            Button(TEXT("video.undo"),TEXT("Revert"),496,544,286,70);
            Button(TEXT("video.keep"),TEXT("KEEP"),819,544,286,70,true,Check);
            return;
        }
        Panel(TEXT("VIDEO SETTINGS"),Options,840,30,870);
        Text(TEXT("Display mode"),435,145,22,Paper);
        for(int Index=0;Index<3;++Index)
        {
            FString Tag=FString::Printf(TEXT("video.mode.%d"),Index);
            const bool On=Choice.Mode==Index;
            const double X=435.+Index*247.;
            Tap(Tag,X,171,235,56);
            Box(X,171,235,56,Hot(Tag)?Paper:On?Sea:Blue,14);
            Text(FNightVideo::ModeName(Index),X+117.5,199,22,On||Hot(Tag)?Night:Paper,Bold,Center,194);
        }
        auto Pick=[&](const TCHAR* Tag,const TCHAR* Name,const FString& Value,double Y,bool CanChange)
        {
            Text(Name,435,Y,22,Paper);
            Box(824,Y-25,341,50,Tint(Night,.63),14);
            if(CanChange)
            {
                Small(FString(Tag)+TEXT(".prev"),Prev,847,Y,44);
                Small(FString(Tag)+TEXT(".next"),Next,1142,Y,44);
            }
            Text(Value,994.5,Y,22,CanChange?Paper:Soft,Bold,Center,CanChange?238:319);
        };
        Pick(TEXT("video.size"),TEXT("Resolution"),Video.SizeLabel(),261,Video.Sizes.Num()>1);
        Pick(TEXT("video.scale"),TEXT("3D render scale"),FString::Printf(TEXT("%d%%"),Choice.Scale),318,true);
        Pick(TEXT("video.quality"),TEXT("Graphics preset"),FNightVideo::QualityName(Choice.Quality),375,true);
        Pick(TEXT("video.rate"),TEXT("Frame rate limit"),Choice.Rate>0?FString::Printf(TEXT("%d FPS"),Choice.Rate):
            FString(TEXT("Unlimited")),432,true);
        auto Option=[&](const TCHAR* Tag,const TCHAR* Label,double X,double Y,bool On,bool Enabled=true)
        {
            Text(Label,X,Y,22,Enabled?Paper:Soft,Bold,Left,Enabled?235:200);
            if(!Enabled)
            {
                Text(TEXT("Quality only"),X+331,Y,17,Soft,Bold,Right,125);
                return;
            }
            Tap(Tag,X-5.,Y-23.,341,46);
            const bool Bright=Hot(Tag);
            Box(X+250.,Y-18.,81,36,On?(Bright?Paper:Lime):(Bright?Hue(0x49557d):Blue),18);
            Disk(X+269.+(On?43:0),Y,12,On?Night:Soft);
        };
        Option(TEXT("video.sync"),TEXT("Vertical sync"),435,490,Choice.Sync);
        Option(TEXT("video.counter"),TEXT("Show FPS"),832,490,Choice.Counter);
        Rect(435,521,730,1,Tint(Paper,.16));
        Text(TEXT("ATMOSPHERE"),435,545,23,Sea,Tall);
        Option(TEXT("video.volume"),TEXT("Volumetric fog"),435,586,Choice.VolumeEnabled(),Choice.Quality==0);
        Option(TEXT("video.shafts"),TEXT("Sun shafts"),832,586,Choice.Shafts);
        Option(TEXT("video.lamps"),TEXT("Lantern light"),435,634,Choice.LampGlow);
        Option(TEXT("video.flecks"),TEXT("Airborne detail"),832,634,Choice.Flecks);
        Option(TEXT("video.trails"),TEXT("Speed trails"),435,682,Choice.SpeedTrails);
        Option(TEXT("video.biome"),TEXT("Biome color"),832,682,Choice.BiomeColor);
        Option(TEXT("video.scenery"),TEXT("Scenery details"),435,730,Choice.Scenery);
        Option(TEXT("video.tracks"),TEXT("Deep tracks"),832,730,Choice.Tracks);
        const TCHAR* Hint=Hot(TEXT("video.volume"))?TEXT("Light through mist in the mountains and woods"):
            Hot(TEXT("video.shafts"))?TEXT("Rays around the sun through trees and clouds"):
            Hot(TEXT("video.lamps"))?TEXT("Light cast by nearby lanterns and fires"):
            Hot(TEXT("video.flecks"))?TEXT("Petals, drifting seeds, snow and smoke"):
            Hot(TEXT("video.trails"))?TEXT("Wisps at the edges of the screen at high speed"):
            Hot(TEXT("video.biome"))?TEXT("Regional colors that blend as you travel"):
            Hot(TEXT("video.scenery"))?TEXT("Cloth, signs, lit panes, fallen petals, birds and breath"):
            Hot(TEXT("video.tracks"))?TEXT("Keep your prints longer in sand and snow"):
            TEXT("Wind and storm cues stay visible");
        Text(Hint,1163,545,18,Soft,Bold,Right,535);
        Button(TEXT("back"),TEXT("Back"),435,777,333,70,false,Back);
        Button(TEXT("video.apply"),TEXT("APPLY"),833,777,332,70,true,Check,Video.Changed());
    }
    else if(P.Modal==ENightPopup::Help)
    {
        Panel(TEXT("CONTROLS"),List,978,117,783);
        struct FHelp {const TCHAR* Key;const TCHAR* Label;};
        const FHelp Rows[]={
            {TEXT("W A S D"),TEXT("Move or steer")},{TEXT("Mouse 1"),TEXT("Fire · Use item · Swing · Honk")},
            {TEXT("Space"),TEXT("Jump · Climb · Brake in car")},{TEXT("Mouse 2"),TEXT("Aim")},
            {TEXT("Shift"),TEXT("Sprint · Boost while driving")},{TEXT("1 – 5"),TEXT("Select gun or item")},
            {TEXT("Alt"),TEXT("Walk")},{TEXT("Q  /  Scroll"),TEXT("Cycle loadout")},
            {TEXT("C  /  Ctrl"),TEXT("Crouch · Slide on a run")},{TEXT("R"),TEXT("Reload · Radio when driving")},
            {TEXT("E"),TEXT("Loot · Revive · Enter or exit")},{TEXT("M"),TEXT("Map · Click or M3 to mark")},
            {TEXT("F"),TEXT("Equip hammer")},{TEXT("V"),TEXT("Quick strike")},
            {TEXT("Z"),TEXT("Drop gun or one item")},{TEXT("X"),TEXT("Drop spare ammo")},
            {TEXT("G / H"),TEXT("Quick heal or shield")},{TEXT("Mouse 3"),TEXT("Ping a point for your squad")},
            {TEXT("B"),TEXT("Use nearby item now")},{TEXT("Hold E"),TEXT("Upgrade or swap gun")},
            {TEXT("Hold T"),TEXT("Minimap cursor")},{TEXT("Scroll"),TEXT("Zoom over a map")},
            {TEXT("Esc"),TEXT("Match menu")},{TEXT("Hold Tab"),TEXT("Manage inventory")}};
        for(int J=0;J<UE_ARRAY_COUNT(Rows);++J)
        {
            const double X=368+J%2*447,Y=229+J/2*38;
            Key(Rows[J].Key,X+62.5,Y,125,33);
            Text(Rows[J].Label,X+146,Y,21,Paper,Normal,Left,275);
        }
        Button(TEXT("back"),TEXT("GOT IT"),646,674,308,66,true,Check);
    }
}
}
