#pragma once

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PaddleCollisionMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace PaddleVisuals
{
    struct FMesh
    {
        TArray<FVector> Vertices;
        TArray<int32> Triangles;
        TArray<FVector> Normals;
        TArray<FVector2D> UV0, UV1, UV2;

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

        // A box of the given half sizes along the rotation's axes. Faces look outward. Without ends, the two faces
        // across the X axis are left out, for a long strand whose ends are buried in a post.
        void AddBox(const FVector& Center, const FQuat& Rotation, const FVector& Half, bool bEnds = true)
        {
            const FVector Axes[3] = {Rotation.GetAxisX(), Rotation.GetAxisY(), Rotation.GetAxisZ()};
            for (int32 Face = 0; Face < 3; ++Face)
            {
                if (Face == 0 && !bEnds) continue;
                const int32 Across = (Face + 1) % 3;
                const int32 Up = (Face + 2) % 3;
                for (const double Sign : {-1.0, 1.0})
                {
                    // Axes cycle X, Y, Z, so Across x Up points along Axes[Face] and the reverse faces the other way.
                    const FVector First = Sign > 0.0 ? Axes[Across] * Half[Across] : Axes[Up] * Half[Up];
                    const FVector Second = Sign > 0.0 ? Axes[Up] * Half[Up] : Axes[Across] * Half[Across];
                    const FVector Middle = Center + Axes[Face] * (Half[Face] * Sign);
                    AddFace(Middle - First - Second, Middle + First - Second, Middle + First + Second, Middle - First + Second);
                }
            }
        }

        void WriteTo(UProceduralMeshComponent& Component, bool bCollision, int32 Section = 0) const
        {
            // Unreal uses clockwise winding for the visible face of a procedural triangle.
            TArray<int32> Clockwise = Triangles;
            for (int32 Index = 0; Index < Clockwise.Num(); Index += 3)
            {
                Clockwise.Swap(Index + 1, Index + 2);
            }
            Component.CreateMeshSection_LinearColor(Section, Vertices, Clockwise, Normals, UV0, UV1, UV2, {}, {}, {}, bCollision);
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

    inline void SetColor(UMeshComponent& Mesh, UMaterialInterface* Parent, const FLinearColor& Color, int32 Slot = 0)
    {
        if (UMaterialInstanceDynamic* Material = Mesh.CreateDynamicMaterialInstance(Slot, Parent))
        {
            Material->SetVectorParameterValue(TEXT("Color"), Color);
        }
    }

    // How a procedural mesh takes part in the world.
    //  Visual: movable, no shadow, no collision and ignores every channel. Most art.
    //  Shaded: static and casts a shadow, but no collision and ignores every channel. The visible copy a style draws
    //          of a court collision mesh (banks, goal curves), so it renders exactly as the solid mesh once did.
    //  Solid:  static, casts a shadow and blocks all. Court collision only (APaddleArena).
    enum class EMeshRole : uint8 { Visual, Shaded, Solid };

    inline UProceduralMeshComponent* AddMesh(AActor& Owner, const FMesh& Geometry, UMaterialInterface* Material,
        const FLinearColor& Color, EMeshRole Role = EMeshRole::Visual, USceneComponent* Parent = nullptr)
    {
        const bool bSolid = Role == EMeshRole::Solid;
        const bool bShaded = Role != EMeshRole::Visual;
        UProceduralMeshComponent* Mesh = bSolid ? NewObject<UPaddleCollisionMesh>(&Owner) : NewObject<UProceduralMeshComponent>(&Owner);
        Owner.AddInstanceComponent(Mesh);
        Mesh->SetupAttachment(Parent ? Parent : Owner.GetRootComponent());
        Mesh->SetMobility(bShaded ? EComponentMobility::Static : EComponentMobility::Movable);
        Mesh->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
        if (!bSolid) Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(bShaded);
        Mesh->bUseComplexAsSimpleCollision = bSolid;
        Geometry.WriteTo(*Mesh, bSolid);
        SetColor(*Mesh, Material, Color);
        Mesh->RegisterComponent();
        return Mesh;
    }

    inline UProceduralMeshComponent* AddMesh(AActor& Owner, const FMesh& Geometry, UMaterialInterface* Material,
        const FLinearColor& Color, bool bSolid)
    {
        return AddMesh(Owner, Geometry, Material, Color, bSolid ? EMeshRole::Solid : EMeshRole::Visual);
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
        Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        SetColor(*Mesh, Parent, Color);
        Mesh->RegisterComponent();
        return Mesh;
    }
}
