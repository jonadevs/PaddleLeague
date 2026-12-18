#pragma once

#include "ProceduralMeshComponent.h"
#include "PaddleCollisionMesh.generated.h"

// Large procedural triangle meshes share a physics cache entry unless their
// collision provider supplies an ID. Different courts can have equal bounds.
UCLASS(Transient)
class UPaddleCollisionMesh final : public UProceduralMeshComponent
{
    GENERATED_BODY()

public:
    virtual void GetMeshId(FString& OutMeshId) override;
};
