#pragma once
#include "ReefGeometry.h"

namespace ShoalArt
{
    /** Tidebreaker, the demolition maul, articulated for M_Lacquer.
     *  Pure geometry in local centimetres, safe to build on any thread.
     *
     *  Origin is the centre of the main hand, +Z the haft and +X the blow.
     *  The butt ends at -13 and the head is centred on 65. The wrapped grip
     *  keeps a 2.4 radius from -11 to 33 with nothing raised across it, so
     *  both hands can slide. Head bounds are X -21..21, Y -12.4..12.4 and
     *  Z 53.1..77.9. The two flanks mirror about the plane of the swing.
     *
     *  The three sections have 9,410 triangles together. Accent is the wearer's 0xRRGGBB. It
     *  tints the pearls, the strike ring and the butt. Zero is sea glass. */
    // The collar, sliding brass tube and head are separate render parts.
    // Shaft runs from z=0 to z=18, between collar and head. Only this
    // middle tube may change length. The grip never moves in the hands.
    void Tidebreaker(Reef::FReefMesh& Out,uint32 Accent,Reef::FReefMesh& Grip,Reef::FReefMesh& Shaft);
}
