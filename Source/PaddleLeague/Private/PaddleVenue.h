#pragma once

#include "PaddleSceneryFinish.h"

// Local geometry in court coordinates. +X faces the orange goal, -Y the gallery.
// Accumulate by finish so a leaf, railing or spectator never needs its own component.
namespace PaddleVenue
{
    using Finish = PaddleScenery::EFinish;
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
        TMap<C, Finish> Finishes;
        void Box(V Center, V Size, C Color, FRotator Rotation = FRotator::ZeroRotator)
        {
            auto& Mesh = Parts.FindOrAdd(Color);
            const int32 First = Mesh.Vertices.Num();
            Mesh.AddBox(Center,Rotation.Quaternion(),Size*.5);
            if (Finishes.FindRef(Color)==Finish::Wood)
            {
                // Grain follows the longest axis even on sloping roof trusses.
                const int32 Long = Size.X>Size.Y ? (Size.X>Size.Z ? 0 : 2) : (Size.Y>Size.Z ? 1 : 2);
                for (int32 I=First; I<Mesh.Vertices.Num(); ++I)
                {
                    const V P = Rotation.UnrotateVector(Mesh.Vertices[I]-Center);
                    const int32 N = ((I-First)/8);
                    const int32 U = N==Long ? (N+1)%3 : Long;
                    Mesh.UV0.Emplace(P[U]+Center.X+Center.Y,P[3-N-U]+Center.Z);
                }
            }
        }
        void Beam(V A, V B, double W, C Color, double H = 0)
        {
            Box((A+B)*.5,{(B-A).Size()+1.,W,H>0 ? H : W},Color,(B-A).Rotation());
        }
        void Lathe(V A, V B, double R0, double R1, C Color, int Sides=16, bool Caps=true);
        void Round(V Center, V Radius, C Color, int Sides=8);
        void Ball(V Center, double R, C Color) { Round(Center,V(R),Color); }
    };

    struct FDish : FShapes
    {
        V Hub, Axis;
        FShapes Beacon;
    };

    struct FScene : FShapes
    {
        FShapes People, Lights, Unshadowed, Flames;
        TArray<FDish> Dishes;
        void Coat(Finish Kind, std::initializer_list<C> Colors)
        {
            for (C Color : Colors)
            {
                Finishes.Add(Color,Kind);
                Unshadowed.Finishes.Add(Color,Kind);
            }
        }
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
