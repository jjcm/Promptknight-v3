#pragma once

#include "NightFloorAim.h"

namespace NightMalletAim
{
// The recorded swing has already seated the bell. Keep both hands rigidly
// attached as they follow the sight along the panel. All corrections are
// tangent to that plane, preserving the contact time and depth.
struct FSlide
{
    // The reachable slice of a two-link arm is a disk with a hole at the
    // shoulder. Use the tangent to the inner circle nearest the filmed
    // wrist, preserving the elbow's bend direction through short reaches.
    struct FArm
    {
        V Offset,Axis;
        float Outer,Spare;
    };
    FArm Pair[2];
    V Normal,Ahead;
    float Collar,Floor,Limit=41.f;

    FSlide(V Wall,V Facing,float Front,float Height)
        :Normal(Wall),Ahead(Facing),Collar(FMath::Max(0.f,Front)),Floor(Height){}

    V InPlane(V A) const {return A-Normal*(Normal|A);}

    void Arm(int Index,V Upper,V Lower)
    {
        auto& A=Pair[Index];
        const float X=Upper.Size(),Y=Lower.Size();
        const V Line=Upper+Lower;
        const float Length=Line.Size();
        // Limit how far the correction may unfold a filmed elbow. Near
        // a straight arm even a small positional correction translates
        // to a large angular excursion. Work in joint space first.
        const float Total=X*X+Y*Y;
        const float Cross=2.f*X*Y;
        const float Bend=FMath::Acos(FMath::Clamp((Length*Length-Total)/FMath::Max(.0001f,Cross),-1.f,1.f));
        auto Radius=[&](float Angle)
        {
            return FMath::Sqrt(FMath::Max(0.f,Total+Cross*FMath::Cos(Angle)));
        };
        const float Max=FMath::Max(Length,FMath::Min(.981f*(X+Y),Radius(FMath::Max(0.f,Bend-.98f))));
        const float Min=FMath::Min(Length,FMath::Max3(.44f*(X+Y),FMath::Abs(X-Y)+.85f,
            Radius(FMath::Min(PI,Bend+.84f))));
        A.Offset=InPlane(Line);
        A.Axis=Line.GetSafeNormal();
        A.Spare=Length-Min;
        A.Outer=FMath::Sqrt(FMath::Max(A.Offset.SizeSquared(),Max*Max-FMath::Square(Line|Normal)));
        Limit=FMath::Min(Limit,.46f*(X+Y));
    }

    // Rotation about the wall normal keeps both the centre depth and the
    // bell's projected thickness unchanged. A turn about the midpoint of
    // the two filmed wrists gives equal and opposite wrist displacements.
    // Find the common translation that makes both arms reachable again.
    bool Swivel(V Target,V Offset,float Room,V& Result) const
    {
        V D=InPlane(Target).GetClampedToMaxSize(Limit);
        auto Trim=[&](V Axis,float Spare)
        {
            const V Tangent=InPlane(Axis);
            const float Lack=-Spare-(D|Tangent);
            if(Lack>0.f)D+=Tangent*(Lack/FMath::Max(1.e-6f,Tangent.SizeSquared()));
        };
        for(int Pass=0;Pass<14;++Pass)
        {
            const V Was=D;
            for(int K=0;K<2;++K)
            {
                const auto& A=Pair[K];
                const V Move=K?-Offset:Offset;
                const V Center=A.Offset+Move;
                const V Reach=Center+D;
                if(Reach.SizeSquared()>A.Outer*A.Outer)D=Reach.GetClampedToMaxSize(A.Outer)-Center;
                Trim(A.Axis,A.Spare+(A.Axis|Move));
            }
            Trim(Ahead,Collar);
            Trim(V::UpVector,Room);
            D=D.GetClampedToMaxSize(Limit);
            if((D-Was).SizeSquared()<.00000036f)break;
        }
        for(int K=0;K<2;++K)
        {
            const auto& A=Pair[K];
            const V Travel=D+(K?-Offset:Offset);
            if((A.Offset+Travel).SizeSquared()>FMath::Square(A.Outer+.002f) ||
               (A.Axis|Travel)<-A.Spare-.008f)return false;
        }
        if((D|Ahead)<-Collar-.02f || D.Z<-Room-.01f)return false;
        Result=InPlane(D);
        return true;
    }

    // Orthogonal projections let a wrist slide round the rim of its reach
    // instead of pulling both hands sharply backwards at a grazing angle.
    V Solve(V Target) const
    {
        V D=InPlane(Target).GetClampedToMaxSize(Limit);
        auto Trim=[&](V Axis,float Spare)
        {
            const float Penetration=-Spare-(Axis|D);
            if(Penetration>0.f)
            {
                const V Tangent=InPlane(Axis);
                D+=Tangent*(Penetration/FMath::Max(1.e-6f,Tangent.SizeSquared()));
            }
        };
        for(int Pass=0;Pass<8;++Pass)
        {
            V Before=D;
            for(const auto& A:Pair)
            {
                const V Line=A.Offset+D;
                if(Line.SizeSquared()>A.Outer*A.Outer)
                    D=Line.GetClampedToMaxSize(A.Outer)-A.Offset;
                Trim(A.Axis,A.Spare);
            }
            Trim(Ahead,Collar);
            Trim(V::UpVector,Floor);
            if((D-Before).SizeSquared()<.00001f)break;
        }
        // Two nearly opposed arms can converge slowly. The recorded
        // pose is always feasible, so contract the last residual towards
        // it and keep the exact grip on both sides of the shaft.
        float Share=1.f;
        for(const auto& A:Pair)
        {
            if((A.Offset+D).SizeSquared()>FMath::Square(A.Outer+.002f))
            {
                const float B=A.Offset|D;
                const float C=FMath::Max(0.f,A.Outer*A.Outer-A.Offset.SizeSquared());
                const float Z=FMath::Max(1.e-7f,D.SizeSquared());
                Share=FMath::Min(Share,(FMath::Sqrt(B*B+C*Z)-B)/Z);
            }
            const float Signed=A.Axis|D;
            if(Signed<-A.Spare-.001f)Share=FMath::Min(Share,-A.Spare/Signed);
        }
        return D*Share;
    }
};
}
