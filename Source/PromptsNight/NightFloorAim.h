#pragma once

#include "NightMalletAim.h"

namespace NightMalletAim
{
// Bend both arms through the same angle about the line joining
// corresponding joints. Evaluate from the hands back toward the body so
// the two grip frames are transported together at every step. The curve
// of a tentacle shares the bend among its links.
struct FFold
{
    struct FBar
    {
        int A,B;
        V Origin,Axis;
        float Weight;
    };
    FBar Bars[5];
    int Count=0;
    void Add(int A,int B,V P,V Q,float Weight)
    {
        const V Axis=(Q-P).GetSafeNormal();
        // Project onto lateral pitch. A pair that is almost fore and aft
        // has little leverage and should not flip when the take rolls.
        Bars[Count++]={A,B,P,Axis,Weight*Axis.Y};
    }
    template<typename F>
    void Apply(float Bend,V& Hand,R& Facing,F Update) const
    {
        for(int I=0;I<Count;++I)
        {
            const FBar& Bar=Bars[I];
            const float Angle=Bar.Weight*Bend;
            if(FMath::Abs(Angle)<.00001f)continue;
            const R Q(Bar.Axis,Angle);
            Hand=Bar.Origin+Q.RotateVector(Hand-Bar.Origin);
            Facing=(Q*Facing).GetNormalized();
            Update(Bar.A,Bar.B,Q);
        }
    }
};

// Incoming normals point into the struck surface. On a floor this can be
// straight down with a zero (or signed) distance from the performer's feet.
// Define the contact by the support of the entire bell, not its centre.
struct FDeck
{
    V Spot;
    V Normal;
    float Scale;

    float Space(V Hand,R Facing,float Travel) const
    {
        const V Local=Facing.UnrotateVector(Normal);
        return ((Spot-Hand)|Normal)-Scale*((65.f+Travel)*Local.Z+Support(Local));
    }

    // Transport one bend plane from the filmed pose to the new grip.
    // Independent shortest rotations for the upper and lower segments
    // can disagree by half a turn when a folded arm points back at its
    // base. Two signed changes of flexion preserve the original roll.
    static void Bend(V Upper,V Lower,V Line,R& Above,R& Below)
    {
        const V Reach=Upper+Lower;
        const V Before=Reach.GetSafeNormal(1.e-6f,V::ForwardVector);
        const V Forward=Line.GetSafeNormal(1.e-6f,Before);
        const R Turn=R::FindBetweenNormals(Before,Forward);
        const V Cross=Before^Upper;
        const float Height=Cross.Size();
        const V Axis=Cross.GetSafeNormal(1.e-6f,(Before^V::UpVector).GetSafeNormal(1.e-6f,V::RightVector));
        const float Length=FMath::Max(.01f,Line.Size());
        const float Along=(Length*Length+Upper.SizeSquared()-Lower.SizeSquared())/(2.f*Length);
        const float Side=FMath::Sqrt(FMath::Max(0.f,Upper.SizeSquared()-Along*Along));
        const float First=FMath::Atan2(Side,Along)-FMath::Atan2(Height,Upper|Before);
        const float Second=FMath::Atan2(Height,Lower|Before)-FMath::Atan2(Side,Length-Along);
        Above=(Turn*R(Axis,First)).GetNormalized();
        Below=(Turn*R(Axis,Second)).GetNormalized();
    }

    struct FGrip
    {
        V Base;
        V Pin;
        float Radius,Minimum;
    };
    struct FFit
    {
        V Hand;
        R Turn;
        float Travel;
    };

    // Inside the radius of the unbent swing a third adjustment is needed.
    // Close the elbows (or draw the two leading arms under the mantle).
    // The hand and both grip offsets are a single rigid part. Find the
    // closest grip to the ground target inside both arms' reach spheres.
    FFit Decide(bool Radial,V Hand,R Facing) const
    {
        const V Shaft=Facing.GetAxisZ();
        const V Ahead=V::VectorPlaneProject(V::ForwardVector,Normal).GetSafeNormal();
        const V Place=Spot+Ahead*FMath::Max(0.f,((Radial?58.f:42.f)-Spot.X)/FMath::Max(.4f,Ahead.X));
        // Leave room ahead of the knees. A tentacle must clear the floor
        // even when the centre of its bell is quite low.
        const float Lift=FMath::Max(0.f,(Radial?49.f:62.f)-((Spot-Hand)|Normal));
        const float Tight=1.f-FMath::Clamp((Place.X-52.f)/76.f,0.f,1.f);
        V Rest=Hand-Normal*Lift;
        Rest.X=FMath::Lerp(Rest.X,Radial?48.f:36.f,Tight);
        Rest.Y*=1.f-.83f*Tight;
        if(Radial)
        {
            // Slide the grip out along a wide side strike. Keeping
            // the hands over the middle of the mantle would point
            // the shaft back through the last free tentacle links.
            const float Load=FMath::SmoothStep(45.f,96.f,FMath::Abs(Spot.Y))*Tight;
            Rest.Y+=FMath::Sign(Spot.Y)*35.5f*Load;
        }
        const float SafeSpace=(Radial?48.f:58.f)*Scale;
        Rest-=Normal*FMath::Max(0.f,SafeSpace-((Spot-Rest)|Normal));
        R Want=R::Identity;
        V Destination=Place;
        for(int I=0;I<4;++I)
        {
            const float Radius=Scale*Support((Want*Facing).UnrotateVector(Normal));
            Destination=Place-Normal*Radius;
            const V NewShaft=(Destination-Rest).GetSafeNormal(1.e-5f,Shaft);
            Want=R::FindBetweenNormals(Shaft,NewShaft).GetNormalized();
        }
        const float WantLength=FMath::Clamp((Destination-Rest).Size(),51.f*Scale,353.f*Scale);
        const float Angle=Want.GetAngle();
        const float Limit=Radial?1.58f:1.36f;
        if(Angle>Limit)Want=R::Slerp(R::Identity,Want,Limit/Angle);
        return {Destination-Want.RotateVector(Shaft)*WantLength,Want,WantLength/Scale-65.f};
    }

    bool Settle(const FGrip (&Arms)[2],bool Radial,V Hand,R Facing,float Travel,float Weight,float Latch,
                const FFit& Locked,FFit& Fit) const
    {
        const float Tight=1.f-FMath::Clamp((Spot.X-52.f)/76.f,0.f,1.f);
        Weight*=.39f+.61f*Tight;
        if(Weight<.0005f)return false;
        const float Length=(65.f+Travel)*Scale;
        const float WantLength=(65.f+Locked.Travel)*Scale;
        const V Ahead=V::VectorPlaneProject(V::ForwardVector,Normal).GetSafeNormal();
        auto Try=[&](float A)
        {
            const R Turn=R::Slerp(R::Identity,Locked.Turn,A).GetNormalized();
            const R Goal=(Turn*Facing).GetNormalized();
            const V Axis=Goal.GetAxisZ();
            const float Span=FMath::Lerp(Length,WantLength,A);
            const float Edge=Scale*Support(Goal.UnrotateVector(Normal));
            const float Rate=Axis|Normal;
            const float Front=Edge+Rate*Span;
            const float Reserve=FMath::Min(0.f,FMath::Max(-14.f*Scale,51.f*Scale-Span)*Rate);
            const float Outlet=FMath::Max(0.f,FMath::Min(9.f*Scale,353.f*Scale-Span)*Rate);
            const float Clear=FMath::Min(Radial?35.f:25.f,Hand.X-1.f);
            V Grip=FMath::Lerp(Hand,Locked.Hand,A);
            V Centres[2];
            for(int K=0;K<2;++K)Centres[K]=Arms[K].Base-Turn.RotateVector(Arms[K].Pin-Hand);
            const float Gap=Space(Hand,Facing,Travel);
            const float Free=FMath::Max(0.f,Gap)*(1.f-Latch);
            const float MinGap=FMath::Min(0.f,Gap);
            for(int Pass=0;Pass<14;++Pass)
            {
                Grip.X=FMath::Max(Clear,Grip.X);
                const float Left=((Spot-Grip)|Normal)-Front;
                Grip+=Normal*(Left-FMath::Clamp(Left,MinGap+Reserve,Free+Outlet));
                bool Good=true;
                for(int K=0;K<2;++K)
                {
                    const V Line=Grip-Centres[K];
                    const float Range=Line.Size();
                    const float AtRest=(Arms[K].Base-Arms[K].Pin).Size();
                    const float Max=FMath::Lerp(FMath::Max(AtRest,Arms[K].Radius),Arms[K].Radius,A);
                    const float Min=FMath::Lerp(FMath::Min(AtRest,Arms[K].Minimum),Arms[K].Minimum,A);
                    if(Range>Max+.0005f || Range<Min-.0005f)
                    {
                        Good=false;
                        Grip=Centres[K]+Line.GetSafeNormal(1.e-6f,Ahead)*FMath::Clamp(Range,Min,Max);
                    }
                }
                if(Good)
                {
                    if(Grip.X<Clear-.001f)continue;
                    float Final=Span;
                    const float Margin=((Spot-Grip)|Normal)-Front;
                    if(Margin<MinGap || Margin>Free)
                    {
                        if(Rate<.001f && FMath::Abs(Margin-FMath::Clamp(Margin,MinGap,Free))>.001f)return false;
                        Final+=((Margin-FMath::Clamp(Margin,MinGap,Free))/FMath::Max(.001f,Rate));
                    }
                    Fit={Grip,Turn,FMath::Clamp(Final/Scale-65.f,-14.f,288.f)};
                    return true;
                }
            }
            return false;
        };
        if(Try(Weight))return true;
        float Lo=0.f,Hi=Weight;
        for(int Pass=0;Pass<10;++Pass)
        {
            const float Mid=(Lo+Hi)*.5f;
            if(Try(Mid))Lo=Mid;
            else Hi=Mid;
        }
        return Lo>.0005f;
    }

    // Swivel about the harness, never translate it. A target closer than
    // the collapsed shaft moves the contact along the plane, retaining the
    // shortest distance to the requested point and the same grip.
    // On a moving mount the height at impact can differ considerably
    // from the pose at wind-up. Re-aim the telescoping stem before the
    // final contact solve. Near a horizontal shaft, extending to meet
    // the deck alone could send the head a metre past the sight.
    void Cradle(V& Hand,R& Facing,float& Travel,float Weight,R Reference) const
    {
        const V Line=Spot-Hand;
        const float Height=Line|Normal;
        const V Side=Line-Normal*Height;
        const float Shortest=51.f*Scale;
        const float Drop=FMath::Sqrt(FMath::Max(0.f,Shortest*Shortest-Side.SizeSquared()));
        float Edge=Scale*Support(Reference.UnrotateVector(Normal));
        float Rise=0.f,Size=0.f;
        R Turn=R::Identity;
        for(int I=0;I<5;++I)
        {
            // Take up a short reach by raising the tool end of the
            // bracket. Its body and palm pins stay in their sockets.
            Rise=FMath::Clamp(Drop+Edge-Height,0.f,30.f*Scale);
            const V Aim=Side+Normal*(Height+Rise-Edge);
            Size=Aim.Size();
            if(Size<.001f)return;
            Turn=R::FindBetweenNormals(Reference.GetAxisZ(),Aim/Size);
            Edge=Scale*Support((Turn*Reference).UnrotateVector(Normal));
        }
        const float Angle=2.f*FMath::Acos(FMath::Min(1.f,FMath::Abs(Turn.W)));
        const float Gain=Weight*(1.f-FMath::SmoothStep(.98f,1.66f,Angle));
        const float Reach=FMath::Clamp(Size/Scale-65.f,-14.f,288.f);
        Hand-=Normal*(Gain*Rise);
        Facing=(R::Slerp(R::Identity,Turn,Gain)*Facing).GetNormalized();
        Travel=FMath::Lerp(Travel,Reach,Gain);
    }

    FWrap Harness(V Hand,R Facing) const
    {
        const V Dir=Facing.GetAxisZ();
        const float Below=(Spot-Hand)|Normal;
        const V Across=Spot-Hand-Normal*Below;
        const V Along=Across.GetSafeNormal(1.e-6f,V::VectorPlaneProject(V::ForwardVector,Normal).GetSafeNormal());
        float Edge=Scale*Support(Facing.UnrotateVector(Normal));
        FWrap Best;
        for(int I=0;I<6;++I)
        {
            const float Rise=Below-Edge;
            const float Slide=FMath::Clamp(FMath::Sqrt(Across.SizeSquared()+Rise*Rise)/Scale-65.f,-14.f,288.f);
            const float Span=(65.f+Slide)*Scale;
            const float Side=FMath::Sqrt(FMath::Max(0.f,Span*Span-Rise*Rise));
            const V Target=(Along*Side+Normal*Rise).GetSafeNormal(1.e-6f,Dir);
            const R Adjust=R::FindBetweenNormals(Dir,Target);
            const R Turn=(Adjust*Facing).GetNormalized();
            Edge=Scale*Support(Turn.UnrotateVector(Normal));
            const V Difference=Spot-Normal*Edge-(Hand+Turn.GetAxisZ()*Span);
            const float Penalty=Difference.SizeSquared()+800.f*FMath::Square(Difference|Normal)+
                FMath::Square(Adjust.GetAngle()*16.f)+FMath::Square(Slide*Scale*.09f);
            if(Penalty<Best.Cost)Best={{Adjust,Slide},0.f,Penalty};
        }
        return Best;
    }

    // Rotate both complete grip chains around their shared attachment
    // line. One pitch, one yaw and one linear guide leave the palms or
    // tentacle tips in exactly the same pose against the handle. The yaw
    // comes from the trunk or mantle. The sockets never leave the body.
    FWrap Pair(V Center,V Axis,V Base,V Hand,R Facing,bool Mantle,V FloorUp) const
    {
        // A mantle turns around its support normal. Rotating a tilted
        // body about world Z presses the uphill arms under a ramp.
        const V Spin=Mantle?FloorUp:V::UpVector;
        const float Limit=Mantle?.97f:.80f;
        const float Swing=Mantle?1.27f:1.08f;
        FWrap Best;
        auto Try=[&](float Pitch)
        {
            if(FMath::Abs(Pitch)>Swing)return;
            const R Lift(Axis,Pitch);
            const V Grip=Base+Lift.RotateVector(Hand-Base);
            const R Raised=(Lift*Facing).GetNormalized();
            const V Dir=Raised.GetAxisZ();
            const V Arm=Grip-Center;
            float Edge=Scale*Support(Raised.UnrotateVector(Normal));
            const V Target=Spot-Center-Edge*Normal;
            const float Run=Arm|Dir;
            float Size=FMath::Sqrt(FMath::Max(0.f,Target.SizeSquared()-Arm.SizeSquared()+Run*Run))-Run;
            Size=FMath::Clamp(Size,51.f*Scale,353.f*Scale);
            for(int I=0;I<4;++I)
            {
                const V Desired=Spot-Center-Edge*Normal,Tip=Arm+Size*Dir;
                const float Yaw=FMath::Clamp(FMath::Atan2(Spin|(Tip^Desired),
                    (Tip|Desired)-(Tip|Spin)*(Desired|Spin)),-Limit,Limit);
                const R Heading(Spin,Yaw);
                const V N=Heading.UnrotateVector(Normal);
                Edge=Scale*Support(Raised.UnrotateVector(N));
                const float Into=Dir|N;
                if(FMath::Abs(Into)>.035f)
                    Size=FMath::Clamp((((Spot-Center)|Normal)-Edge-(Arm|N))/Into,51.f*Scale,353.f*Scale);
                const V End=Center+Heading.RotateVector(Arm+Size*Dir);
                const V Delta=Spot-Normal*Edge-End;
                const float Slide=Size/Scale-65.f;
                // Two circles can meet on either side of the shoulder.
                // Reject the tucked solution that puts the handle through
                // the abdomen or pulls the head behind the player's feet.
                const V GripAt=Center+Heading.RotateVector(Arm);
                const float Ahead=FMath::Max(0.f,(Mantle?53.f:44.f)-End.X);
                const float HandRoom=FMath::Max(0.f,23.f-GripAt.X);
                const float TurnBack=FMath::Max(0.f,GripAt.X-End.X-3.f);
                const float Penalty=Delta.SizeSquared()+800.f*FMath::Square(Delta|Normal)+
                    32.f*Ahead*Ahead+12.f*HandRoom*HandRoom+6.f*TurnBack*TurnBack+
                    FMath::Square(Pitch*18.f)+FMath::Square(Yaw*12.f)+FMath::Square(Slide*Scale*.10f);
                if(Penalty<Best.Cost)Best={{Heading,Slide},Pitch,Penalty};
            }
        };
        float Step=Swing/9.f;
        for(int I=-9;I<=9;++I)Try(Step*I);
        for(int J=0;J<5;++J)
        {
            const float Mid=Best.Lift;
            Step*=.25f;
            for(int I:{-3,-2,-1,1,2,3})Try(Mid+Step*I);
        }
        return Best;
    }
};
}
