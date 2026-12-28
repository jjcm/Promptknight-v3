#pragma once
#include "ReefGeometry.h"

// Authored trees and giant flora for the eight painted regions of the Shoals.
// Pure geometry: no UObjects, assets, world queries or shared state, so any
// thread may call these. The same arguments always append the same triangles.
//
// Each plant stands on the origin with 40 cm of root below ground. The trunk
// follows a 31 x 31 x 194 cm half extent proxy centred at Z=125. Nothing but
// trunk, or a slim root flare, hangs lower than 275 cm. Use the materials that
// Tools/Art/wildwood.py makes for each species: vertex alpha is glow and UV0 is
// roughness and metal, as in M_Lacquer, and FWildMesh adds three more channels.
namespace ShoalArt
{
    // Which map a surface wears. Every species brings its own bark, mass and
    // blade. Tools/Art/wildwood.py reads the same numbers.
    enum class ECoat : uint8
    {
        Plain,     // paint with a trace of brushwork
        Bark,      // tiles around a stem in whole turns
        Mass,      // a crowd of leaves, needles, flowers or facets, seen as one
        Blade,     // a single leaf, -1 to 1 across it and 0 to 1 from heel to tip
        Split      // fresh wood: the grain of the bark, drawn out
    };

    struct FWildMesh : Reef::FReefMesh
    {
        TArray<FVector2D> Chart;     // UV1, the place on the map
        TArray<FVector2D> Key;       // UV2, coat and beat, then how far a leaf flutters
        TArray<FVector2D> Give;      // UV3, sway of the whole tree, swing of this limb

        // The whole part of Key.X is the coat. The rest is the beat of one leaf
        // in the breeze, held clear of both ends so it survives interpolation.
        int Put(const FVector& At,const FVector& Normal,const Reef::FPaint& Paint,ECoat Coat,
                const FVector2D& Map,double Beat=0.,double Flutter=0.)
        {
            Vertex(At,Normal,Paint);
            Chart.Add(Map);
            Key.Emplace(double(Coat)+.1+.8*Beat,Flutter);
            return P.Num()-1;
        }
    };

    // Regions run in ENightRegion order. Zero for anything else.
    int WildCount(int Region);
    void WildTree(FWildMesh& M,int Region,int Variant);
    // The same plant from the same bones in fewer than 125 triangles.
    void WildTreeFar(FWildMesh& M,int Region,int Variant);

    // What the near tree is made of, for taking it apart: every stem and limb
    // with its girth and bark, and a fair share of the leaves with their colours.
    struct FWildPole
    {
        struct FRing
        {
            FVector At;
            double R;
        };
        TArray<FRing,TInlineAllocator<14>> Rings;     // from the foot to the tip
        FLinearColor Dark,Light;
        ECoat Coat=ECoat::Bark;                       // or Mass, for the facets of a crystal
        int Turns=0;                                  // repeats of its map around it, 0 to go by girth
        double Rough=.87;
    };
    struct FWildLeaf
    {
        FVector Heel,Run,Sky;        // Run reaches from the heel to the tip
        double Wide;
        FLinearColor Root,Tip;
        ECoat Coat;
    };
    struct FWildMass
    {
        FVector At,Size;             // half extents, about axes of its own
        FQuat Turn;
        FLinearColor Shade,Lit;
    };
    struct FWildBones
    {
        TArray<FWildPole> Poles;
        TArray<FWildLeaf> Leaves;    // at most 260, from all over the crown
        TArray<FWildMass> Masses;    // the billows of its foliage, broadest first
        FLinearColor Heart=FLinearColor::White;       // the wood under the bark
        FVector Middle=FVector(0,0,600);              // of the crown
    };
    void WildBones(FWildBones& Out,int Region,int Variant);
}
