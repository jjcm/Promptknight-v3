#pragma once
#include "CoreMinimal.h"

// Aiming correction for one recorded hammer blow. Solve once during the
// wind-up, in performer centimetres. Keep the grip and the moving end on
// one rigid hinge and leave the camera, hit query and capsule untouched.
namespace NightMalletAim
{
using V=FVector3f;
using R=FQuat4f;

// The remembered side can face the wrong way after a very close brush
// with a jamb. Require a clear endpoint before looking for the first touch.
template<class Measure>
inline void ClearGuard(Measure Remaining,V Normal,bool Chest,V& Axis,float& Hi,float& Side)
{
    if(Remaining(R(Axis,Hi))>=-.003f)return;
    const V Up=V::UpVector;
    const V LiftAxis=(Normal^Up).GetSafeNormal();
    float Best=BIG_NUMBER;
    V BestAxis=Axis;
    for(float Direction:{-1.f,1.f})
    {
        for(float Elevation:{0.f,.65f,1.31f})
        {
            if(!Chest && Elevation>0.f)continue;
            const V Candidate=(Up*(Direction*FMath::Cos(Elevation))+LiftAxis*FMath::Sin(Elevation)).GetSafeNormal();
            float Lo=0.f,Limit=1.69f;
            if(Remaining(R(Candidate,Limit))<0.f)continue;
            for(int I=0;I<9;++I)
            {
                const float Mid=(Lo+Limit)*.5f;
                if(Remaining(R(Candidate,Mid))<0.f)Lo=Mid;
                else Limit=Mid;
            }
            if(Limit<Best){Best=Limit;BestAxis=Candidate;}
        }
    }
    if(Best<BIG_NUMBER)
    {
        Axis=BestAxis;
        Hi=Best;
        Side=Axis.Z<0.f?-1.f:1.f;
    }
}

struct FSeat
{
    R Turn=R::Identity;
    float Slide=0.f;
};

inline float Support(V N)
{
    return 20.8f*FMath::Abs(N.X)+12.25f*FMath::Sqrt(N.Y*N.Y+N.Z*N.Z);
}

// A large tool may clear a wall on either side of the aim ray. During
// recovery, bound the angular speed of the chest in player space and
// project that pose back outside the wall. A plain quaternion blend can
// pass through the panel, even when both endpoints are clear of it.
inline R Recover(R Previous,R Current,V Lever,R Bell,float Scale,V Normal,
                 float Space,float Height,float Dt)
{
    const R Relative=(Previous*Current.Inverse()).GetNormalized();
    const float Angle=2.f*FMath::Acos(FMath::Min(1.f,FMath::Abs(Relative.W)));
    const float Limit=Dt*9.f;
    if(Angle<=Limit+.0001f)return R::Identity;
    const R Hold=R::Slerp(R::Identity,Relative,1.f-Limit/Angle).GetNormalized();
    const V Arm=Hold.RotateVector(Lever);
    const R Held=Hold*Bell;
    auto Room=[&](R Turn)
    {
        const V N=Turn.UnrotateVector(Normal);
        return Space-(Arm|N)-Scale*Support(Held.UnrotateVector(N));
    };
    auto Above=[&](R Turn)
    {
        const V Up=Turn.UnrotateVector(V::UpVector);
        return Height+(Arm|Up)-Scale*Support(Held.UnrotateVector(Up))>=.5f;
    };
    if(Room(R::Identity)>=0.f && Above(R::Identity))return Hold;
    const V Across=(V::UpVector^Normal).GetSafeNormal();
    const V Out=V::UpVector*(Across|Arm)-Across*FMath::Max(0.f,Arm.Z);
    const V Axis=Out.GetSafeNormal(1.e-5f,-Across);
    float Lo=0.f,Hi=Angle-Limit+.012f;
    if(Room(R(Axis,Hi))<0.f || !Above(R(Axis,Hi)))return R::Identity;
    for(int Step=0;Step<11;++Step)
    {
        const float Mid=.5f*(Lo+Hi);
        if(Room(R(Axis,Mid))<0.f || !Above(R(Axis,Mid)))Lo=Mid;
        else Hi=Mid;
    }
    return (R(Axis,Hi)*Hold).GetNormalized();
}

// Horizontal contact just above a floor is a two-surface constraint.
// For each pitch, first place the bell along the shaft. Find the lowest
// pitch where that extension also leaves the striking face above ground.
inline FSeat LowSeat(V Hinge,V Hand,R Bell,float Scale,float Slide,V Normal,
                     float Depth,float Weight,bool InAir)
{
    const FSeat Start{R::Identity,Slide};
    const V Tip=Hand+Bell.GetAxisZ()*((65.f+Slide)*Scale);
    const float Shortfall=Depth-(Tip|Normal)-Scale*Support(Bell.UnrotateVector(Normal));
    if(Shortfall<=.01f || Shortfall>=30.f || Weight<=0.f)return Start;
    const float Factor=1.f-FMath::SmoothStep(15.f,30.f,Shortfall);
    const float Contact=Depth-Shortfall*(1.f-Weight*Factor);
    const V Axis=((Tip-Hinge)^V::UpVector).GetSafeNormal(1.e-5f,-V::RightVector);
    FSeat Result=Start;
    auto Reach=[&](float Tilt)
    {
        const R Turn(Axis,Tilt);
        const V From=Hinge+Turn.RotateVector(Hand-Hinge);
        const R Facing=Turn*Bell;
        const V Sight=Facing.UnrotateVector(Normal);
        if(Sight.Z<.26f)return false;
        const float Travel=((Contact-(From|Normal))/Scale-Support(Sight))/Sight.Z-65.f;
        if(Travel< -14.f || Travel>288.f || FMath::Abs(Travel-Slide)>46.f)return false;
        const V Up=Facing.UnrotateVector(V::UpVector);
        if(!InAir && From.Z+Scale*(Up.Z*(65.f+Travel)-Support(Up))<1.f)return false;
        Result={Turn,Travel};
        return true;
    };
    if(Reach(0.f))return Result;
    float Lo=0.f,Hi=.162f;
    if(!Reach(Hi))return Start;
    for(int I=0;I<12;++I)
    {
        const float Mid=(Lo+Hi)*.5f;
        if(Reach(Mid))Hi=Mid;
        else Lo=Mid;
    }
    return Result;
}

inline FSeat Place(V Pivot,V Hand,R Bell,float Scale,V Spot,V Normal,
                   bool Mount,bool Radial,float Initial,bool InAir)
{
    const V Arm=Hand-Pivot,Shaft=Bell.GetAxisZ();
    const V Offset=Spot-Pivot;
    const float Range=Arm|Shaft;
    const float Lateral2=FMath::Max(0.f,Arm.SizeSquared()-Range*Range);
    const float MaxAngle=Mount?2.18f:Radial?.42f:.77f;
    const float Radius=Scale*Support(Bell.UnrotateVector(Normal));
    const float Goal=FMath::Sqrt(FMath::Max(0.f,(Offset-Normal*Radius).SizeSquared()-Lateral2));
    const float Ideal=(Goal-Range)/Scale-65.f;
    const float Start=FMath::Clamp(Initial,-14.f,288.f);
    float Best=BIG_NUMBER;
    FSeat Result{R::Identity,Start};
    auto Score=[&](R Turn,float Angle,float Travel,V Before,float Edge)
    {
        const V Tip=Turn.RotateVector(Before);
        const R Facing=Turn*Bell;
        const float Air=InAir?0.f:FMath::Min(0.f,Pivot.Z+Tip.Z-Scale*Support(Facing.UnrotateVector(V::UpVector))-4.f);
        const V Error=Offset-Tip-Normal*Edge;
        const float Gap=Error|Normal;
        // Staying on the surface and above the ground take priority.
        // Among equivalent contacts favour the modest adjustment.
        const float Cost=Error.SizeSquared()+95.f*Gap*Gap+185.f*Air*Air+
            FMath::Square(Angle*(Mount?14.f:31.f))+FMath::Square(.08f*Travel*Scale);
        if(Cost<Best){Best=Cost;Result={Turn,Travel};}
    };
    auto Try=[&](float Length)
    {
        const float Travel=FMath::Clamp(Length,-14.f,288.f);
        const V Before=Arm+Shaft*((65.f+Travel)*Scale);
        const float Size=Before.Size();
        if(Size<1.f)return;
        const V Dir=Before/Size;
        const V Along=Before-Normal*(Before|Normal);
        V Ahead=Offset-Normal*(Offset|Normal);
        // In close quarters the retracted bell cannot reach the near
        // point. Use the nearest place on its arc on this same panel,
        // preferring the side on which the filmed stroke already lies.
        if(!Mount && (Ahead|Along)<0.f && Ahead.SizeSquared()<FMath::Square(.7f*Size))
            Ahead+=Along*1.3f;
        const V Side=Ahead.GetSafeNormal(1.e-5f,Along.GetSafeNormal(1.e-5f,V::UpVector));
        float Edge=Radius;
        R Turn=R::Identity;
        float Angle=0.f;
        for(int Step=0;Step<4;++Step)
        {
            const float Axial=FMath::Clamp(((Offset|Normal)-Edge)/Size,-1.f,1.f);
            V Target=Normal*Axial+Side*FMath::Sqrt(FMath::Max(0.f,1.f-Axial*Axial));
            if(Radial)
            {
                // The mantle and loaded tentacles turn together. Tilt
                // would lift some feet off the ground.
                const float Yaw=FMath::Atan2((Dir^Target).Z,Dir.X*Target.X+Dir.Y*Target.Y);
                const float Bounded=FMath::Clamp(Yaw,-MaxAngle,MaxAngle);
                Angle=FMath::Abs(Bounded);
                Turn=R(V::UpVector,Bounded);
            }
            else
            {
                V Axis=Dir^Target;
                const float Span=Axis.Size();
                Angle=FMath::Min(MaxAngle,FMath::Atan2(Span,Dir|Target));
                Turn=R(Axis.GetSafeNormal(1.e-6f,V::UpVector),Angle);
            }
            const R Facing=Turn*Bell;
            Edge=Scale*Support(Facing.UnrotateVector(Normal));
        }
        Score(Turn,Angle,Travel,Before,Edge);
    };
    if(Mount)
    {
        // The saddle is a ball joint. Measure the bell's support again
        // on the new bearing before choosing how far the shaft travels.
        // A glancing strike can move the contact face by half a head.
        float Face=Radius;
        for(int K=0;K<5;++K)
        {
            const V Line=Offset-Normal*Face;
            const V Dir=Line.GetSafeNormal(1.e-5f,Shaft);
            const R Aim=R::FindBetweenNormals(Shaft,Dir)*Bell;
            Face=Scale*Support(Aim.UnrotateVector(Normal));
        }
        Try((Offset-Normal*Face).Size()/Scale-65.f);
    }
    else if(!Radial && (Offset|Normal)>39.f)
    {
        // Solve length and bearing together. The elbow-to-tip lever
        // includes the displacement from the chest to the handle.
        // Re-evaluate the projected thickness at each new bearing.
        float Edge=Radius;
        for(int I=0;I<6;++I)
        {
            const V Line=Offset-Normal*Edge;
            const float Reach=FMath::Sqrt(FMath::Max(0.f,Line.SizeSquared()-Lateral2));
            const float Travel=FMath::Clamp((Reach-Range)/Scale-65.f,-14.f,288.f);
            const V Lever=Arm+Shaft*((65.f+Travel)*Scale);
            const V Target=Line.GetSafeNormal(1.e-6f,Normal);
            const V Dir=Lever.GetSafeNormal(1.e-6f,Shaft);
            const V Axis=Dir^Target;
            const float Angle=FMath::Min(MaxAngle,FMath::Atan2(Axis.Size(),Dir|Target));
            const R Turn(Axis.GetSafeNormal(1.e-6f,V::UpVector),Angle);
            Edge=Scale*Support((Turn*Bell).UnrotateVector(Normal));
            Score(Turn,Angle,Travel,Lever,Edge);
        }
    }
    Try(Start);
    Try(Ideal);
    Try(-14.f);
    Try(0.f);
    Try(FMath::Lerp(Ideal,Start,.33f));
    Try(FMath::Lerp(Ideal,Start,.67f));
    Try(Ideal+19.f/Scale);
    Try(Ideal+42.f/Scale);
    return Result;
}

// For a high strike a moving mantle can put the two loaded tentacles at
// a different height from the wind-up. Give the same pair of sockets a
// small pitch correction before extending a steeply inclined shaft.
inline float FollowHigh(V Base,V Axis,V Hand,R Bell,float Scale,V Normal,V Spot)
{
    const V Offset=Hand-Base;
    const V Shaft=Bell.GetAxisZ();
    const float Along=Offset|Shaft;
    const float Side2=FMath::Max(0.f,Offset.SizeSquared()-Along*Along);
    float Angle=0.f;
    for(int I=0;I<3;++I)
    {
        const float Edge=Scale*Support((R(Axis,Angle)*Bell).UnrotateVector(Normal));
        const V Target=Spot-Normal*Edge-Base;
        const float Length=FMath::Sqrt(FMath::Max(0.f,Target.SizeSquared()-Side2))-Along;
        const V Aim=Offset+Shaft*FMath::Clamp(Length,Scale*51.f,Scale*353.f);
        const float S=Axis|(Aim^Target);
        const float C=(Aim|Target)-(Aim|Axis)*(Target|Axis);
        Angle=FMath::Clamp(FMath::Atan2(S,FMath::Max(1.f,C)),-.32f,.32f);
    }
    return Angle;
}

// The two loaded tentacles leave the mantle at fixed sockets. A rotation
// about the line joining those sockets moves both complete curves, their
// wrapped tips and the handle together. The remaining six arms stay planted.
// Resolve yaw on the surface, then pick the smallest change that brings the
// centre of the bell near the requested point. Solved once per swing.
struct FWrap
{
    FSeat Seat;
    float Lift=0.f;
    float Cost=BIG_NUMBER;
};
inline FWrap Wrap(V A,V B,V Hand,R Bell,float Scale,V Spot,V Normal,bool InAir)
{
    const V Hinge=(B-A).GetSafeNormal(1.e-5f,V::RightVector);
    const V Middle=(A+B)*.5f;
    const float Sign=((Hinge^(Hand-Middle)).Z<0.f)?-1.f:1.f;
    const float Depth=Spot|Normal;
    const float Across=FMath::Max(.001f,Normal.Size2D());
    const float Bearing=FMath::Atan2(Normal.Y,Normal.X);
    const float Baseline=FMath::Atan2(Hand.Y,Hand.X);
    FWrap Best;
    auto Raise=[&](float Angle)
    {
        const R H(Hinge,Angle*Sign);
        const V Base=Middle+H.RotateVector(Hand-Middle);
        const R Facing=H*Bell;
        const V Shaft=Facing.GetAxisZ();
        const V Goal=Spot-Normal*(Scale*Support(Facing.UnrotateVector(Normal)));
        const float Rho=Goal.Size2D();
        const float Projection=Base.X*Shaft.X+Base.Y*Shaft.Y;
        const float Flat2=Shaft.SizeSquared2D();
        const float Preferred=(Goal.Z-Base.Z)*Shaft.Z+(Rho-Base.Size2D())*
            Projection/FMath::Max(1.f,Base.Size2D());
        auto Stroke=[&](float Reach)
        {
            const float Travel=FMath::Clamp(Reach/Scale-65.f,-14.f,288.f);
            const V Tip=Base+Shaft*((65.f+Travel)*Scale);
            if(Tip.SizeSquared2D()<1.f)return;
            const float Flat=FMath::Max(1.f,Tip.Size2D()*Across);
            const float Delta=Bearing-FMath::Atan2(Tip.Y,Tip.X);
            for(float Side:{1.f,-1.f})
            {
                V N=Normal;
                R Turn=R::Identity;
                float Yaw=0.f,Edge=0.f;
                for(int I=0;I<4;++I)
                {
                    Edge=Scale*Support(Facing.UnrotateVector(N));
                    const float Cos=(Depth-Edge-Tip.Z*Normal.Z)/Flat;
                    const float Around=FMath::Acos(FMath::Clamp(Cos,-1.f,1.f));
                    Yaw=FMath::Clamp(FMath::UnwindRadians(Delta+Side*Around),-1.16f,1.16f);
                    Turn=R(V::UpVector,Yaw);
                    N=Turn.UnrotateVector(Normal);
                }
                const V End=Turn.RotateVector(Tip);
                Edge=Scale*Support(Facing.UnrotateVector(N));
                const V Diff=Spot-Normal*Edge-End;
                const float Gap=Diff|Normal;
                const float Low=InAir?0.f:FMath::Min(0.f,End.Z-Scale*Support(Facing.UnrotateVector(V::UpVector))-3.f);
                // Don't push the proximal grip back into the mantle.
                const float Cramped=FMath::Max(0.f,.62f*Hand.Size2D()-Base.Size2D());
                const float Sideways=FMath::UnwindRadians(Baseline+Yaw);
                const float Cost=Diff.SizeSquared()+480.f*Gap*Gap+200.f*Low*Low+5.f*Cramped*Cramped+
                    FMath::Square(Angle*21.f)+FMath::Square(Yaw*12.f)+FMath::Square(Sideways*12.f)+
                    FMath::Square(Travel*Scale*.08f)+
                    // Leave room to absorb the thrust just before and
                    // after the contact frame at a full arm's reach.
                    FMath::Square(2.4f*FMath::Min(0.f,Travel-5.f)*Scale)*
                    FMath::Clamp((Depth-66.f)/42.f,0.f,1.f);
                if(Cost<Best.Cost)Best={{Turn,Travel},Angle*Sign,Cost};
            }
        };
        Stroke(51.f*Scale);
        if(Preferred>51.f*Scale)Stroke(Preferred);
        const float D=Projection*Projection+Flat2*(Rho*Rho-Base.SizeSquared2D());
        if(D>0.f && Flat2>.0001f)
        {
            const float Reach=(FMath::Sqrt(D)-Projection)/Flat2;
            if(Reach>51.f*Scale)Stroke(Reach);
        }
    };
    for(int I=-9;I<=12;++I)Raise(I*.084f);
    const float Center=Best.Lift*Sign;
    for(int I:{-3,-2,-1,1,2,3})Raise(Center+I*.021f);
    return Best;
}
}
