#include "PaddleCar.h"

#include "Components/StaticMeshComponent.h"
#include "PaddleVisuals.h"

// Only the two-wheel shell banks. Narrow pairs of probes share the same suspension
// and grounded thresholds as a car, with the roll axis aligned to the local court.
FQuat APaddleCar::WheelFrame(const FQuat& Rotation) const
{
    if (!bBike || !bOnGround) return Rotation;
    return FRotationMatrix::MakeFromXZ(Rotation.GetForwardVector(), SupportNormal).ToQuat();
}

FVector APaddleCar::ProbeConnection(int32 Index) const
{
    FVector Point = WheelSpec(Index).Connection;
    if (bBike) Point.Y = Point.Y > 0 ? 4.0 : -4.0;
    return Point;
}

void APaddleCar::UpdateBike(PaddlePhysics::FBody& Body, double Speed, double DeltaSeconds)
{
    if (!bOnGround)
    {
        BikeLean = BikeTurn = 0.0;
        return;
    }
    const FQuat Rotation(Body.R());
    FVector Sum = FVector::ZeroVector;
    for (const FWheelState& Wheel : Wheels)
        if (Wheel.bContact) Sum += Wheel.Normal;
    SupportNormal = Sum.GetSafeNormal(UE_SMALL_NUMBER, Rotation.GetUpVector());
    const FQuat Frame = WheelFrame(Rotation);
    const FVector Up = Rotation.GetUpVector();
    BikeLean = FMath::Atan2(Up.Dot(Frame.GetRightVector()), Up.Dot(Frame.GetUpVector()));

    // Positive lean moves the roof to the right, a negative rotation about forward.
    // Approach the requested bank in about 0.18 s. Apply torque, never teleport
    // the collision shape or override an impact's linear velocity.
    constexpr double Limit = 35.0 * UE_PI / 180.0;
    const bool bManual = StepControls.bPowerslide;
    const double Moving = FMath::SmoothStep(0.0, 550.0, Speed);
    const double Target = Limit * StepControls.Steering * (bManual ? 1.0 : Moving);
    const FVector Axis = Frame.GetForwardVector();
    const double Rate = FVector(Body.W()).Dot(Axis);
    const double DesiredRate = FMath::Clamp((BikeLean - Target) * 22.0, -4.6, 4.6);
    const double Torque = FMath::Clamp((DesiredRate - Rate) * 50.0, -180.0, 180.0);
    if (!bJumping)
        PaddlePhysics::AddAngularAcceleration(Body, Axis * Torque);

    // Low-speed steering stays responsive. At speed the bank leads the turn.
    // Manual lean just releases steering, leaving yaw and bumps to tyre friction.
    const double Bank = FMath::Clamp(BikeLean / Limit, -1.0, 1.0);
    const double Turn = bManual ? 0.0 : FMath::Lerp(StepControls.Steering, Bank * 1.16, Moving);
    BikeTurn = FMath::FInterpConstantTo(BikeTurn, Turn, DeltaSeconds, 14.0);
}

FPaddleCarSkin PaddleSkins::Bike(const FPaddleSkinAssets& Assets)
{
    constexpr double Scale = APaddleCar::VisualScale;
    FPaddleCarSkin Skin;
    Skin.Layout = {43.0 / Scale, 0, -62.0 / Scale, 0, 5.0 / Scale};
    Skin.Embers = FLinearColor(0.15f, 1.55f, 2.8f);
    Skin.Trails = FLinearColor(0.05f, 2.6f, 2.0f);
    Skin.JumpBurst = FLinearColor(0.5f, 2.2f, 2.8f);
    Skin.BoostLight = FColor(45, 220, 255);
    Skin.Build = [Assets](FPaddleCarSkinTarget& Target)
    {
        const FLinearColor Carbon(.018f, .03f, .055f), Blue(.025f, .21f, .7f), Ice(.06f, 2.2f, 3.2f);
        auto Part = [&](USceneComponent* Parent, UStaticMesh* Mesh, FVector At, FVector Size,
                        FLinearColor Tint, FRotator Rotation = FRotator::ZeroRotator, bool bGlow = false)
        {
            const FTransform Local(Rotation, At / APaddleCar::VisualScale, Size / (100.0 * APaddleCar::VisualScale));
            return PaddleVisuals::AddDecoration(*Target.Car, Mesh, Local,
                bGlow && Assets.Glow ? Assets.Glow : Assets.Surface, Tint, Parent);
        };
        // Layered fairings and a bright shoulder make the contact edge readable from chase view.
        auto* Root = Target.Root;
        Part(Root, Assets.Cube, {0,0,-8}, {61,30,40}, Carbon);
        Part(Root, Assets.Cube, {-8,0,9}, {106,39,19}, Blue, FRotator(-4,0,0));
        Part(Root, Assets.Cube, {8,0,19}, {59,26,15}, Carbon, FRotator(-8,0,0));
        Part(Root, Assets.Cube, {45,0,0}, {33,31,17}, Blue, FRotator(-25,0,0));
        Part(Root, Assets.Cube, {-56,0,5}, {13,22,15}, Carbon);
        Part(Root, Assets.Cube, {-63,0,5}, {2,16,6}, Ice, FRotator::ZeroRotator, true);
        for (double Side : {-1.0, 1.0})
        {
            Part(Root, Assets.Cube, {-10,Side*20,7}, {94,7,14}, Carbon, FRotator(-6,0,0));
            Part(Root, Assets.Cube, {-10,Side*22,13}, {96,4,3}, Ice, FRotator(-6,0,0), true);
            Part(Root, Assets.Cube, {-55,Side*17,17}, {4,12,3}, Ice, FRotator::ZeroRotator, true);
            Part(Root, Assets.Cube, {0,Side*12,-20}, {90,4,7}, Blue);
        }
        for (int32 Index = 0; Index < 2; ++Index)
        {
            auto* Hub = Target.Hubs[Index];
            const FRotator Cross(0,0,90);
            Part(Hub, Assets.Cylinder, FVector::ZeroVector, {34,34,17}, Carbon, Cross);
            Part(Hub, Assets.Cylinder, FVector::ZeroVector, {26,26,18}, Ice, Cross, true);
            Part(Hub, Assets.Cylinder, FVector::ZeroVector, {21,21,19}, Blue, Cross);
            Part(Hub, Assets.Cylinder, FVector::ZeroVector, {12,12,20}, Carbon, Cross);
        }
        for (bool bCore : {false,true})
        {
            auto* Jet = Part(Root, Assets.Cone, {-62,0,5}, {1,1,1},
                bCore ? Ice : Blue, FRotator(90,0,0), bCore);
            Jet->SetVisibility(false);
            Jet->SetCastShadow(false);
            Target.Plumes.Add(Jet);
        }
    };
    return Skin;
}
