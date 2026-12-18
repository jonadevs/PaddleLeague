#include "PaddleSightFade.h"

#include "Components/MeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
    const FName ColorParameter(TEXT("Color"));
}

int32 FPaddleSightFade::AddPatch(const FTransform& Frame)
{
    FPatch& Patch = Patches.AddDefaulted_GetRef();
    Patch.Frame = FTransform(Frame.GetRotation(), Frame.GetTranslation());
    return Patches.Num() - 1;
}

void FPaddleSightFade::AddPart(int32 PatchIndex, UMeshComponent* Mesh, bool bPanel)
{
    if (!Mesh || !Patches.IsValidIndex(PatchIndex)) return;
    ensureMsgf(Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision,
        TEXT("Fading parts are visual only. Keep collision on a separate component."));
    FPatch& Patch = Patches[PatchIndex];
    const FBox Local = Mesh->CalcBounds(FTransform::Identity).GetBox();
    FVector Corners[8];
    Local.GetVertices(Corners);
    for (const FVector& Corner : Corners)
    {
        Patch.Box += Patch.Frame.InverseTransformPositionNoScale(Mesh->GetComponentTransform().TransformPosition(Corner));
    }
    Patch.Bounds = FSphere(Patch.Frame.TransformPositionNoScale(Patch.Box.GetCenter()), Patch.Box.GetExtent().Size());

    FPaddleFadePart& Part = Parts.AddDefaulted_GetRef();
    Part.Mesh = Mesh;
    Part.bPanel = bPanel;
    for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
    {
        UMaterialInterface* Material = Mesh->GetMaterial(Slot);
        FLinearColor Color = FLinearColor::White;
        if (Material) Material->GetVectorParameterValue(FHashedMaterialParameterInfo(ColorParameter), Color);
        Part.Opaque.Add(Material);
        Part.Faded.Add(nullptr);
        Part.Colors.Add(Color);
    }
    Patch.Parts.Add(Parts.Num() - 1);
}

double FPaddleSightFade::ConeClearance(const FVector& From, const FVector& To, double FromRadius, double ToRadius,
    const FTransform& Frame, const FBox& Box)
{
    const FVector A = Frame.InverseTransformPositionNoScale(From);
    const FVector B = Frame.InverseTransformPositionNoScale(To);
    const auto Gap = [&](double T)
    {
        const FVector Point = FMath::Lerp(A, B, T);
        return (Point - Box.GetClosestPointTo(Point)).Size() - FMath::Lerp(FromRadius, ToRadius, T);
    };
    // Distance to a box is convex along a line and the cone radius is linear, so the gap has one minimum.
    double Low = 0.0, High = 1.0;
    for (int32 Step = 0; Step < 40; ++Step)
    {
        const double Left = Low + (High - Low) / 3.0;
        const double Right = High - (High - Low) / 3.0;
        if (Gap(Left) < Gap(Right)) High = Right;
        else Low = Left;
    }
    return FMath::Min3(Gap(0.0), Gap(1.0), Gap((Low + High) * 0.5));
}

void FPaddleSightFade::Update(const FVector& Eye, TConstArrayView<FTarget> Targets, double DeltaSeconds)
{
    // Look ahead along the camera's motion, so a patch has faded by the time a fast camera passes behind it.
    // A jump of more than a few metres is a cut and has no motion to follow.
    FVector Ahead = Eye;
    if (bHasLastEye && DeltaSeconds > 0.0 && FVector::Dist(Eye, LastEye) < 400.0)
    {
        Ahead = Eye + ((Eye - LastEye) * (LeadSeconds / DeltaSeconds)).GetClampedToMaxSize(MaxLead);
    }
    LastEye = Eye;
    bHasLastEye = true;

    struct FCone
    {
        FVector Start;
        FVector End;
        double Radius;
    };
    TArray<FCone, TInlineAllocator<4>> Cones;
    for (const FVector& From : {Eye, Ahead})
    {
        for (const FTarget& Target : Targets)
        {
            const FVector Offset = Target.Center - From;
            const double Length = Offset.Size();
            if (Length <= Target.StopShort + 1.0) continue;
            Cones.Add({From, From + Offset * ((Length - Target.StopShort) / Length), Target.Radius});
        }
        if (Ahead.Equals(Eye)) break;
    }

    for (FPatch& Patch : Patches)
    {
        double Clearance = Band;
        for (const FCone& Cone : Cones)
        {
            // Skip the exact test for patches well away from this sight line.
            const FVector Closest = FMath::ClosestPointOnSegment(Patch.Bounds.Center, Cone.Start, Cone.End);
            if (FVector::Dist(Closest, Patch.Bounds.Center) > Patch.Bounds.W + FMath::Max(EyeRadius, Cone.Radius) + Band) continue;
            Clearance = FMath::Min(Clearance, ConeClearance(Cone.Start, Cone.End, EyeRadius, Cone.Radius, Patch.Frame, Patch.Box));
        }
        const double Goal = FMath::SmoothStep(0.0, Band, Clearance);
        const double Rate = Goal < Patch.Opacity ? FadeOutRate : FadeInRate;
        Patch.Opacity = FMath::Clamp(Goal, Patch.Opacity - Rate * DeltaSeconds, Patch.Opacity + Rate * DeltaSeconds);
        if (Patch.Opacity < 1.0 || Patch.Shown != EShown::Opaque) Show(Patch);
    }
}

void FPaddleSightFade::Restore()
{
    bHasLastEye = false;
    for (FPatch& Patch : Patches)
    {
        Patch.Opacity = 1.0;
        if (Patch.Shown != EShown::Opaque) Show(Patch);
    }
}

void FPaddleSightFade::Show(FPatch& Patch)
{
    const EShown Wanted = Patch.Opacity >= 1.0 ? EShown::Opaque : Patch.Opacity < HiddenBelow ? EShown::Hidden : EShown::Translucent;
    for (const int32 Index : Patch.Parts)
    {
        FPaddleFadePart& Part = Parts[Index];
        UMeshComponent* Mesh = Part.Mesh;
        if (!Mesh) continue;
        if (Part.bPanel)
        {
            // Swapping to ordinary translucent paint would fill the clear sections of the glass.
            Mesh->SetCustomPrimitiveDataFloat(0, float(1. - Patch.Opacity));
            continue;
        }
        for (int32 Slot = 0; Slot < Part.Opaque.Num(); ++Slot)
        {
            if (Wanted == EShown::Opaque)
            {
                if (Patch.Shown != EShown::Opaque) Mesh->SetMaterial(Slot, Part.Opaque[Slot]);
                continue;
            }
            if (!Part.Faded[Slot] && FadeMaterial)
            {
                Part.Faded[Slot] = UMaterialInstanceDynamic::Create(FadeMaterial, Mesh);
            }
            if (UMaterialInstanceDynamic* Faded = Part.Faded[Slot])
            {
                FLinearColor Color = Part.Colors[Slot];
                Color.A = static_cast<float>(Patch.Opacity);
                Faded->SetVectorParameterValue(ColorParameter, Color);
                if (Patch.Shown == EShown::Opaque) Mesh->SetMaterial(Slot, Faded);
            }
        }
    }
    Patch.Shown = Wanted;
}

void FPaddleSightFade::AddHidden(TSet<FPrimitiveComponentId>& Hidden) const
{
    for (const FPatch& Patch : Patches)
    {
        if (Patch.Shown != EShown::Hidden) continue;
        for (const int32 Index : Patch.Parts)
        {
            if (const UMeshComponent* Mesh = Parts[Index].Mesh) Hidden.Add(Mesh->GetPrimitiveSceneId());
        }
    }
}

void FPaddleSightFade::GetPatchParts(int32 Patch, TArray<UMeshComponent*>& Out) const
{
    for (const int32 Index : Patches[Patch].Parts) Out.Add(Parts[Index].Mesh);
}
