#include "Performer.h"
#include "Wardrobe.h"
#include "ReefGeometry.h"
#include "NightProfiling.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"

void FNightHarness::FitSeat(const FNightRig& Rig)
{
    // Find an actual patch of hide, hull or shell, even on a lopsided skin.
    // Select once, then follow the same skinned vertex through every frame.
    const bool Up=Rig.IsCrawler();
    const FVector Normal=Up?FVector::UpVector:FVector::RightVector;
    const FVector Hint=Rig.IsHover()?FVector(0.,.14*Rig.Dimensions.Y,0.):
        Rig.IsSerpent()?FVector(0.,.083*Rig.Dimensions.Z,0.):
        Up?FVector(0.,0.,Rig.Dorsal):FVector(.025,.157,.081)*Rig.Dimensions.Z;
    const double Radius=FMath::Clamp(.089*Rig.Dimensions.Z,6.,16.);
    double Best=BIG_NUMBER;
    for(int I=0;I<Rig.Surface.Vertices.Num();++I)
    {
        const auto& V=Rig.Surface.Vertices[I];
        const FVector D=FVector(V.Bind-Rig.Rest[Base])-Hint;
        const double Distance=D|Normal;
        const double Offset=(D-Distance*Normal).SizeSquared();
        // Favor the outer skin nearest the original socket. Beyond half a
        // palm, horns, wings or a stray whisker shouldn't attract the bearing.
        const double Error=Offset-Radius*FMath::Min(Distance,Radius*.5)+
            .67*FMath::Square(FMath::Max(0.,Distance-Radius*.5));
        if(Error<Best){Best=Error;Pin[0]=I;}
    }
}

void FNightHarness::FitPins(const FNightRig& Rig)
{
    // A bird can curl its toes around a stirrup. On a wing without
    // feet the same search finds a pair of sockets beneath the keel.
    // Compare the underside in a broad footprint around each side.
    const double Width=FMath::Max(1.,double(Rig.Dimensions.Y));
    auto Vertex=[&](int I){return FVector(Rig.Surface.Vertices[I].Bind-Rig.Rest[Base]);};
    int Toes[2]={INDEX_NONE,INDEX_NONE};
    bool Tucked=true;
    for(int H=0;H<2;++H)
    {
        const double S=H?1.:-1.;
        double Best=DBL_MAX,Front=DBL_MAX;
        for(int I=0;I<Rig.Surface.Vertices.Num();++I)
        {
            const FVector D=Vertex(I);
            auto Cost=[&](double A,double B,double Scale,double Inset,double Bias)
            {
                const double X=D.X-A*Width,Y=S*D.Y-B*Width;
                return D.Z+(X*X+2.7*Y*Y)/(Scale*Width)+Bias*FMath::Max(0.,Inset*Width-S*D.Y);
            };
            const double Low=Cost(.035,.036,.054,.016,10.);
            const double Ahead=Cost(.084,.023,.04,.015,11.);
            if(Low<Best){Best=Low;Pin[H]=I;}
            if(Ahead<Front){Front=Ahead;Toes[H]=I;}
        }
        // Short toes folded under the chin can sit higher than the
        // wrist. Require a distinct pair of hooks with air behind them.
        if(Pin[H]<0 || Toes[H]<0)return;
        const FVector Tip=Vertex(Toes[H]),Wrist=Vertex(Pin[H]);
        if(Tip.X<Wrist.X+.03*Width || Tip.Z>Wrist.Z+.014*Width ||
           Tip.Z>-.057*Width || S*Tip.Y<.014*Width)Tucked=false;
        if(Tucked)
        {
            double Floor=DBL_MAX;
            int Count=0;
            for(int I=0;I<Rig.Surface.Vertices.Num();++I)
            {
                const FVector D=Vertex(I)-Tip;
                if(FMath::Abs(D.X+.026*Width)<.006*Width && FMath::Abs(D.Y)<.01*Width)
                {
                    Floor=FMath::Min(Floor,D.Z);
                    ++Count;
                }
            }
            Tucked=Count>=4 && Floor>.004*Width;
        }
    }
    if(Tucked && (Vertex(Toes[0])-Vertex(Toes[1])).GetAbs().Z<.017*Width)
        for(int H=0;H<2;++H)Pin[H]=Toes[H];
}

FVector FNightHarness::Contact(const FNightRig& Rig,TConstArrayView<FTransform> Pose,int Side) const
{
    if(Paired())return Pose[Jaw[Side].Bone].TransformPositionNoScale(FVector(Jaw[Side].Offset));
    if(Pin[Side]<0)return Pose[0].GetLocation();
    const auto& V=Rig.Surface.Vertices[Pin[Side]];
    FVector P(0.);
    for(int I=0;I<4;++I)if(V.Weight[I])
    {
        const int J=V.Joint[I];
        P+=Pose[J].TransformPositionNoScale(FVector(V.Bind-Rig.Rest[J]))*(V.Weight[I]/255.);
    }
    return P;
}

FNightHarness::FArm::FArm(int Gun,int Side,FVector PinInGear):Foot(PinInGear)
{
    // Receiver bearings sit clear of the travelling breech. The angle of
    // the upper rod follows the body, independent of the rifle's aim.
    const double S=Side?1.:-1.;
    const double Out=Gun==4?10.7:Gun?8.57:8.31;
    Stud=Gun?FVector(6.2,S*3.2,8.34):FVector(2.,S*1.84,5.1);
    if(Gun==FNightSwing::VisualId)Stud=FVector(0.,S*1.9,2.4);
    Pivot=FVector(Stud.X,S*Out,Stud.Z);
    Bend=FMath::Lerp(Pivot,Foot,.55);
    const double W=S*Bend.Y-Out;
    Bend.Y=S*(Out+.5*(W+FMath::Sqrt(W*W+1.)));
    // Reserve vertical travel only as the upper link approaches the
    // sight. In a straight flight the rods remain nearly collinear.
    const double Top=Gun==FNightSwing::VisualId?5.2:Gun==4?30.6:Gun?23.51:16.8;
    const double Clearance=Gun==4?8.15:6.65;
    const double Over=FMath::SmoothStep(0.,5.,Clearance+1.45-S*Foot.Y);
    const double Rise=Top-Bend.Z;
    Bend.Z+=.5*Over*(Rise+FMath::Sqrt(Rise*Rise+.36));
}

namespace
{
    // One ring of a turned part: its place on the axis, its radius, its coat.
    // On a rod the place is a share of the length, and Past goes on from there
    // in units of the radius. Collars are laid out by Past, so they keep their
    // shape while the rod between them stretches.
    struct FMountRing{double Along,Out;Reef::FPaint Coat;double Past=0.;};

    // Turns a list of rings about the Z axis of Lie. Normals are weighted by
    // area, so walls and faces stay true and the narrow shoulders between them
    // take the highlight. A ring of no radius is a tip. A ring given twice
    // changes the coat without breaking the curve. A ring that steps back opens
    // the next skin, hidden under the edge of the last. The list alone decides
    // the faces, so every tick can update the same section. A rod shorter than
    // Full girths squeezes its collars as well, and no ring overtakes the next.
    void SpinMount(Reef::FReefMesh& M,FVector Foot,const FQuat& Lie,double Length,double Girth,int Sides,
        std::initializer_list<FMountRing> Rings,double Full=0.)
    {
        constexpr int Most=16;
        check(Sides<=Most);
        const FVector Axis=Lie.GetAxisZ(),Across=Lie.GetAxisX(),Over=Lie.GetAxisY();
        FVector Spoke[Most];
        for(int J=0;J<Sides;++J)
        {
            const double Angle=J*UE_DOUBLE_TWO_PI/Sides;
            Spoke[J]=Across*cos(Angle)+Over*sin(Angle);
        }
        const FMountRing* Ring=Rings.begin();
        const int Count=int(Rings.size());
        const double Rim=Girth*(Full>0.?FMath::Min(1.,Length/(Full*Girth)):1.);
        const auto Place=[&](int K){return Ring[K].Along*Length+Ring[K].Past*Rim;};
        // Whether the ring after K steps back. This is read from the list, not
        // from the places, which move with the pose.
        const auto Back=[&](int K)
        {
            return Ring[K+1].Along<Ring[K].Along || (Ring[K+1].Along==Ring[K].Along && Ring[K+1].Past<Ring[K].Past);
        };
        const auto Twins=[&](int K)
        {
            return K>=0 && K+1<Count && Ring[K].Along==Ring[K+1].Along && Ring[K].Past==Ring[K+1].Past &&
                Ring[K].Out==Ring[K+1].Out;
        };
        // The way the strip above ring K faces, as long as its area. X points
        // away from the axis and Y along it.
        const auto Strip=[&](int K)
        {
            if(K<0 || K+1>=Count || Back(K))return FVector2D(0.,0.);
            const FMountRing& Low=Ring[K];
            const FMountRing& High=Ring[K+1];
            const double Area=Low.Out+High.Out;
            return FVector2D((Place(K+1)-Place(K))*Area,(Low.Out-High.Out)*Girth*Area);
        };
        for(int K=0;K<Count;++K)
        {
            const FMountRing& Here=Ring[K];
            const bool Tip=Here.Out<=0.;
            FVector2D Face=Strip(Twins(K-1)?K-2:K-1)+Strip(Twins(K)?K+1:K);
            if(Tip)Face.X=0.;
            Face=Face.GetSafeNormal();
            const int First=M.P.Num();
            const FVector Heart=Foot+Axis*Place(K);
            for(int J=0;J<(Tip?1:Sides);++J)
                M.Vertex(Heart+Spoke[J]*(Here.Out*Girth),Spoke[J]*Face.X+Axis*Face.Y,Here.Coat);
            if(K==0 || Twins(K-1) || Back(K-1))continue;
            const bool Shut=Ring[K-1].Out<=0.;
            const int Last=First-(Shut?1:Sides);
            for(int J=0;J<Sides;++J)
            {
                const int Next=(J+1)%Sides;
                if(!Shut)M.Tri(Last+J,Tip?First:First+Next,Last+Next);
                if(!Tip)M.Tri(Shut?Last:Last+J,First+J,First+Next);
            }
        }
    }

    // The exact size of a mount, so no list grows while the parts are turned.
    void ReserveMount(Reef::FReefMesh& M,int Points,int Faces)
    {
        M.P.Reserve(Points);M.N.Reserve(Points);M.UV.Reserve(Points);M.Colors.Reserve(Points);
        M.I.Reserve(3*Faces);
    }
    // Keep a constant index layout as a strut extends and retracts.
    // The sockets remain on the exact same vertices even when the
    // individual metal rings would project to a fraction of one pixel.
    void Strut(Reef::FReefMesh& M,FVector A,FVector B,double Radius,
               Reef::FPaint Sleeve,Reef::FPaint Tip)
    {
        const FVector D=B-A;
        SpinMount(M,A,FQuat::FindBetweenNormals(FVector::UpVector,D.GetSafeNormal(1.e-6,FVector::UpVector)),
            FMath::Max(.05,D.Size()),Radius,5,{{-.01,0,Sleeve},{0,1.,Sleeve},{.44,1.,Sleeve},
                {.51,.78,Tip},{1.,.78,Tip},{1.01,0,Tip}});
    }
    void Pivot(Reef::FReefMesh& M,FVector At,double Radius,Reef::FPaint Pin,Reef::FPaint Edge)
    {
        SpinMount(M,At,FQuat::Identity,Radius,Radius,5,{{-.96,0,Pin},{-.45,1.,Pin},{.45,1.,Edge},{.96,0,Edge}});
    }
    void ApplyMount(UProceduralMeshComponent* Part,const Reef::FReefMesh& M,bool NewLayout,const FTransform& Joint)
    {
#if !UE_BUILD_SHIPPING
        CSV_CUSTOM_STAT(PromptKnight,MountVerts,M.P.Num(),ECsvCustomStatOp::Accumulate);
        CSV_CUSTOM_STAT(PromptKnight,Mounts,1,ECsvCustomStatOp::Accumulate);
#endif
        if(NewLayout || !Part->GetNumSections())M.Section(Part,0,TEXT("Enamel"));
        else Part->UpdateMeshSection_LinearColor(0,M.P,M.N,M.UV,M.Colors,{},false);
        Part->SetRelativeTransform(Joint);
    }
}

bool UPerformer::DistantMount() const
{
#if !UE_BUILD_SHIPPING
    static const bool Full=FParse::Param(FCommandLine::Get(),TEXT("NightFineMounts"));
    if(Full)return false;
#endif
    // Scale with zoom, output resolution and actor scale. A normal-size
    // bracket still gets every rivet at 70 m in a 1920-wide, 90 degree
    // view, and for several hundred metres through a sniper's scope.
    // Two thresholds prevent section churn while standing at the seam.
    const APlayerController* Viewer=GetWorld()->GetFirstPlayerController();
    const auto* Lens=Viewer?Viewer->PlayerCameraManager.Get():nullptr;
    if(!Lens)return false;
    const double Distance2=FVector::DistSquared(Lens->GetCameraLocation(),GetComponentLocation());
    if(Distance2<4900.*4900.)return false;
    int32 Width=0,Height=0;
    Viewer->GetViewportSize(Width,Height);
    const double Angle=FMath::DegreesToRadians(FMath::Clamp(double(Lens->GetFOVAngle()),2.,130.)*.5);
    const double Focal=.5*(Width>0?Width:1920)/FMath::Tan(Angle);
    const double Detail=(SmallMount?7.3:8.)*Focal*GetComponentScale().GetAbsMax();
    return Distance2>Detail*Detail;
}

void UPerformer::Yoke(const FTransform& Held,bool Changed)
{
    using namespace Reef;
    const auto& Mount=Rig->Harness;
    const V Hands[2]={Mount.Contact(*Rig,Space,0),Mount.Contact(*Rig,Space,1)};
    const V Center=(Hands[0]+Hands[1])*.5;
    const V Trigger=Held.TransformPosition(V(-.68,0.,.2));
    const double Size=FMath::Clamp(Held.GetScale3D().X,.63,1.19);
    const FPaint Ink(0x172647,.47,.4),EnamelBlue(0x159b9c,.28,.55),Glow(0x6bfbe2,.26,.24,1.6);
    const FPaint Brass(0xfdb746,.29,.61),Steel(0xacc9df,.26,.57),Grip(0x31243c,.69,.21);
    // Rubbed edges, painted on rings the shape needs anyway.
    const FPaint Worn(0x2d4770,.42,.43),Gilt(0xffd68c,.27,.61);
    FReefMesh M;
    if(SmallMount)
    {
        ReserveMount(M,114,192);
        for(int K=0;K<2;++K)
        {
            Pivot(M,Hands[K],Mount.Jaw[K].Radius*1.17,Brass,EnamelBlue);
            Strut(M,Center,Hands[K],2.7*Size,EnamelBlue,Steel);
        }
        Strut(M,Center,Trigger,3.1*Size,EnamelBlue,Steel);
        Pivot(M,Center,4.57*Size,Brass,Gilt);
        Pivot(M,Trigger,4.1*Size,Ink,Brass);
        return ApplyMount(Connector,M,Changed,FTransform::Identity);
    }
    ReserveMount(M,1524,2012);
    // Each transverse grip fits its own measured aperture. The wrist
    // turns the entire pin. Only the swivel and extending stem follow aim.
    for(int K=0;K<2;++K)
    {
        const auto& Socket=Mount.Jaw[K];
        const auto Along=Space[Socket.Bone].GetUnitAxis(EAxis::X);
        const FQuat Orientation=FQuat::FindBetweenNormals(V::UpVector,Along);
        const double R=Socket.Radius;
        // A brass spool between two flanges, rolled over from the wall to the
        // face. An enamel button is let into the back, and a stepped boss with
        // a lens closes the front.
        SpinMount(M,Hands[K],Orientation,R,R,16,{
            {-1.6,0,EnamelBlue},{-1.5,.83,EnamelBlue},
            {-1.52,.78,Ink},{-1.495,1.02,Ink},{-1.445,1.085,Worn},{-1.385,1.085,Ink},{-1.315,.975,Ink},
            {-1.33,.997,Brass},{1.33,.997,Brass},
            {1.315,.975,Ink},{1.385,1.085,Ink},{1.445,1.085,Worn},{1.495,1.02,Ink},{1.52,.78,Ink},
            {1.5,.83,Steel},{1.585,.775,Steel},{1.605,.64,Steel},
            {1.59,.67,EnamelBlue},{1.665,.36,EnamelBlue},
            {1.65,.39,Glow},{1.715,0,Glow}});
    }
    // A little of the soft sleeve shows outside the ball. Then come an enamel
    // jacket, a brass collar with a sloping nose, and the steel stem that slides
    // in it. The cuff narrows as it enters what it holds.
    const auto Rod=[&](V Start,V End,double Scale)
    {
        const V Axis=End-Start;
        const double Length=FMath::Max(.1,Axis.Size());
        const FQuat Turn=FQuat::FindBetweenNormals(V::UpVector,Axis.GetSafeNormal(1.e-6,V::ForwardVector));
        SpinMount(M,Start,Turn,Length,Scale,12,{
            {0,3.01,Grip},{0,3.01,Grip,5.3},
            {0,2.9,EnamelBlue,4.95},{0,3.18,EnamelBlue,5.3},{.45,3.18,EnamelBlue,-1.3},
            {.45,3.05,Brass,-1.6},{.45,3.31,Brass,-1.25},{.45,3.18,Gilt,.7},{.45,2.1,Brass,1.55},
            {.45,2.17,Steel,1.4},{.73,2.17,Steel},
            {.73,2.1,Ink,-.4},{.73,2.53,Ink},{.73,2.53,Glow},{.73,2.53,Glow,1.7},{.73,2.53,Ink,1.7},{1,1.7,Ink}},16.);
    };
    for(V Tip:Hands)Rod(Center,Tip,.86*Size);
    Rod(Center,Trigger,Size);
    // Both arms leave the brass ball along one line. It turns about that line
    // and stays open at the two mouths they plug.
    const V Span=(Hands[1]-Hands[0]).GetSafeNormal(1.e-6,V::RightVector);
    SpinMount(M,Center,FQuat::FindBetweenNormals(V::UpVector,Span),4.57*Size,4.57*Size,12,{
        {-.86,.51,Brass},{-.5,.866,Brass},{0,1,Brass},{.5,.866,Brass},{.86,.51,Brass}});
    // An inked ball rides on the brass hinge pin, with an enamel button at
    // either end.
    const auto Hinge=FQuat::FindBetweenNormals(V::UpVector,Held.GetUnitAxis(EAxis::Y));
    SpinMount(M,Trigger,Hinge,Size,Size,14,{
        {-5.31,0,EnamelBlue},{-5.23,1.78,EnamelBlue},{-4.78,2.34,EnamelBlue},
        {-4.86,2.2,Brass},{-4.82,2.76,Gilt},{-4.45,3.13,Brass},{-2.2,3.13,Brass},
        {-2.6,2.96,Ink},{-1.35,3.7,Ink},{0,3.94,Worn},{1.35,3.7,Ink},{2.6,2.96,Ink},
        {2.2,3.13,Brass},{4.45,3.13,Brass},{4.82,2.76,Gilt},{4.86,2.2,Brass},
        {4.78,2.34,EnamelBlue},{5.23,1.78,EnamelBlue},{5.31,0,EnamelBlue}});
    ApplyMount(Connector,M,Changed,FTransform::Identity);
}

void UPerformer::Saddle(const FTransform& Held,bool Changed)
{
    using namespace Reef;
    const auto& Seat=Rig->Harness;
    if(!Space.IsValidIndex(Seat.Base))return;
    const V Anchor=Seat.Contact(*Rig,Space,0);
    const V Normal=Space[Seat.Base].TransformVectorNoScale(Rig->IsCrawler()?V::UpVector:V::RightVector);
    // The gun handle is pitched 0.24 rad about Y in Forge/arsenal.py.
    // Seat the cuff on the grip, above the magazine that moves on reload.
    const bool Hammer=Equipped==FNightSwing::VisualId;
    const FQuat HandleSlope(V::RightVector,.24);
    const V Joint=Held.TransformPosition(Hammer?V(0.,0.,2.05):
        V(-.9,0.,-1.)-HandleSlope.GetAxisZ()*1.12);
    const double Size=FMath::Clamp(double(Held.GetScale3D().X),.77,1.22);
    // On a large shell the metal pin vanished behind a fin or a spike.
    // Scale by the rest dimensions, never the current extension.
    const double Broad=FMath::SmoothStep(88.,192.,double(Rig->Dimensions.Y));
    const double K=Size*(1.03+Broad*.16);
    const double Wrist=Size*(Hammer?1.2+.22*Broad:1.19+.08*Broad);
    const V Socket=Anchor+Normal*(2.6*K);
    const FPaint Ink(0x172645,.41,.43),Rubber(0x332c42,.77,.14),Brass(0xf7ac44,.26,.62);
    const FPaint Steel(0xc1d5de,.26,.49),Light(0x56eddf,.23,.12,1.45),Turquoise(0x159a9d,.36,.38);
    const FPaint Worn(0x2c466d,.38,.45),Gilt(0xffd18a,.24,.62);
    FReefMesh M;
    if(SmallMount)
    {
        ReserveMount(M,58,104);
        Pivot(M,Anchor,6.64*K,Rubber,Brass);
        Pivot(M,Socket,4.13*K,Ink,Turquoise);
        Strut(M,Socket,Joint,3.53*K,Ink,Steel);
        Pivot(M,Joint,4.51*Wrist,Brass,Turquoise);
        return ApplyMount(Connector,M,Changed,FTransform::Identity);
    }
    ReserveMount(M,1176,1700);
    // A rubber foot beds into the hide under a brass ring, an inked step and a
    // ring of light. The upper half of the ball rises out of the last one. Ring
    // and step are cushions, each a quarter round in two cuts.
    const auto SeatTurn=FQuat::FindBetweenNormals(V::UpVector,Normal);
    SpinMount(M,Anchor,SeatTurn,K,K,16,{
        {-2.775,0,Rubber},{-2.6,6.5,Rubber},{.7,6.78,Rubber},{1.1,6.42,Rubber},
        {1,6.47,Brass},{1.5,6.4,Gilt},{1.95,5.72,Brass},
        {1.84,5.82,Ink},{2.26,5.62,Worn},{2.62,4.62,Ink},
        {2.52,4.8,Light},{3.05,3.85,Light}});
    SpinMount(M,Socket,SeatTurn,4.13*K,4.13*K,12,{
        {0,1,Turquoise},{.5,.866,Turquoise},{.866,.5,Turquoise},{1,0,Turquoise}});
    // A telescoping cylinder and a knuckle at either end bridge the full
    // range of swings without shearing the leather cuff as the tool rolls.
    // Only the sleeve and the steel grow with the reach. The lower collar sits
    // by the ball, the light and the upper knuckle by the cuff.
    const V Travel=Joint-Socket;
    const double Length=Travel.Size();
    const V Axis=Length>.01?Travel/Length:Normal;
    const FQuat Align=FQuat::FindBetweenNormals(V::UpVector,Axis);
    SpinMount(M,Socket,Align,FMath::Max(Length,.1),K,12,{
        {0,3.53,Ink},{.39,3.53,Worn},
        {.39,3.43,Brass,-.45},{.39,3.85,Brass,.04},{.39,3.85,Gilt,1.15},{.39,3.4,Brass,1.55},
        {.39,3.56,Turquoise,1.32},{.39,3.56,Turquoise,2.18},{.39,2.72,Turquoise,2.85},
        {.39,2.85,Steel,2.65},{1,2.85,Steel,-4.7},
        {1,2.77,Ink,-5.3},{1,3.59,Worn,-4.6},{1,3.59,Ink,-3.55},
        {1,3.59,Brass,-3.55},{1,3.86,Gilt,-3.23},{1,3.86,Brass,-1.74},{1,3.51,Brass},
        {1,2.8,Turquoise,-8.02},{1,3.23,Turquoise,-7.66},
        {1,3.25,Light,-7.45},{1,3.25,Light,-6.12},{1,2.8,Turquoise,-5.81},
        {0,3.42,Brass,3.18},{0,3.86,Gilt,3.82},{0,3.86,Brass,4.51},{0,3.42,Brass,4.93}},20.);
    const auto Turn=Hammer?Held.GetRotation():Held.GetRotation()*HandleSlope;
    const double Span=Size*(Hammer?1.27:.85);
    SpinMount(M,Joint,Turn,Span,Wrist,16,{
        {-4.74,0,Brass},{-4.7,3.81,Gilt},{-4.36,4.31,Brass},{-3.4,4.31,Brass},
        {-3.65,4.2,Ink},{-3.19,4.51,Ink},{-2.86,4.51,Worn},
        {-2.86,4.51,Turquoise},{2.86,4.51,Turquoise},
        {2.86,4.51,Worn},{3.19,4.51,Ink},{3.65,4.2,Ink},
        {3.4,4.31,Brass},{4.36,4.31,Gilt},{4.7,3.81,Brass},{4.74,0,Brass}});
    // The cross pin runs through it. A domed washer at either end is set with
    // a lit stud.
    const FQuat Cross=Turn*FQuat::FindBetweenNormals(V::UpVector,V::RightVector);
    SpinMount(M,Joint,Cross,Wrist,Wrist,16,{
        {-5.31,0,Light},{-5,1.5,Light},
        {-5.07,1.42,Ink},{-4.93,2.2,Worn},{-4.6,2.42,Ink},
        {-4.69,2.3,Brass},{-4.66,2.84,Gilt},{-4.33,3.22,Brass},{4.33,3.22,Brass},{4.66,2.84,Gilt},{4.69,2.3,Brass},
        {4.6,2.42,Ink},{4.93,2.2,Worn},{5.07,1.42,Ink},
        {5,1.5,Light},{5.31,0,Light}});
    ApplyMount(Connector,M,Changed,FTransform::Identity);
}

void UPerformer::Cradle(const FTransform& Held,bool Changed)
{
    using namespace Reef;
    const FPaint Ink(0x18203b,.33,.51),Steel(0xb4c7d7,.31,.58),Copper(0xf8a63d,.25,.62);
    const FPaint Glow(0x65f8f6,.24,.09,1.37),Rubber(0x302d43,.86);
    const FPaint Worn(0x2e3e6b,.31,.52),Gilt(0xffd088,.24,.62);
    FReefMesh M;
    if(SmallMount)ReserveMount(M,204,368);
    else ReserveMount(M,642,904);
    const double Width=Equipped==FNightSwing::VisualId?1.49:1.;
    for(int H=0;H<2;++H)
    {
        const double Sign=H?1.:-1.;
        const V Normal(0.,Sign,0.);
        const FQuat Outward=FQuat::FindBetweenNormals(V::UpVector,Normal);
        const auto& Link=Rig->Harness;
        const FNightHarness::FArm Arm(Equipped,H,Held.InverseTransformPosition(Link.Contact(*Rig,Space,H)));
        if(SmallMount)
        {
            Strut(M,Arm.Stud,Arm.Pivot,1.28*Width,Ink,Ink);
            Strut(M,Arm.Pivot,Arm.Bend,1.72*Width,Ink,Steel);
            Strut(M,Arm.Bend,Arm.Foot,1.42*Width,Steel,Copper);
            Pivot(M,Arm.Pivot,2.54*Width,Copper,Gilt);
            Pivot(M,Arm.Bend,2.14*Width,Ink,Copper);
            Pivot(M,Arm.Foot,2.16*Width,Rubber,Copper);
            continue;
        }
        // Keep the topology fixed so even a fully contracted piston can
        // be rendered by updating the same section on the next tick.
        const auto Tube=[&](V A,V B,std::initializer_list<FMountRing> Rings)
        {
            const V D=B-A;
            const FQuat Q=FQuat::FindBetweenNormals(V::UpVector,D.GetSafeNormal(1.e-6,V::UpVector));
            SpinMount(M,A,Q,FMath::Max(.1,D.Size()),Width,8,Rings,4.);
        };
        const auto Hub=[&](V At,int Sides,std::initializer_list<FMountRing> Rings)
        {
            SpinMount(M,At,Outward,1.,Width,Sides,Rings);
        };
        // The motion checks in NightTouch.cpp stand in for these parts with
        // capsules: 1.85 round the upper link, 1.66 round the lower one, 2.14
        // at the bend and 2.04 at the foot. No ring may pass them.
        Tube(Arm.Stud,Arm.Pivot,{{0,0,Ink},{0,1.28,Ink},{1,1.28,Ink}});
        // A copper drum with both its rims rolled over. An inked dome with a
        // lens is let into the outer face.
        Hub(Arm.Pivot,12,{
            {-1.775,0,Copper},{-1.71,2.18,Gilt},{-1.32,2.54,Copper},{1.24,2.54,Copper},{1.775,1.94,Gilt},
            {1.72,1.97,Ink},{2.2,1,Worn},
            {2.1,1.07,Glow},{2.38,0,Glow}});
        // The upper link narrows inside both hubs, away from the lens and cap.
        // Its steel slides out from under an inked lip.
        Tube(Arm.Pivot,Arm.Bend,{
            {0,1.1,Ink},{.39,1.72,Ink,-.35},{.39,1.5,Ink,.05},
            {.39,1.55,Steel,-.15},{.8,1.55,Steel},
            {.8,1.45,Glow,-.35},{.8,1.85,Glow},{1,1.1,Glow}});
        // The inner ends of the bend and the stirrup face the case. They close
        // in a low cone, which leaves their rings for the outer rims.
        Hub(Arm.Bend,10,{
            {-1.96,0,Ink},{-1.6,2.14,Ink},{1.35,2.14,Ink},{1.92,1.44,Worn},
            {1.74,1.62,Copper},{2.13,1.3,Gilt},{2.285,0,Copper}});
        Tube(Arm.Bend,Arm.Foot,{
            {0,1.19,Steel},{1,1.19,Steel,-2.6},
            {1,1.08,Copper,-3.25},{1,1.66,Gilt,-2.75},{1,1.66,Copper}});
        // The stirrup: a rubber bar with a rolled copper flange at its end.
        Hub(Arm.Foot,10,{
            {-3.465,0,Rubber},{-3.15,1.78,Rubber},{3.05,1.78,Rubber},
            {2.88,1.68,Copper},{3.14,2.04,Copper},{3.44,2.04,Gilt},{3.68,1.72,Copper},{3.785,0,Copper}});
    }
    ApplyMount(Connector,M,Changed,Held);
}
