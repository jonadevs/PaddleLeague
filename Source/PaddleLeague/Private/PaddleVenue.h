#pragma once

#include "PaddleVisuals.h"

// Local geometry in court coordinates. +X faces the orange goal, -Y the gallery.
// Accumulate by finish so a leaf, railing or spectator never needs its own component.
namespace PaddleVenue
{
    using V = FVector;
    using C = FColor;
    using FBatch = TMap<C, PaddleVisuals::FMesh>;
    const V X(1,0,0), Y(0,1,0), Z(0,0,1);
    const C Linen(244,228,190), Iron(46,57,58), Walnut(105,60,37), Oak(185,126,69),
        Brass(184,130,53), Clay(177,77,49), Pine(34,83,60), Leaf(80,125,52), Lime(142,168,65),
        Red(183,54,51), Sea(52,106,121), Navy(47,60,89);
    inline V Radial(double A) { return {FMath::Cos(A),FMath::Sin(A),0}; }

    struct FShapes
    {
        FBatch Parts;
        void Box(V Center, V Size, C Color, FRotator Rotation = FRotator::ZeroRotator)
        {
            Parts.FindOrAdd(Color).AddBox(Center,Rotation.Quaternion(),Size*.5);
        }
        void Beam(V A, V B, double W, C Color, double H = 0)
        {
            Box((A+B)*.5,{(B-A).Size()+1.,W,H>0 ? H : W},Color,(B-A).Rotation());
        }
        void Lathe(V A, V B, double R0, double R1, C Color, int Sides=16, bool Caps=true);
        void Round(V Center, V Radius, C Color, int Sides=8);
        void Ball(V Center, double R, C Color) { Round(Center,V(R),Color); }
    };

    struct FScene : FShapes
    {
        FShapes People, Lights, Unshadowed, Flames;
        FRandomStream Random{4421};
        double Jitter(double Range) { return Random.FRandRange(-Range,Range); }
        void Watch(V Seat, V Facing, double Scale=1., bool Standing=false);
        void Rail(V A, V B, double Height, C Color, int Posts);
        void Plant(V Base, double H, bool Palm=false);
        void Pot(V Base, double R, bool Flowers=false);

        void Cove();
        void Glasshouse();
        void PocketLeague();
        void Hall(bool SortingOffice);
        void Soundcheck();
        void BlueHour();
        void Kiln();
        void PaperValley();
        void NightMail();
        void Totality();
    };
}
