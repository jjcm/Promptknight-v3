#pragma once
#include "ReefGeometry.h"
#include "Containers/ArrayView.h"
#include "Templates/Function.h"

/** The Brasswing Limited, the island's elevated express, modelled for M_Enamel.
 *  Pure geometry in local centimetres: +X runs forward, +Y is right, +Z is up and
 *  Z 0 is the top of the rails. Nothing here touches the world, so every part is
 *  safe to build once on any thread and always comes out the same. UV0 carries
 *  roughness and metal, vertex alpha carries glow.
 *
 *  Every surface is a closed shell or faces its viewer, so a one-sided material
 *  is enough. Nothing is glazed: the side windows are open, as collision treats
 *  them as wall and the eye should not be promised a way through glass. */
namespace NightExpressArt
{
    /** One car about its own middle, held inside X +-900, Y +-230. The deck is
     *  flat at Z 100 from end to end and the frame hangs to Z 24, arched clear
     *  of a bogie at X +-560. Cars couple at 1860 between centres.
     *
     *  0 Locomotive. A closed body over X +-820, Y +-220 with a flat top at
     *    Z 450. The front corners are rounded 64 in plan. Stepped piers stand
     *    on both end ledges and a stepped pilot hangs under the nose.
     *  1 Sleeper and 3 observation lounge. Roof slab Z 420..450 over X +-820.
     *    Both ends and a door on each side at X +-180 are open to the full
     *    height. Furniture keeps within 45 of the walls, Y beyond +-165.
     *  2 Flat. Two lashed stacks at X +-580, Y -35 with level tops at Z 275. */
    void Coach(Reef::FReefMesh& M,int Index);

    /** A viaduct pier about its own axis, from the footing at Z 0 to a bearing
     *  plate at Z Height that is 470 across the line. Arched haunches reach
     *  300 along the line under the girder. Under a thousand triangles. It is
     *  drawn for 440 and taller, and anything shorter is built at 440. */
    void Pylon(Reef::FReefMesh& M,double Height);

    /** One whole bogie about its pivot: two axles at X +-88, wheels of radius 34
     *  on rails at Y +-138 with their treads on Z 0, and nothing above Z 75.
     *  Hang two under every car at X +-560. Wheels are part of the mesh and do
     *  not turn, so their faces are kept round and even. */
    void RunningGear(Reef::FReefMesh& M);

    /** The weather at one pier. Nothing here looks it up, so whoever knows the
     *  island has to say. Bearings are in radians in the frame of the pier, from
     *  +X towards +Y. */
    struct FWinter
    {
        double Cold=1.;     // from 0 at the edge of the snow country to 1 well inside it
        double Gale=0.;     // where the wind blows to
        double Noon=0.;     // where the sun stands
        double Reach=300.;  // how far from the axis snow may lie on the ground, at least 265
        FVector Place=FVector::ZeroVector;  // the foot of the pier on the island
        double Yaw=0.;      // and the bearing of its +X there
        FLinearColor Soil=FLinearColor::White;  // what the ground about it is painted with
        int Pier=0;         // counted along the line. It picks one of six forms
    };

    /** Bedrock, snow and ice about the foot of a pier, and what drips from its
     *  head. Same frame and Height as Pylon, which has to be there as well.
     *
     *  Ground gives the level of the land at X, Y in that frame. The rock stands
     *  in the box X +-84, Y +-102 that stops a fighter. It is about 150 to 600
     *  high and takes up little more than a third of the pier, and there is none
     *  at all under one too short for it. Beds, snow and ice reach at most 30
     *  past that box. Beyond them there are only drifts and slabs, up to knee
     *  height against the rock and up to a step elsewhere. About 4500 triangles. */
    void Footing(Reef::FReefMesh& M,double Height,const FWinter& Winter,TFunctionRef<double(double,double)> Ground);

    /** Where two lengths of the girder meet. */
    struct FJoint
    {
        FVector At=FVector::ZeroVector;     // between the rails and level with their tops
        FVector Side=FVector::RightVector;  // across to the right, long enough to reach the mitre
        FVector Up=FVector::UpVector;
        double Mile=0.;     // cm along the line
        double Cold=0.;     // as in FWinter, and 0 wherever people sweep
        double Lee=0.;      // how squarely the wind blows to the right, from -1 to 1
        double Sun=0.;      // how squarely the right side faces the sun
        int Node=0;         // which joint it is. Chance goes by this and by Mile
        bool Pier=false;    // a pier may stand under it
    };

    /** Snow on the deck and ice on the girder, from the second joint to the last
     *  but one. The two lengths outside those are only there to light the seams,
     *  so that sectors which are drawn apart meet without one.
     *
     *  It fills in what a fighter already stands on beside the rails. Nothing is
     *  higher than Z 5 there or Z -6 between the rails, so every train passes
     *  over it. About 450 triangles to a length. */
    void Snowline(Reef::FReefMesh& M,TConstArrayView<FJoint> Line);
}
