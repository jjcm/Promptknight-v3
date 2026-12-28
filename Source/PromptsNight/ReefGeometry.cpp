#include "ReefGeometry.h"
#include "Materials/MaterialInterface.h"

namespace Reef
{
UMaterialInterface* Material(const TCHAR* Key)
{
    return LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/Reef/M_%s.M_%s"),Key,Key));
}

void FReefMesh::Box(V At,V Half,FPaint Style,FQuat R)
{
    const V Axes[]={R.GetAxisX()*Half.X,R.GetAxisY()*Half.Y,R.GetAxisZ()*Half.Z};
    for(int Face=0;Face<3;++Face)
    {
        V A=Axes[Face],B=Axes[(Face+1)%3],D=Axes[(Face+2)%3];
        Quad(At+A-B-D,At+A+B-D,At+A+B+D,At+A-B+D,Style);
        Quad(At-A+B-D,At-A-B-D,At-A-B+D,At-A+B+D,Style);
    }
}

void FReefMesh::Lathe(V At,double Lo,double Hi,double R0,double R1,FPaint Paint,int Steps,
                      double Start,double End,FQuat Rotation)
{
    V Z=Rotation.GetAxisZ();
    int K=P.Num();
    for(int J=0;J<=Steps;++J)
    {
        double A=FMath::Lerp(Start,End,double(J)/Steps);
        V D=Rotation.RotateVector(V(cos(A),sin(A),0));
        V Normal=(D*(Hi-Lo)+Z*(R0-R1)).GetSafeNormal();
        Vertex(At+D*R0+Z*Lo,Normal,Paint);
        Vertex(At+D*R1+Z*Hi,Normal,Paint);
        if(J)
        {
            int K0=K+(J-1)*2;
            if(R0>0)Tri(K0,K0+3,K0+2);
            if(R1>0)Tri(K0,K0+1,K0+3);
        }
    }
}

void FReefMesh::Drum(V At,double Radius,double Depth,FPaint Paint,int Steps,FQuat Rotation)
{
    double H=Depth*.5;
    Lathe(At,-H,-H,0,Radius,Paint,Steps,0,2*PI,Rotation);
    Lathe(At,-H,H,Radius,Radius,Paint,Steps,0,2*PI,Rotation);
    Lathe(At,H,H,Radius,0,Paint,Steps,0,2*PI,Rotation);
}

void FReefMesh::Rod(V A,V B,double Radius,FPaint Paint,int Steps)
{
    if(A.Equals(B,.0001))return;
    Drum((A+B)*.5,Radius,(B-A).Size(),Paint,Steps,FQuat::FindBetweenNormals(V::UpVector,(B-A).GetSafeNormal()));
}

void FReefMesh::Hoop(V At,double Radius,double Gauge,FPaint Paint,int Steps,int Cross,
                      FQuat Rotation,double From,double To)
{
    int K=P.Num();
    V Up=Rotation.GetAxisZ();
    for(int J=0;J<=Steps;J++)
    {
        double A=FMath::Lerp(From,To,double(J)/Steps);
        V D=Rotation.RotateVector(V(cos(A),sin(A),0));
        for(int I0=0;I0<Cross;++I0)
        {
            double Angle=I0*UE_DOUBLE_TWO_PI/Cross;
            V Normal=D*cos(Angle)+Up*sin(Angle);
            Vertex(At+D*Radius+Normal*Gauge,Normal,Paint);
            if(J)
            {
                int A0=K+(J-1)*Cross+I0,B0=K+(J-1)*Cross+(I0+1)%Cross;
                Tri(A0,B0+Cross,A0+Cross);Tri(A0,B0,B0+Cross);
            }
        }
    }
}

void FReefMesh::Globe(V At,V Size,FPaint Paint,int Steps,FQuat R)
{
    const int Lat=Steps/2;
    int K=P.Num();
    for(int Row=0;Row<=Lat;++Row)
    {
        double B=PI*(double(Row)/Lat-.5);
        for(int J=0;J<Steps;++J)
        {
            double A=2*PI*J/Steps;
            V D(cos(A)*cos(B),sin(A)*cos(B),sin(B));
            Vertex(At+R.RotateVector(Size*D),R.RotateVector((D/Size).GetSafeNormal()),Paint);
            if(Row)
            {
                int K0=K+(Row-1)*Steps+J;
                int K1=K+(Row-1)*Steps+(J+1)%Steps;
                if(Row>1)Tri(K0,K1+Steps,K1);
                if(Row<Lat)Tri(K0,K0+Steps,K1+Steps);
            }
        }
    }
}

void FReefMesh::Section(UProceduralMeshComponent* Cmp,int Index,const TCHAR* Key) const
{
    if(P.IsEmpty())return;
    Cmp->CreateMeshSection_LinearColor(Index,P,I,N,UV,Colors,{},false,false);
    Cmp->SetMaterial(Index,Material(Key));
}

UProceduralMeshComponent* FReefMesh::Render(USceneComponent* Root,const TCHAR* Key,bool Shadow) const
{
    auto* Surface=Make<UProceduralMeshComponent>(Root);
    Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Surface->SetGenerateOverlapEvents(false);
    Surface->SetCastShadow(Shadow);
    Section(Surface,0,Key);
    return Surface;
}
}
