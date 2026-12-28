#pragma once
#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"

namespace Reef
{
    using V=FVector;
    using C=FLinearColor;
    inline C Dye(uint32 Hex,float A=1.f)
    {
        C Value=C::FromSRGBColor(FColor(Hex>>16,(Hex>>8)&255,Hex&255));
        Value.A=A;
        return Value;
    }

    template<class T>
    T* Make(USceneComponent* Root)
    {
        T* Cmp=NewObject<T>(Root->GetOwner(),NAME_None,RF_Transient);
        Cmp->SetupAttachment(Root);
        Cmp->SetMobility(EComponentMobility::Movable);
        Cmp->SetCanEverAffectNavigation(false);
        Cmp->RegisterComponent();
        return Cmp;
    }
    struct FPaint
    {
        C Color;
        float Rough,Metal;
        FPaint(C Dye,float R=.65f,float M=0):Color(Dye),Rough(R),Metal(M){}
        FPaint(uint32 Hex,float R=.65f,float M=0,float Glow=0):Color(Dye(Hex,Glow*.25f)),Rough(R),Metal(M){}
    };

    /** Bedrock that its builder has unwrapped by hand, one piece of it. At is the place of
        every vertex from First on, in cm along the surface and up it, and Way is where along
        runs in the world there. Up is the normal crossed with Way. */
    struct FWrap
    {
        int First=0;
        TArray<FVector2D> At;
        TArray<V> Way;
    };

    /** Batched surfaces use clockwise triangle winding. UV0 carries roughness and metal. */
    struct FReefMesh
    {
        TArray<V> P,N;
        TArray<C> Colors;
        TArray<FVector2D> UV;
        TArray<int> I;
        // Nearly always empty. Each piece is told once, in the order of its vertices, and the
        // engraver asks before it lays stone of its own. Nothing else reads this.
        TArray<FWrap> Wraps;
        const FWrap* Wrapped(int First,int Count) const
        {
            int Low=0,High=Wraps.Num();
            while(Low<High)
            {
                const int Mid=(Low+High)/2;
                if(Wraps[Mid].First<First)Low=Mid+1;
                else High=Mid;
            }
            if(Low==Wraps.Num() || Wraps[Low].First!=First)return nullptr;
            return Wraps[Low].At.Num()==Count && Wraps[Low].Way.Num()==Count?&Wraps[Low]:nullptr;
        }

        void Vertex(V At,V Normal,FPaint Style)
        {
            P.Add(At); N.Add(Normal); Colors.Add(Style.Color); UV.Emplace(Style.Rough,Style.Metal);
        }
        void Tri(int A,int B,int D)
        {
            I.Add(A); I.Add(B); I.Add(D);
        }
        void Quad(V A,V B,V D,V E,FPaint Style)
        {
            V Normal=((B-A)^(D-A)).GetSafeNormal();
            int K=P.Num();
            Vertex(A,Normal,Style);Vertex(B,Normal,Style);Vertex(D,Normal,Style);Vertex(E,Normal,Style);
            Tri(K,K+2,K+1);Tri(K,K+3,K+2);
        }
        void Box(V At,V Half,FPaint Style,FQuat R=FQuat::Identity);
        void Lathe(V At,double Lo,double Hi,double R0,double R1,FPaint Paint,int Steps=64,
                   double Start=0,double End=2*PI,FQuat Rotation=FQuat::Identity);
        void Drum(V At,double Radius,double Depth,FPaint Paint,int Steps=64,FQuat Rotation=FQuat::Identity);
        void Rod(V A,V B,double Radius,FPaint Paint,int Steps=8);
        void Hoop(V At,double Radius,double Gauge,FPaint Paint,int Steps=48,int Cross=7,
                  FQuat Rotation=FQuat::Identity,double From=0,double To=2*PI);
        void Globe(V At,V Size,FPaint Paint,int Steps=16,FQuat R=FQuat::Identity);
        UProceduralMeshComponent* Render(USceneComponent* Root,const TCHAR* Material=TEXT("Enamel"),bool Shadow=true) const;
        void Section(UProceduralMeshComponent* Cmp,int Index,const TCHAR* Material) const;
    };
    UMaterialInterface* Material(const TCHAR* Key);
}
