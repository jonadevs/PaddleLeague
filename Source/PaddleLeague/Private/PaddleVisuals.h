#pragma once

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace PaddleVisuals
{
    struct FMesh
    {
        TArray<FVector> Vertices;
        TArray<int32> Triangles;
        TArray<FVector> Normals;

        void AddTriangle(const FVector& A, const FVector& B, const FVector& C)
        {
            const int32 First = Vertices.Num();
            const FVector Normal = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
            Vertices.Append({A, B, C});
            Normals.Append({Normal, Normal, Normal});
            Triangles.Append({First, First + 1, First + 2});
        }

        void AddFace(const FVector& A, const FVector& B, const FVector& C, const FVector& D)
        {
            const int32 First = Vertices.Num();
            const FVector Normal = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
            Vertices.Append({A, B, C, D});
            Normals.Append({Normal, Normal, Normal, Normal});
            Triangles.Append({First, First + 1, First + 2, First, First + 2, First + 3});
        }

        void WriteTo(UProceduralMeshComponent& Component, bool bCollision) const
        {
            // Unreal uses clockwise winding for the visible face of a procedural triangle.
            TArray<int32> Clockwise = Triangles;
            for (int32 Index = 0; Index < Clockwise.Num(); Index += 3)
            {
                Clockwise.Swap(Index + 1, Index + 2);
            }
            Component.CreateMeshSection_LinearColor(0, Vertices, Clockwise, Normals, {}, {}, {}, bCollision);
        }
    };

    inline UMaterialInterface* FindColorMaterial()
    {
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
            TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
        return Material.Object;
    }

    inline UMaterialInterface* FindGlowMaterial()
    {
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
            TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial"));
        return Material.Object;
    }

    // Lit translucent counterpart of the colour material: "Color" RGB is the base colour and alpha the opacity.
    inline UMaterialInterface* FindFadeMaterial()
    {
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
            TEXT("/Engine/EngineDebugMaterials/M_SimpleTranslucent.M_SimpleTranslucent"));
        return Material.Object;
    }

    inline void SetColor(UMeshComponent& Mesh, UMaterialInterface* Parent, const FLinearColor& Color)
    {
        if (UMaterialInstanceDynamic* Material = Mesh.CreateDynamicMaterialInstance(0, Parent))
        {
            Material->SetVectorParameterValue(TEXT("Color"), Color);
        }
    }

    inline UProceduralMeshComponent* AddMesh(AActor& Owner, const FMesh& Geometry, UMaterialInterface* Material,
        const FLinearColor& Color, bool bSolid = false)
    {
        UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(&Owner);
        Owner.AddInstanceComponent(Mesh);
        Mesh->SetupAttachment(Owner.GetRootComponent());
        Mesh->SetMobility(bSolid ? EComponentMobility::Static : EComponentMobility::Movable);
        Mesh->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(bSolid);
        Mesh->bUseComplexAsSimpleCollision = bSolid;
        Geometry.WriteTo(*Mesh, bSolid);
        SetColor(*Mesh, Material, Color);
        Mesh->RegisterComponent();
        return Mesh;
    }

    inline UStaticMeshComponent* AddDecoration(AActor& Owner, UStaticMesh* Shape, const FTransform& Transform,
        UMaterialInterface* Parent, const FLinearColor& Color, USceneComponent* Pivot = nullptr)
    {
        UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(&Owner);
        Owner.AddInstanceComponent(Mesh);
        Mesh->SetupAttachment(Pivot ? Pivot : Owner.GetRootComponent());
        Mesh->SetStaticMesh(Shape);
        Mesh->SetRelativeTransform(Transform);
        Mesh->SetCollisionProfileName(TEXT("NoCollision"));
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        SetColor(*Mesh, Parent, Color);
        Mesh->RegisterComponent();
        return Mesh;
    }
}
