#pragma once
#include "ReefGeometry.h"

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
}
