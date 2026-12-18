#pragma once

#include "CoreMinimal.h"
#include "PaddleSightFade.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;

// Local see-through for court visuals: keeps the pitch visible when the camera passes behind a wall or above
// the ceiling (TODO.md item 8).
//
// Visual-only geometry is grouped into small patches. Every frame the local player's camera reports its eye
// and what it must show (the car and the ball, see APaddlePlayerController::UpdateCameraManager). A patch whose
// box reaches into the sight cone from the eye to one of them fades out quickly. Once it is clear it fades back
// slowly. Everything off the sight lines (the far wall, the overhead) stays opaque, and nothing fades at a
// distance, so there is no panel cut and no shimmer.
//
// How a part fades. The engine colour materials are opaque, so a part in mid-fade swaps each material slot to
// the engine's lit translucent material (/Engine/EngineDebugMaterials/M_SimpleTranslucent, opacity from the
// alpha of its "Color" parameter) carrying the part's own colour. A fully faded part is left out of the view
// through the player controller's hidden-component list (AddHidden), and a fully opaque part gets its original
// material back. The state is shared by every view of the world. The game has one local player.
//
// Collision never changes. Register only visual-only components (NoCollision) whose material slots have a
// vector parameter "Color" (PaddleVisuals::SetColor). Keep each solid shape as its own hidden collision
// component, so physics probes, the ball marker and camera sweeps never meet a fading part.
//
// Adding new art, e.g. the cable enclosure:
//     FPaddleSightFade& Fade = Style->GetSightFade();   // the active APaddleCourtStyle owns the fade
//     const int32 Patch = Fade.AddPatch(FTransform(WallRotation, WallOrigin)); // orients the patch box
//     Fade.AddPart(Patch, CableMesh);    // after RegisterComponent; grows the patch box to cover the part
// Keep patches small (2 to 10 m across) and put parts that sit together in one patch, so a support and the
// cables on it fade together. APaddleCourtStyle splits its boxes into wall, goal and ceiling patches with a grid
// (APaddleCourtStyle::FFadeGrid); new boxes added through APaddleCourtStyle::AddBox while a grid is active join it.
USTRUCT()
struct FPaddleFadePart
{
    GENERATED_BODY()

    UPROPERTY()
    TObjectPtr<UMeshComponent> Mesh;

    // Clear panels keep their shared material and use primitive data slot 0 for the fade.
    bool bPanel = false;

    // The part's own materials and their translucent copies, one per material slot.
    UPROPERTY()
    TArray<TObjectPtr<UMaterialInterface>> Opaque;

    UPROPERTY()
    TArray<TObjectPtr<UMaterialInstanceDynamic>> Faded;

    TArray<FLinearColor> Colors;
};

USTRUCT()
struct FPaddleSightFade
{
    GENERATED_BODY()

    // Something the camera must see: a cone runs from the eye to a disc of Radius, StopShort before Center.
    struct FTarget
    {
        FVector Center = FVector::ZeroVector;
        double Radius = 0.0;
        double StopShort = 0.0;
    };

    // Radius of the cone at the eye, about the near edge of the view.
    static constexpr double EyeRadius = 25.0;
    // Opacity follows the cone's clearance across this band (cm), then eases over time.
    static constexpr double Band = 60.0;
    // Opacity per second: out quickly, back gradually.
    static constexpr double FadeOutRate = 7.0;
    static constexpr double FadeInRate = 1.6;
    // Below this a part leaves the view. At 1 it returns to its own opaque material.
    static constexpr double HiddenBelow = 0.03;
    // The camera's motion is followed this far ahead (seconds, and at most MaxLead cm).
    static constexpr double LeadSeconds = 0.15;
    static constexpr double MaxLead = 300.0;

    void SetFadeMaterial(UMaterialInterface* Translucent) { FadeMaterial = Translucent; }
    UMaterialInterface* GetFadeMaterial() const { return FadeMaterial; }

    // A new empty patch whose box is aligned with Frame (rotation and origin; scale is ignored).
    int32 AddPatch(const FTransform& Frame);
    // Registers a registered visual-only component with a patch and grows the patch box to its bounds.
    void AddPart(int32 Patch, UMeshComponent* Part, bool bPanel = false);

    // Move every patch toward the opacity its clearance asks for. Call once per frame after the camera.
    void Update(const FVector& Eye, TConstArrayView<FTarget> Targets, double DeltaSeconds);
    // Return every part to opaque at once, e.g. on a camera cut.
    void Restore();
    // Fully faded parts for this view.
    void AddHidden(TSet<FPrimitiveComponentId>& Hidden) const;

    int32 NumPatches() const { return Patches.Num(); }
    int32 NumParts() const { return Parts.Num(); }
    double GetOpacity(int32 Patch) const { return Patches[Patch].Opacity; }
    const FTransform& GetPatchFrame(int32 Patch) const { return Patches[Patch].Frame; }
    const FBox& GetPatchBox(int32 Patch) const { return Patches[Patch].Box; }
    void GetPatchParts(int32 Patch, TArray<UMeshComponent*>& Out) const;

    // Smallest gap between a box and a cone from From (radius FromRadius) to To (radius ToRadius). Negative when
    // the box reaches into the cone. Box is in Frame's space.
    static double ConeClearance(const FVector& From, const FVector& To, double FromRadius, double ToRadius,
        const FTransform& Frame, const FBox& Box);

private:
    enum class EShown : uint8 { Opaque, Translucent, Hidden };

    struct FPatch
    {
        FTransform Frame;
        FBox Box = FBox(ForceInit);
        FSphere Bounds = FSphere(ForceInit);
        TArray<int32> Parts;
        double Opacity = 1.0;
        EShown Shown = EShown::Opaque;
    };

    void Show(FPatch& Patch);

    TArray<FPatch> Patches;
    FVector LastEye = FVector::ZeroVector;
    bool bHasLastEye = false;

    UPROPERTY()
    TArray<FPaddleFadePart> Parts;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> FadeMaterial;
};
