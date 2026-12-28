#pragma once
#include "ReefGeometry.h"

/** The dune buggy, modelled for M_Enamel, which is the default of Render.
 *  Pure geometry in local centimetres. Nothing here touches the world, so it
 *  is safe to build on any thread and the same livery always gives the same
 *  mesh. UV0 carries roughness and metal, vertex alpha carries glow.
 *
 *  Every surface is a closed shell or faces its viewer, so a one-sided
 *  material is enough. Keep it off M_Lacquer: that brush grain is projected
 *  from world space and would swim across a moving car.
 *
 *  Livery follows the biome order of the island and is held to 0..7:
 *  0 Tea Terraces, 1 Snowcap Ridge, 2 Blossom Wood, 3 Maple Vale,
 *  4 Saffron Dunes, 5 Goldwind Downs, 6 Mirror Flats, 7 Moonlit Marsh. */
namespace NightMotorArt
{
    /** The shell and fittings, excluding movable parts. +X drives forward, +Y is right, +Z is up, and
     *  the origin is the ground under the middle of the wheelbase.
     *
     *  Hang four wheels at X +-122, Y +-87, Z 40. The arches leave each one room
     *  to steer 24 degrees either way. One driver sits with the hip at
     *  (-15,0,92), hands at (40,+-23,122) and heels on the boards at Z 41.6. */
    void Body(Reef::FReefMesh& Out,int Livery,int Seats=1);

    /** A second car for each seat count, drawn on the same chassis: a dirt track sprint
     *  car for one, a wide roadster for two and an expedition pickup for four. It stands
     *  in for Body and nothing else changes. The wheels, handwheel, upholstery and the
     *  one-seat roll bar are hung exactly as before, at the stations and axles of
     *  NightCabin, and the exhaust mouths are where the boost flame already leaves. */
    void SpecialBody(Reef::FReefMesh& Out,int Livery,int Seats=1);
    void Upholstery(Reef::FReefMesh& Bottom,Reef::FReefMesh& Back,int Livery);

    /** One wheel about its own centre, axle along Y, radius 40 and half width 15.
     *  Side is -1 for the left of the car and +1 for the right. The dished face
     *  looks outward and the tread is handed, so give each side its own mesh.
     *  It rolls forward as the top moves toward +X, which is falling pitch. */
    void Wheel(Reef::FReefMesh& Out,int Livery,int Side,bool Distant=false);
    void Rollbar(Reef::FReefMesh& Out,int Livery);
    void Handwheel(Reef::FReefMesh& Out,int Livery);
}
