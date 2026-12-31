#include "NightWing.h"
#include "NightFighter.h"
#include "NightEvents.h"
#include "Wardrobe.h"
#include "Performer.h"
#include "ReefGeometry.h"

namespace NightLift
{
    using namespace Reef;
    static V Panel(double U,double T,double S)
    {
        const double Chord=135.-85.*U-32.*U*U;
        const double Leading=81.-156.*pow(U,1.88);
        const double Rib=FMath::Square(sin(8.*PI*U));
        const double Height=17.*sin(PI*T)-5.*T-43.*U*U+7.2*cos(PI*U*2.)+4.*Rib*sin(PI*T);
        return V(Leading-T*Chord,207.*U*S,Height);
    }
    static V Skin(const FNightRig& Rig,TConstArrayView<FTransform> Pose,int Index)
    {
        const auto& A=Rig.Surface.Vertices[Index];
        V At(0.);
        for(int K=0;K<4;++K)
        {
            if(!A.Weight[K])continue;
            const int J=A.Joint[K];
            At+=Pose[J].TransformPositionNoScale(V(A.Bind-Rig.Rest[J]))*(A.Weight[K]/255.);
        }
        return At;
    }

    static int MountOn(const FNightRig& Rig,double Sign,double Aft=0.,double Spread=1.)
    {
        const double H=Rig.Dimensions.Z;
        const bool Pack=Rig.IsHuman();
        const bool Low=Rig.IsRay() || Rig.IsCrawler() || Rig.IsHound();
        auto Joint=[&](FName K){return V(Rig.Rest[FMath::Max(0,Rig.Bone(K))]);};
        V Center=Joint("pelvis");
        double Width=17;
        if(Pack)
        {
            Center=FMath::Lerp(Joint("chest"),Joint("neck"),.11);
            Center.Z+=Aft;
            // Keep the harness on the inside of the shoulder plates.
            // The plates roll back when both arms absorb the landing.
            const double Belt=FMath::Abs(Joint("shoulderR").Y);
            Width=Spread*FMath::Clamp(Belt*(.341+.239*FMath::SmoothStep(24.,32.,Belt)),8.21,34.);
        }
        else if(Rig.IsHound())
        {
            Center=FMath::Lerp(Joint("chest"),Joint("waist"),.48)-V(Aft,0,0);
            Width=Spread*FMath::Clamp(H*.078,6.,17.);
        }
        else if(Rig.IsSerpent()){Center=Joint("rise3");Width=6.;}
        else if(Rig.IsOctopus()){Center=Joint("head");Center.Z+=.086*H;Width=.118*H;}
        else if(Rig.IsHover()){Center=Joint("chest");Width=FMath::Clamp(Rig.Dimensions.Y*.145,7.,20.);}
        else if(Rig.IsRay()){Center=Joint("pelvis")-V(Aft,0,0);Width=Spread*FMath::Clamp(.059*Rig.Dimensions.Y,8.,16.);}
        else if(Rig.IsCrawler()){Center=Joint("pelvis");Width=13.;}

        // Pick the outside of the torso, avoiding nearby hands, ears and
        // streamers. Long animals take the load across the back, upright
        // actors on a pair of shoulder plates.
        const V Up=Low?V(0,0,1):V(-1,0,0);
        const V Side(0,Sign,0);
        const V Along=Up^Side;
        double Best=-DBL_MAX;
        int Id=INDEX_NONE;
        TArray<bool,TInlineAllocator<96>> Support;
        for(FName Name:Rig.Names)
        {
            const bool Torso=Name=="pelvis" || Name=="waist" || Name=="chest";
            const bool Shell=Rig.IsCrawler() && Name=="abdomen";
            const bool Hood=Rig.IsSerpent() && (Name=="rise2" || Name=="rise3" || Name=="neck");
            const bool Head=Name=="head" && (Rig.IsHover() || Rig.IsOctopus());
            const bool Rib=Pack && (Name=="clavicleL" || Name=="clavicleR");
            Support.Add(Rig.IsRigid() || Torso || Shell || Hood || Head || Rib);
        }
        const double Band=FMath::Clamp(H*.068,5.,12.);
        for(int I=0;I<Rig.Surface.Vertices.Num();++I)
        {
            const auto& A=Rig.Surface.Vertices[I];
            const V D=V(A.Bind)-Center;
            const double Across=D|Side;
            const double Reach=D|Up;
            double Quality=Reach-FMath::Square(Across-Width)/(.62*Width)-FMath::Square(D|Along)/Band;
            if(Across<.43*Width)Quality-=130.;
            if(Reach<0)Quality-=35.;
            // A raised ear can project over the back of a small animal.
            // Never attach to it, even if the cable could reach it cleanly.
            // A blend along the shoulder seam can have several torso
            // weights and still follow an arm. The largest influence must
            // carry the load through the torso, including on tiny chests.
            int Major=0;
            for(int K=1;K<4;++K)if(A.Weight[K]>A.Weight[Major])Major=K;
            if(Pack && (!Support[A.Joint[Major]] || A.Vital>127))Quality-=1000.;
            int Coverage=0;
            for(int K=0;K<4;++K)if(A.Weight[K] && Support[A.Joint[K]])Coverage+=A.Weight[K];
            Quality-=FMath::Max(0.,(156.-Coverage)*.7);
            if(Coverage<67)Quality-=275.;
            if(Quality>Best){Best=Quality;Id=I;}
        }
        return Id;
    }

    static V PackAxis(const FNightRig& Rig,int Vertex,double Side,double Rake,double Reach=32.)
    {
        const double Span=FMath::Abs(Rig.Surface.Vertices[Vertex].Bind.Y);
        const double Broad=FMath::SmoothStep(15.,22.,Span);
        const double Splay=1.2+6.8*FMath::SmoothStep(10.,15.,Span)+8.*Broad;
        return V(-32.,Splay*Side,14.+5.*Broad+Rake)*(Reach/32.);
    }
}

void FNightRiser::Bind(const FNightRig& Rig)
{
    if(Rig.Rest.IsEmpty() || Rig.Surface.Vertices.IsEmpty())return;
    Mount[0]=NightLift::MountOn(Rig,-1.);
    Mount[1]=NightLift::MountOn(Rig,1.);
    // A wing root or horn can travel over a perfectly good socket in
    // the reference pose. Test paired saddles against the whole stroke.
    struct FSeat
    {
        int Mounts[2];
        FVector Points[2];
        double Clearance=8.,Travel=0.;
    };
    TArray<FSeat,TInlineAllocator<10>> Choices;
    if(Rig.IsRay())
    {
        FSeat Original;
        Original.Mounts[0]=Mount[0];
        Original.Mounts[1]=Mount[1];
        Choices.Add(Original);
        for(double Aft:{5.,10.,17.,-6.})
        for(double Spread:{.78,1.12})
        {
            FSeat Option;
            Option.Mounts[0]=NightLift::MountOn(Rig,-1.,Aft,Spread);
            Option.Mounts[1]=NightLift::MountOn(Rig,1.,Aft,Spread);
            Option.Travel=.031*FMath::Abs(Aft)+.14*FMath::Abs(Spread-1.);
            Choices.Add(Option);
        }
    }
    // Keep both fasteners inside the moving shoulder seams. Try the
    // middle of the pack first, then lower and narrower pairs. Evaluate
    // a sleeve against the triangles, not just nearby mesh vertices. A
    // sparse coat can have a large face and no vertex along the post.
    struct FStud
    {
        int Indices[2];
        double Rake;
    };
    TArray<FStud,TInlineAllocator<64>> Posts;
    PackRake=0.;
    PackReach=32.;
    FNightShape Back;
    TArray<TArray<FTransform>> Samples;
    if(Rig.IsHuman())
    {
        for(int Site=0;Site<5;++Site)
        {
            const double Offset[]={0.,-1.,-2.,4.,-6.};
            const double Ratio[]={1.,.59,.7,.83,.74};
            const int Left=Site?NightLift::MountOn(Rig,-1.,Offset[Site],Ratio[Site]):Mount[0];
            const int Right=Site?NightLift::MountOn(Rig,1.,Offset[Site],Ratio[Site]):Mount[1];
            if(Rig.Surface.Vertices[Right].Bind.Y-Rig.Surface.Vertices[Left].Bind.Y<7.)continue;
            for(double Rake:{0.,-5.,5.,-10.,-15.,10.,-20.,15.,-25.,20.,-30.,-35.,-40.,-45.})
                Posts.Add(FStud{{Left,Right},Rake});
        }
    }
    else if(Rig.IsHound())
    {
        // The neck can fold far behind the withers on a broad-headed dog.
        // Try the normal pair first and move the load back only if a support
        // sweeps into the head during the actual glide or landing approach.
        for(double Aft:{0.,4.,9.,15.,23.})
        for(double Spread:{1.,1.29})
        {
            const int Left=NightLift::MountOn(Rig,-1.,Aft,Spread);
            const int Right=NightLift::MountOn(Rig,1.,Aft,Spread);
            if(Rig.Surface.Vertices[Right].Bind.Y-Rig.Surface.Vertices[Left].Bind.Y<7.)continue;
            for(double Rake:{0.,-5.,-11.})Posts.Add(FStud{{Left,Right},Rake});
        }
    }
    double Top=0,Tip=0;
    if(const auto* Track=Rig.Find("glide"))
    {
        // A time-independent roof avoids bobbing as the character moves
        // below it. Include the additional height used in the lab.
        TArray<FTransform> Bone;
        Bone.SetNum(Rig.Rest.Num());
        const int32 Stride=Rig.IsHound()?1:FMath::Max(1,Track->Frames.Num()/13);
        for(int I=0;I<Track->Frames.Num();I+=Stride)
        {
            const auto& Frame=Track->Frames[I];
            for(int J=0;J<Rig.Rest.Num();++J)
            {
                int P=Rig.Parents[J];
                const FTransform Delta(FQuat(Frame.Rotations[J]),FVector(P<0?Frame.Root:Rig.Rest[J]-Rig.Rest[P]));
                Bone[J]=P<0?Delta:Delta*Bone[P];
            }
            const FVector LeftPin=NightLift::Skin(Rig,Bone,Mount[0]);
            const FVector RightPin=NightLift::Skin(Rig,Bone,Mount[1]);
            const double Seat=FMath::Min(LeftPin.Z,RightPin.Z);
            for(auto& Choice:Choices)
            {
                for(int K=0;K<2;++K)Choice.Points[K]=NightLift::Skin(Rig,Bone,Choice.Mounts[K]);
                if(FVector::Distance(Choice.Points[0],Choice.Points[1])<9.)Choice.Travel+=2.;
            }
            if(!Posts.IsEmpty())Samples.Add(Bone);
            for(int J=I%9;J<Rig.Surface.Vertices.Num();J+=9)
            {
                const auto V=NightLift::Skin(Rig,Bone,J);
                Top=FMath::Max(Top,V.Z);
                if(Rig.IsHuman() && Rig.Surface.Vertices[J].Vital>127 && V.Z>Seat+5. && FMath::Abs(V.Y)<58.)
                {
                    // Measure the whole moving silhouette. A large head,
                    // helmet or ponytail may sweep well behind both pins.
                    const double Tail=FMath::Max(LeftPin.X,RightPin.X)-V.X;
                    PackReach=FMath::Clamp(Tail+10.,PackReach,83.);
                }
                if(Rig.IsRay() && V.Z>Seat+2. && FMath::Abs(V.Y)<56.)
                {
                    // Conservative centreline clearance from the top of
                    // the fastener upwards, including the fork's aft rake.
                    for(auto& Choice:Choices)for(int K=0;K<2;++K)
                    {
                        const FVector D=V-Choice.Points[K];
                        if(D.Z<4.7 || D.Z>95.)continue;
                        const double Offset=D.Z/57.;
                        const double Radius=FMath::Square(D.X+8.*Offset)+FMath::Square(D.Y+(K?-1.:1.)*Offset);
                        if(Radius<FMath::Square(Choice.Clearance))Choice.Clearance=FMath::Sqrt(Radius);
                    }
                }
                if(Rig.IsRay() && FMath::Abs(V.Y)>.135*Rig.Dimensions.Y)
                    Tip=FMath::Max(Tip,V.Z-Seat);
            }
        }
    }
    if(!Posts.IsEmpty() && !Samples.IsEmpty())
    {
        // The elbows can roll behind the shoulders as the legs come down.
        // Include a short live approach, across different phases of flight.
        for(int Run=0;Run<5;++Run)
        {
            FNightAnimator Flight;
            Flight.Reset(Rig);
            FNightFrame Frame;
            FNightDrive D;
            D.Gun=INDEX_NONE;
            D.Gliding=true;
            D.Airborne=true;
            D.Velocity=FVector3f(351.f,Run?270.f:-260.f,-418.f);
            for(int Step=31+Run*14;Step>=0;--Step)
            {
                const float Rate=Run==2?24.f:30.f;
                if(Run>=3)D.Velocity=FVector3f(-515.f*sin(.113f*Step)*cos(.151f*Step),
                        (Run==3?-514.f:514.f)*cos(.099f*Step),-425.f);
                D.FloorDistance=Step*(Run==2?10.f:13.f);
                Flight.Evaluate(Rig,D,1.f/Rate,Frame);
                if(Step>6 || Step%2)continue;
                auto& Pose=Samples.AddDefaulted_GetRef();
                Pose.SetNum(Rig.Rest.Num());
                for(int J=0;J<Rig.Rest.Num();++J)
                {
                    const int P=Rig.Parents[J];
                    const FTransform Local(FQuat(Frame.Rotations[J]),FVector(P<0?Frame.Root:Rig.Rest[J]-Rig.Rest[P]));
                    Pose[J]=P<0?Local:Local*Pose[P];
                }
            }
        }
        // Evaluate only as far as the first unsafe posture. Move that
        // posture to the start so neighbouring options fail quickly too.
        int Prev=INDEX_NONE,Good=-1;
        for(const auto& Post:Posts)
        {
            int N=0;
            for(const auto& Pose:Samples)
            {
                if(N!=Prev)Back.Update(Rig.Surface,Pose);
                Prev=N;
                bool Unsafe=false;
                for(int K=0;K<2 && !Unsafe;++K)
                {
                    const int Pin=Post.Indices[K];
                    const FVector A=NightLift::Skin(Rig,Pose,Pin);
                    const FVector Axis=Rig.IsHound()?FVector(-4.+Post.Rake,K?6.:-6.,17.):
                        NightLift::PackAxis(Rig,Pin,K?1.:-1.,Post.Rake,PackReach);
                    const FVector D=Axis.GetSafeNormal();
                    FVector X,Y;
                    D.FindBestAxisVectors(X,Y);
                    for(int W=-1;W<10;++W)
                    {
                        const double Angle=W*PI/5.;
                        const FVector Offset=W<0?FVector::ZeroVector:(cos(Angle)*X+sin(Angle)*Y)*3.2;
                        FNightContact Edge;
                        Edge.Distance=Axis.Size()-5.25;
                        if(Back.Cast(Rig.Surface,Rig.Rest,A+5.25*D+Offset,D,Edge))
                        {
                            Unsafe=true;
                            break;
                        }
                    }
                }
                if(Unsafe)break;
                ++N;
            }
            if(N>Good)
            {
                Good=N;
                PackRake=Post.Rake;
                Mount[0]=Post.Indices[0];
                Mount[1]=Post.Indices[1];
            }
            if(N==Samples.Num())break;
            if(N>0)
            {
                Samples.Swap(0,N);
                Prev=0; // Back still references the same heap buffer.
            }
        }
    }
    if(Choices.Num())
    {
        double Score=-DBL_MAX;
        for(const auto& Choice:Choices)
        {
            const double Value=FMath::Min(5.,Choice.Clearance)-Choice.Travel;
            if(Value<=Score)continue;
            Score=Value;
            Mount[0]=Choice.Mounts[0];
            Mount[1]=Choice.Mounts[1];
        }
    }
    // Follow the highest outboard point measured relative to the
    // sockets. A cupped wing needs more vertical rope before the lines
    // fork outwards than a flat fin of the same span.
    const double Short=FMath::Clamp(.19*Rig.Dimensions.Y,33.,59.);
    ForkHeight=FMath::Clamp(.83*Tip+10.,Short,Short*1.72);
    const double Reserve=Rig.IsRay()?.52*(ForkHeight-Short):0.;
    Height=FMath::Clamp(Top+Rig.FlightRoom()+63.+Reserve,211.,347.);
    Width=FMath::Clamp(.92+.00066*Rig.Dimensions.Y,.95,1.16);
}

FVector FNightWing::End(int Side,int Span) const
{
    return Wing.TransformPosition(NightLift::Panel(Span==0?.25:Span==1?.625:.875,
                                                  Span==0?.92:Span==1?.63:.27,Side?1.:-1.));
}

FNightWing FNightRiser::Fly(const FNightRig& Rig,TConstArrayView<FTransform> Pose,double Time,
                          FVector Air,double Fold) const
{
    FNightWing Out;
    const double Bank=FMath::Clamp(Air.Y/520.,-1.,1.);
    const double Pitch=FMath::Clamp(Air.X/520.,-1.,1.);
    const double Sway=sin(2.5*Time)+.44*sin(5.*Time+.6);
    const double Lift=FMath::SmoothStep(.0,1.,Fold);
    const double A=1.-Lift;
    const double Shrink=FMath::Max(.002,A*A*(3.-2.*A));
    for(int K=0;K<2;K++)
    {
        const double Side=K?1.:-1.;
        Out.Anchor[K]=NightLift::Skin(Rig,Pose,Mount[K]);
        FVector Lead;
        // Keep the lines close to the spine through the first part of a
        // wing stroke. Splay them above the feather tips, where the
        // moving wings no longer sweep through the outermost cable.
        if(Rig.IsRay())Lead=FVector(-8,1.*Side,ForkHeight);
        else if(Rig.IsHound() || Rig.IsCrawler())Lead=FVector(-4.+PackRake,6*Side,17);
        else if(Rig.IsSerpent())Lead=FVector(-23,10*Side,14);
        // A shoulder-carried chute has to clear raised forearms and
        // the back of the head even at full bank.
        else if(Rig.IsHuman())Lead=NightLift::PackAxis(Rig,Mount[K],Side,PackRake,PackReach);
        else if(Rig.IsOctopus())Lead=FVector(-24,7*Side,9);
        else Lead=FVector(-18,9*Side,15);
        Out.Bridle[K]=Out.Anchor[K]+Lead;
    }
    const FVector Mid=(Out.Anchor[0]+Out.Anchor[1])*.5;
    FVector Hub(FMath::Clamp(.55*Mid.X,-25.,38.)-5*Pitch,.46*Mid.Y-8*Bank+Sway,
                Height+2.*sin(Time*2.5)+Lift*94.);
    Hub.X-=PackReach-32.;
    const FRotator Rotation(-5.*Pitch+1.23*Sway-Lift*26.,.72*Sway,8.*Bank-1.18*Sway);
    Out.Wing=FTransform(Rotation,Hub,FVector(Shrink,Shrink*Width,Shrink));
    if(Lift>0)
    {
        // Release the pins first. Lines reel in a little faster than the
        // wing folds so that they never trail through the landing pose.
        for(int K=0;K<2;++K)
        {
            FVector Guide=Out.End(K,1);
            Out.Anchor[K]=FMath::Lerp(Out.Anchor[K],Guide,Lift*.998);
            Out.Bridle[K]=FMath::Lerp(Out.Bridle[K],Guide,Lift*.998);
        }
    }
    return Out;
}

namespace NightLift
{
    // Which way the upper face points at a place on the wing. This is worked out from the
    // slopes of Panel, so a change to either needs one to the other. The exception is the
    // billow between two seams. Four cells are too few for light to follow that, so the slope
    // that it adds at mid chord is handed in.
    static V Sheen(double U,double T,double S,double Billow)
    {
        const double Chord=135.-85.*U-32.*U*U;
        const double Sweep=T*(85.+64.*U)-156.*1.88*pow(U,.88);
        const double Arch=PI*cos(PI*T)*(17.+4.*FMath::Square(sin(8.*PI*U)))-5.;
        const double Fall=Billow*sin(PI*T)-86.*U-14.4*PI*sin(PI*U*2.);
        return V(207.*Arch,-S*(Chord*Fall+Sweep*Arch),207.*Chord).GetSafeNormal();
    }

    // The strap and fitting rings turn with the rider, but their local angles
    // never change. Sample them once, using the same angles as the canopy.
    template<int Sides>
    struct FRing
    {
        FVector2D Points[Sides];
        FRing()
        {
            for(int K=0;K<Sides;++K)
            {
                const double A=2*PI*K/Sides;
                Points[K]=FVector2D(cos(A),sin(A));
            }
        }
    };

    // A cord along any line of points, round and unbroken from end to end. Its first corner
    // points along Rise, or upwards without one. An end that something else covers is left
    // open. Shut has a bit for the first end and one for the last. 2*Sides triangles for every
    // length, and Sides for an end that is shut.
    static void Piping(FReefMesh& M,TConstArrayView<V> Line,double R,FPaint Paint,int Sides,int Shut,
                       TConstArrayView<V> Rise={})
    {
        const int First=M.P.Num(),Last=Line.Num()-1;
        static const FRing<6> Strap;
        for(int J=0;J<=Last;++J)
        {
            const V Way=((Line[J]-Line[FMath::Max(J-1,0)]).GetSafeNormal()+
                         (Line[FMath::Min(J+1,Last)]-Line[J]).GetSafeNormal()).GetSafeNormal();
            const V Up=Rise.IsEmpty()?V::UpVector:Rise[J];
            const V Top=(Up-Way*(Up|Way)).GetSafeNormal(),Side=Way^Top;
            for(int K=0;K<Sides;++K)
            {
                const double A=2*PI*K/Sides;
                const FVector2D Pair=Sides==6?Strap.Points[K]:FVector2D(cos(A),sin(A));
                const V Out=Top*Pair.X+Side*Pair.Y;
                M.Vertex(Line[J]+Out*R,Out,Paint);
                if(!J)continue;
                const int Low=First+(J-1)*Sides,Next=(K+1)%Sides;
                M.Tri(Low+K,Low+Sides+Next,Low+Next);
                M.Tri(Low+K,Low+Sides+K,Low+Sides+Next);
            }
        }
        for(int End:{0,1})
        {
            if(!((Shut>>End)&1))continue;
            const V Away=(End?Line[Last]-Line[Last-1]:Line[0]-Line[1]).GetSafeNormal();
            const int Rim=First+End*Last*Sides,Hub=M.P.Num();
            M.Vertex(Line[End*Last]+Away*(.5*R),Away,Paint);
            for(int K=0;K<Sides;++K)
            {
                const int Next=(K+1)%Sides;
                M.Tri(Hub,Rim+(End?Next:K),Rim+(End?K:Next));
            }
        }
    }

    // The lower half of a ball whose upper half would be inside another. 3*Sides triangles.
    static void Stud(FReefMesh& M,V At,double R,FPaint Paint,int Sides)
    {
        const int Pole=M.P.Num();
        M.Vertex(At-V(0,0,R),-V::UpVector,Paint);
        for(int Row=0;Row<2;++Row)for(int K=0;K<Sides;++K)
        {
            const double A=2*PI*K/Sides,B=.25*PI*(Row-1);
            const V Out(cos(A)*cos(B),sin(A)*cos(B),sin(B));
            const int Here=M.P.Num(),Next=Pole+1+Row*Sides+(K+1)%Sides;
            M.Vertex(At+Out*R,Out,Paint);
            if(!Row)
            {
                M.Tri(Pole,Here,Next);
                continue;
            }
            M.Tri(Here-Sides,Next,Next-Sides);
            M.Tri(Here-Sides,Here,Next);
        }
    }

    // One canopy for every performer, 7326 triangles.
    static void Fabric(FReefMesh& M,uint8 Grade)
    {
        const FPaint Ink(0x192549,.54,.18),Gold(0xffda76,.27,.47,.38),Scarlet(0xfa4b35,.39,.06,.22),
            Silk(0xffe4aa,.61,.02,.23),Tangerine(0xffa11b,.49,.03,.24),Water(0x27d5d8,.41,.1,.45),
            Tide(0x087ba1,.39,.08,.27),Star(0xeaff91,.24,.08,2.05);
        // Cells along the span and the chord. There is a seam at every fourth.
        constexpr int N=32,D=12,Gore=4,Gores=N/Gore;
        FPaint Dyes[]={Ink,Gold,Water,Tide,Tangerine,Silk,Scarlet};
        // Existing sail, same rig and geometry. Enamel piping and panels
        // carry the crest earned with this skin on each new drop.
        if(Grade==1)
        {
            Dyes[4]=FPaint(0x50def4,.32,.16,.31);
            Dyes[6]=FPaint(0x2678c7,.43,.07,.23);
        }
        else if(Grade==2)
        {
            Dyes[2]=FPaint(0xf7b5ff,.31,.25,.55);
            Dyes[3]=FPaint(0x713de2,.36,.17,.23);
            Dyes[4]=FPaint(0x9965f9,.31,.22,.41);
            Dyes[6]=FPaint(0x472084,.35,.18,.22);
        }
        else if(Grade==3)
        {
            Dyes[1]=FPaint(0xffec92,.20,.54,1.13);
            Dyes[2]=FPaint(0xffffbc,.30,.46,.81);
            Dyes[3]=FPaint(0xb85b12,.31,.31,.19);
            Dyes[4]=FPaint(0xffc53a,.23,.49,.53);
            Dyes[6]=FPaint(0xef7713,.37,.33,.31);
        }
        constexpr int Vats=UE_ARRAY_COUNT(Dyes);
        // A dark border and a stepped sunburst.
        auto Pattern=[](int U,int J)
        {
            return J==0 || J==D-1 || U<2 || U>=31?0:
                J==1 || U==2 || U==28?1:U>28 || J==D-2?2:
                U>=24?3:J+4>U*.53?J+2>U*.51?4:5:6;
        };
        // Curved swept cells, with a face of their own above and below. Neighbours of one dye
        // share their corners. Where the dye changes a corner is laid twice, but in the same
        // light, so a highlight runs on across it. It only breaks at a seam, below the cord.
        for(double S:{-1.,1.})for(double Face:{1.,-1.})
        {
            TArray<int> Known;
            Known.Init(INDEX_NONE,Gores*(Gore+1)*(D+1)*Vats);
            for(int U=0;U<N;++U)
            for(int J=0;J<D;++J)
            {
                const int Vat=Pattern(U,J);
                auto Corner=[&](int Out,int Aft)
                {
                    const int Column=U%Gore+Out,Row=J+Aft;
                    int& Id=Known[((U/Gore*(Gore+1)+Column)*(D+1)+Row)*Vats+Vat];
                    if(Id==INDEX_NONE)
                    {
                        const double A=(U+Out)/double(N),L=Row/double(D);
                        Id=M.P.Num();
                        // Up out of one seam, level on the crown and down into the next.
                        M.Vertex(Panel(A,L,S),Sheen(A,L,S,80.-40.*Column)*Face,Dyes[Vat]);
                    }
                    return Id;
                };
                const int P=Corner(0,0),Q=Corner(1,0),R=Corner(1,1),T=Corner(0,1);
                auto Sew=[&](int A,int B,int E)
                {
                    if(S*Face>0.)M.Tri(A,B,E);
                    else M.Tri(A,E,B);
                };
                // Outboard the cells are swept a long way back. Cut across the short way, none
                // of them turns into a sliver, and both wings are the same.
                if(V::DistSquared(M.P[P],M.P[R])<V::DistSquared(M.P[Q],M.P[T]))
                {
                    Sew(P,R,Q);
                    Sew(P,T,R);
                }
                else
                {
                    Sew(P,T,Q);
                    Sew(Q,T,R);
                }
            }
        }
        // A cord in every seam. Its ends lie in the hems, and those of the stout one down the
        // middle in the nose and the tail. The bare ends of the wing are bound as well.
        for(int K=-Gores;K<=Gores;++K)
        {
            const double A=FMath::Abs(K)/double(Gores),S=K<0?-1.:1.;
            V Line[D+1],Rise[D+1];
            for(int J=0;J<=D;++J)
            {
                Line[J]=Panel(A,J/double(D),S);
                Rise[J]=K?Sheen(A,J/double(D),S,0.):V::UpVector;
            }
            if(FMath::Abs(K)<Gores)
            {
                Piping(M,Line,K?.62:1.7,Ink,K?4:6,0,Rise);
                continue;
            }
            // The lantern hides the cells in between. The hem behind is too thin to cover the
            // last end, so that one is shut.
            Piping(M,MakeArrayView(Line,4),.62,Ink,4,0,MakeArrayView(Rise,4));
            Piping(M,MakeArrayView(Line+8,5),.62,Ink,4,2,MakeArrayView(Rise+8,5));
        }
        // Both hems go from tip to tip in one piece. Nothing covers their ends.
        V Lead[2*N+1],Trail[2*N+1];
        for(int U=-N;U<=N;++U)
        {
            const double A=FMath::Abs(U)/double(N),S=U<0?-1.:1.;
            Lead[U+N]=Panel(A,0.,S);
            Trail[U+N]=Panel(A,1.,S);
        }
        Piping(M,Lead,1.76,Gold,6,3);
        Piping(M,Trail,.91,Star,5,3);
        for(double S:{-1.,1.})
        {
            // Navigation lanterns, kicked-up tips and the load spreader.
            const V Tip=Panel(.995,.5,S);
            M.Globe(Tip,V(19.,4.2,5.4),Ink,10);
            M.Globe(Tip+V(-13,0.,.3),V(6.,4.4,4.8),Star,10);
            const V Crest=Tip+V(-24.,0.,16.);
            M.Quad(Tip+V(12,0,0),Crest,Tip+V(-23.,0.,2.),Tip,Scarlet);
            M.Quad(Tip,Tip+V(-23.,0.,2.),Crest,Tip+V(12,0,0),Scarlet);
            const V Fin[]={Tip+V(12,0,0),Crest};
            Piping(M,Fin,.95,Gold,6,2);
            // The thin half of the spreader starts a little way inside the stout one, so that
            // its open end does not show where they bend.
            const V Bend=Panel(.5,.61,S),Reach=Panel(.88,.48,S);
            const V Inner[]={Panel(.035,.64,S),Bend},Outer[]={Bend-(Reach-Bend).GetSafeNormal(),Reach};
            Piping(M,Inner,2.2,Ink,6,3);
            Piping(M,Outer,1.5,Ink,6,2);
            for(int Span=0;Span<3;++Span)
            {
                const V At=FNightWing{FTransform::Identity,{},{}}.End(S>0,Span);
                M.Globe(At,V(5.,4.1,4.3),Ink,8);
                Stud(M,At-V(0,0,2.),3.,Gold,8);
            }
        }
        M.Globe(V(77,0,7),V(14,14,9),Gold,12);
        M.Globe(V(-52,0,0),V(10,15,10),Ink,12);
        M.Globe(V(-59,0,1),V(4.5,9.5,6.),Star,10);
        const V Keel[]={V(-52,0,-1),V(75,0,6)};
        Piping(M,Keel,2.,Gold,8,0);
    }

    // What follows is laid again on every frame, but the mesh only takes its triangles from the
    // first one. So their number and their order must never depend on the pose.

    // A round fitting on a post. It is as square as a drum, but one skin with its light rolled
    // over both edges. X and Y lie across the post. 4*Sides triangles.
    static void Puck(FReefMesh& M,V At,V X,V Y,double R,double Half,FPaint Paint)
    {
        constexpr int Sides=10;
        const V Way=X^Y;
        const int Low=M.P.Num(),High=Low+Sides,Hub=High+Sides;
        static const FRing<Sides> Circle;
        for(int End:{-1,1})for(int K=0;K<Sides;++K)
        {
            const V Out=X*Circle.Points[K].X+Y*Circle.Points[K].Y;
            M.Vertex(At+Out*R+Way*(End*Half),(Out+Way*(End*.8)).GetSafeNormal(),Paint);
        }
        M.Vertex(At-Way*Half,-Way,Paint);
        M.Vertex(At+Way*Half,Way,Paint);
        for(int K=0;K<Sides;++K)
        {
            const int Next=(K+1)%Sides;
            M.Tri(Low+K,High+Next,Low+Next);
            M.Tri(Low+K,High+K,High+Next);
            M.Tri(Hub,Low+K,Low+Next);
            M.Tri(Hub+1,High+Next,High+K);
        }
    }

    // A signal streamer. Every row takes its light from the way the strip really turns there,
    // so a highlight runs on round the bends. It leans out over both edges, on either side of
    // the cloth alike. 64 triangles.
    static void Ribbon(FReefMesh& M,const FNightWing& P,double T,int K,FVector Air)
    {
        const double S=K?1.:-1.;
        const V At=Panel(.982,.81,S);
        const V Pull=V(-64.,S*9.,-16.)-V(Air.X*.059,Air.Y*.057,Air.Z*.038);
        // The last third swings most, and there the rows lie twice as close.
        constexpr int Rows=16;
        V Rim[Rows+1][2],Face[Rows+1],Over[Rows+1];
        for(int J=0;J<=Rows;++J)
        {
            // Signal streamers follow the slipstream. The bend travels
            // down each strip with a small delay at the tip.
            const double U=(J<8?2*J:J+8)/24.,Q=T*8.75-U*8.7+1.1*S;
            const V Curve=At+Pull*U+V(0,S*sin(Q*4./7.)*7.,sin(Q)*7.+4*sin(Q*4./7.))*U;
            const V Wing(0,cos(Q*3./7.),.65+sin(Q*3./7.));
            // The end on the wing is gathered in, so it stays put while the strip turns.
            const double Half=(4.-1.3*U)*(J?1.:.2);
            for(int Side:{0,1})Rim[J][Side]=P.Wing.TransformPosition(Curve+Wing*(Side?Half:-Half));
        }
        for(int J=0;J<=Rows;++J)
        {
            // Both directions are brought to length first. A folding wing shrinks to nothing.
            const V *Fore=Rim[FMath::Max(J-1,0)],*Aft=Rim[FMath::Min(J+1,Rows)];
            const V Along=(Aft[0]+Aft[1]-Fore[0]-Fore[1]).GetSafeNormal();
            Face[J]=((Rim[J][1]-Rim[J][0]).GetSafeNormal()^Along).GetSafeNormal();
            Over[J]=Along^Face[J];
        }
        const FPaint Dyes[]={FPaint(0xffd55e,.41,.07,.64),FPaint(0x2ff7e4,.41,.07,.64),FPaint(0xff6e38,.41,.07,.64)};
        auto Band=[](int J){return J<1?0:J<12?1:J<14?0:2;};
        for(double Front:{1.,-1.})for(int J=0,Low=0;J<Rows;++J)
        {
            auto Lay=[&](int Row)
            {
                // Most of what shows at night is the glow. It dims a little where the strip
                // stands on edge, or the folds would be lost in it.
                FPaint Dye=Dyes[Band(J)];
                const float Glow=Dye.Color.A;
                Dye.Color*=float(.84+.28*FMath::Abs(Face[Row].Z));
                Dye.Color.A=Glow;
                for(int Side:{0,1})
                    M.Vertex(Rim[Row][Side],(Face[Row]*Front+Over[Row]*(Side?.6:-.6)).GetSafeNormal(),Dye);
                return M.P.Num()-2;
            };
            // Where the dye changes a row is laid twice, in the same light.
            if(!J || Band(J)!=Band(J-1))Low=Lay(J);
            const int High=Lay(J+1);
            if(Front>0.)
            {
                M.Tri(Low,High+1,Low+1);
                M.Tri(Low,High,High+1);
            }
            else
            {
                M.Tri(Low,Low+1,High+1);
                M.Tri(Low,High+1,High);
            }
            Low=High;
        }
    }

    // The two ball fittings only translate until the wing folds.
    static void Ball(FReefMesh& M,V At,double Scale,FPaint Paint)
    {
        if(Scale!=1.)
        {
            M.Globe(At,V(3.7*Scale),Paint,8);
            return;
        }
        static const auto Shape=[]()
        {
            FReefMesh Mesh;
            Mesh.Globe(V::ZeroVector,V(3.7),FPaint(0u),8);
            return Mesh;
        }();
        const int First=M.P.Num();
        for(int J=0;J<Shape.P.Num();++J)
            M.Vertex(At+Shape.P[J],Shape.N[J],Paint);
        for(int Index:Shape.I)M.I.Add(First+Index);
    }

    // Risers, lines and streamers, 516 triangles on 472 corners.
    static void Lines(FReefMesh& M,const FNightWing& P,double T,double Fold,FVector Air)
    {
        const FPaint Ink(0x1e2c4f,.39,.27),Trim(0xfdd26c,.26,.52,.52),Lug(0x34e4d1,.23,.16,.92);
        double Scale=FMath::Max(.01,1.-FMath::SmoothStep(.04,1.,Fold));
        for(int K=0;K<2;++K)
        {
            const V A=P.Anchor[K],B=P.Bridle[K],Run=B-A;
            // Everything on a riser shares one frame, so corners and highlights line up.
            const FQuat Axis=FQuat::FindBetweenNormals(V::UpVector,Run.GetSafeNormal());
            const V X=Axis.GetAxisX(),Y=Axis.GetAxisY(),Rise[]={X,X};
            Puck(M,A,X,Y,6.4*Scale,3.85*Scale,Ink);
            Puck(M,A+Run*.18,X,Y,4.9*Scale,1.15*Scale,Trim);
            // The bright sleeve is a length of the strap itself. A second tube over the first
            // would let its corners through.
            const V Strap[]={A,A+Run*.47,A+Run*.76,B};
            for(int J=0;J<3;++J)Piping(M,MakeArrayView(Strap+J,2),2.6*Scale,J==1?Lug:Ink,6,0,Rise);
            Ball(M,B,Scale,Trim);
            for(int J=0;J<3;++J)
            {
                const V D=P.End(K,J)-B;
                M.Lathe(B,0,D.Size(),1.01*Scale,.77*Scale,J==1?Trim:Ink,5,0,2*PI,
                        FQuat::FindBetweenNormals(V::UpVector,D.GetSafeNormal()));
            }
            Ribbon(M,P,T,K,Air);
        }
    }
}

bool UPerformer::GliderVisible() const
{
    return (Canopy && Canopy->IsVisible()) || (Rigging && Rigging->IsVisible());
}

void UPerformer::ShowGlider(bool Active,double Time,FVector Air,double Fold)
{
    if(!Active || !Rig || Rig->Riser.Mount[0]<0 || Fold>.965)
    {
        if(Canopy && Canopy->IsVisible())Canopy->SetVisibility(false);
        if(Rigging && Rigging->IsVisible())Rigging->SetVisibility(false);
        return;
    }
    const auto P=Rig->Riser.Fly(*Rig,Skeleton(),Time,Air,Fold);
    // Room for all of it at once. Not one of these lists has to grow while it is filled.
    Reef::FReefMesh Cords;
    Cords.P.Reserve(472);
    Cords.N.Reserve(472);
    Cords.Colors.Reserve(472);
    Cords.UV.Reserve(472);
    Cords.I.Reserve(3*516);
    NightLift::Lines(Cords,P,Time,Fold,Air);
    if(!Canopy)
    {
        Reef::FReefMesh Cloth;
        const auto* Owner=Cast<ANightFighter>(GetOwner());
        NightLift::Fabric(Cloth,Owner?Owner->CrownRank:0);
        Canopy=Cloth.Render(this);
        Rigging=Cords.Render(this);
    }
    else
    {
        Rigging->UpdateMeshSection_LinearColor(0,Cords.P,Cords.N,Cords.UV,Cords.Colors,{},false);
    }
    Canopy->SetRelativeTransform(P.Wing);
    if(!Canopy->IsVisible())
    {
        Canopy->SetVisibility(true);
        Rigging->SetVisibility(true);
    }
}

// The rider keeps the normal air pose. Clip the climbing slings to the
// same two *moving surface points* the wardrobe fitted for the glider.
// Short, flying and many-legged characters therefore need no new clip.
void UPerformer::ShowTrolley(const ANightEvent* Line)
{
    using namespace Reef;
    if(!IsValid(Line) || !Rig || Rig->Riser.Mount[0]<0 || Rig->Riser.Mount[1]<0 ||
       Skeleton().Num()!=Rig->Rest.Num())
    {
        if(Trolley)Trolley->SetVisibility(false);
        if(Slings)Slings->SetVisibility(false);
        return;
    }
    // Follow the wire rather than the capsule pitch. Slide the hanger a
    // little uphill so the wheel stays above the head as the rider turns.
    const V Axis=Line->End-Line->Origin;
    const double Span=FMath::Max(1.,Axis.Size2D());
    const double Along=V::DotProduct(GetComponentLocation()-Line->Origin,Axis.GetSafeNormal2D());
    const double Offset=FMath::Clamp(26.+(Rig->Dimensions.Z-148.)*.53,20.,70.);
    const double T=FMath::Clamp((Along+Offset)/Span,.004,.996);
    const FTransform World=GetComponentTransform();
    const V Hub=World.InverseTransformPosition(Line->CablePoint(T)+V(0,0,184));
    const V Tangent=Line->CablePoint(T+.002)-Line->CablePoint(T-.002);
    const V Forward=(Tangent|World.GetUnitAxis(EAxis::X))<0.?-Tangent:Tangent;
    const FQuat Tilt=World.InverseTransformRotation(Forward.Rotation().Quaternion());
    const FPaint Iron(0x142639,.42,.42),Trim(0xadbcc5,.3,.6),Honey(0xfeae27,.36,.21),
        Web(0xfd7522,.7),Signal(0x56f3ff,.25,.17,2.4);
    if(!Trolley)
    {
        FReefMesh Truck;
        const FQuat Axle(V::ForwardVector,PI*.5);
        // Two rolling sheaves and their brass side plates. Coordinates in
        // the frame following the local tangent, X pointing up the cable.
        for(int S:{-1,1})
        {
            const V Wheel(S*12,0,16);
            Truck.Drum(Wheel,10,18,Iron,14,Axle);
            for(int F:{-1,1})
            {
                Truck.Drum(Wheel+V(0,F*9,0),12,2,Trim,14,Axle);
                Truck.Drum(Wheel+V(0,F*13,0),8,5,Honey,12,Axle);
                Truck.Drum(Wheel+V(0,F*16,0),4,3,Iron,10,Axle);
                Truck.Drum(Wheel+V(0,F*18,0),2,2,Signal,8,Axle);
            }
            const V Pin(0,S*13,0);
            Truck.Box(Pin+V(0,0,12),V(15,2,7),Honey);
            Truck.Rod(Pin+V(-14,0,13),Pin,3.7,Iron,6);
            Truck.Rod(Pin+V(14,0,13),Pin,3.7,Iron,6);
            Truck.Drum(Pin,6,8,Trim,12,Axle);
            Truck.Drum(Pin+V(0,S*5,0),3,4,Iron,8,Axle);
        }
        Trolley=Truck.Render(this);
    }
    Trolley->SetRelativeLocationAndRotation(Hub,Tilt);
    FReefMesh Lines;
    Lines.P.Reserve(600);Lines.N.Reserve(600);Lines.UV.Reserve(600);
    Lines.I.Reserve(1200);Lines.Colors.Reserve(600);
    for(int K=0;K<2;++K)
    {
        const double Side=K?1.:-1.;
        const V Anchor=NightLift::Skin(*Rig,Skeleton(),Rig->Riser.Mount[K]);
        const V Guide=Anchor+V(-7,Side*5.,4.);
        const V Pin=Hub+Tilt.RotateVector(V(0,Side*17.,0));
        const V Fork=Pin+V(-4,Side*8.,-10.);
        const V SpanVector=Fork-Guide;
        // Keep identical topology for the update, including a very tall skin
        // whose shoulder happens to pass right through the spreader.
        const V Cord=SpanVector.SizeSquared()<.01?V(0,0,.1):SpanVector;
        Lines.Rod(Anchor,Guide,3.7,Iron,6);
        Lines.Rod(Pin,Fork,2.9,Trim,6);
        Lines.Rod(Guide,Guide+Cord,1.85,Web,6);
        Lines.Rod(Guide+Cord*.12,Guide+Cord*.26,2.65,Iron,6);
        Lines.Rod(Guide+Cord*.18,Guide+Cord*.21,2.8,Honey,6);
        Lines.Rod(Guide+Cord*.88,Guide+Cord,2.25,Iron,6);
    }
    if(!Slings)Slings=Lines.Render(this);
    else Slings->UpdateMeshSection_LinearColor(0,Lines.P,Lines.N,Lines.UV,Lines.Colors,{},false);
    if(!Trolley->IsVisible())Trolley->SetVisibility(true);
    if(!Slings->IsVisible())Slings->SetVisibility(true);
}

void FNightWingRest::Bind(const FNightRig& Rig)
{
    *this=FNightWingRest();
    if(!Rig.IsRay() || Rig.Surface.Vertices.IsEmpty())return;
    const auto* Fall=Rig.Find("down");
    if(!Fall || Fall->Frames.IsEmpty())return;
    Shoulder[0]=Rig.Bone("finR0");
    Shoulder[1]=Rig.Bone("finL0");
    for(int J:Shoulder)if(J<=0 || Rig.Parents[J]!=0)return;
    const FNightFrame& End=Fall->Frames.Last();
    TArray<FTransform> Pose;
    TArray<int8,TInlineAllocator<48>> Branch;
    for(int J=0;J<Rig.Rest.Num();++J)
    {
        const int Parent=Rig.Parents[J];
        const FTransform Bone(FQuat(End.Rotations[J]),FVector(Parent<0?End.Root:Rig.Rest[J]-Rig.Rest[Parent]));
        Pose.Add(Parent<0?Bone:Bone*Pose[Parent]);
        Branch.Add(J==Shoulder[0]?0:J==Shoulder[1]?1:Parent<0?-1:Branch[Parent]);
    }

    // A low stroke can carry the whole bird on one wingtip. Measure
    // the keel and both wing envelopes once per rig, using its actual
    // skinned vertices. Rays resting on their bellies need no correction.
    const auto& Points=Rig.Surface.Vertices;
    auto SideOf=[&](int I)
    {
        const auto& V=Points[I];
        int Strongest=0;
        for(int K=1;K<4;++K)if(V.Weight[K]>V.Weight[Strongest])Strongest=K;
        return int(Branch[V.Joint[Strongest]]);
    };
    double Floor=MAX_dbl;
    for(int I=0;I<Points.Num();++I)
        if(SideOf(I)<0)Floor=FMath::Min(Floor,NightLift::Skin(Rig,Pose,I).Z);
    if(Floor==MAX_dbl)return;
    const double MinArm=FMath::Max(2.,Rig.Dimensions.Y*.028);
    for(int I=0;I<Points.Num();++I)
    {
        const int Side=SideOf(I);
        if(Side<0)continue;
        const FVector Pivot=Pose[Shoulder[Side]].GetLocation();
        const FVector Arm=NightLift::Skin(Rig,Pose,I)-Pivot;
        const double Span=Side?-Arm.Y:Arm.Y;
        const double Rest=Floor-Pivot.Z-.4;
        if(Span<=MinArm || Arm.Z>=Rest)continue;
        // Sweep the vertex along its shoulder arc until it clears the
        // resting plane. Preserve the artist's bend through the whole fan.
        const double Radius=FMath::Sqrt(Span*Span+Arm.Z*Arm.Z);
        const double Delta=FMath::Asin(FMath::Clamp(Rest/Radius,-1.,1.))-FMath::Atan2(Arm.Z,Span);
        Raise[Side]=FMath::Max(Raise[Side],float(FMath::Min(.91,Delta)));
    }
}

void FNightWingRest::Apply(FNightFrame& Frame,float Contact) const
{
    if(Contact<=0.f)return;
    for(int I=0;I<2;++I)
    {
        if(Raise[I]<=0.f)continue;
        const FVector3f Along=Frame.Rotations[0].UnrotateVector(FVector3f::ForwardVector);
        auto& Joint=Frame.Rotations[Shoulder[I]];
        Joint=(FQuat4f(Along,Raise[I]*Contact*(I?-1.f:1.f))*Joint).GetNormalized();
    }
}
