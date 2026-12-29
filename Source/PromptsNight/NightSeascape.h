#pragma once
#include "ReefGeometry.h"
namespace ShoalArt
{
    void Islands(USceneComponent* Root,bool Harbor);
    struct FPort
    {
        Reef::FReefMesh Shell,Ribbon;
        void Skiff(Reef::V Base,double Angle,double Scale,uint32 Hue);
        void Light(Reef::V Base,double Scale=1.);
        void Wick(Reef::V At,double Radius,uint32 Hue=0xff6b29,int Sides=12);
        void Render(USceneComponent* Root);
    };
    void Ocean(Reef::FReefMesh& Surface,float Level);
    /** Ocean and sky share the same longitude. Turn is in revolutions. */
    void Horizon(USceneComponent* Parent, bool Bay=false,float Turn=0.f,float Level=-2.f,float Exposure=1.f,
                 Reef::FReefMesh* Surveyed=nullptr);
}
