#pragma once

#include "PaddleVisuals.h"

// Finishes are selected per color batch by each venue, never by a global
// color substitution. Crowds, emissive trim and untreated batches stay separate.
namespace PaddleScenery
{
    enum class EFinish : uint8
    {
        // Stable profile values for M_Scenery in PaddleScenerySurfaces.inl.
        Plain=0, Wood=1, Stone=2, Plaster=3, Paper=4, Canvas=5, Velvet=6,
        Enamel=7, Alloy=8, Foliage=9, Gouache=10, Rubber=11, Meadow=12,
        Slate=13, Meter=14, Brass=15
    };

    UMaterialInterface* WhaleMaterial();
    UMaterialInterface* ClubGlassMaterial();
    UMaterialInterface* MotorNetMaterial();
    UMaterialInterface* ClubBankMaterial();
    UProceduralMeshComponent* Add(AActor& Owner, const PaddleVisuals::FMesh& Mesh,
        UMaterialInterface* Base, FLinearColor Color, EFinish Finish,
        PaddleVisuals::EMeshRole Role = PaddleVisuals::EMeshRole::Visual);
}
