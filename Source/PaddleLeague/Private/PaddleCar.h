#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "PaddleBot.h"
#include "PaddleCar.generated.h"

class UBoxComponent;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UPaddleAudio;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class APaddleCar : public APawn
{
    GENERATED_BODY()

public:
    static constexpr double HalfLength = 126.0;
    static constexpr double RideHeight = 49.0;
    static constexpr double RoofHeight = 69.0;
    static constexpr double MaxBoost = 100.0;
    static constexpr double StartingBoost = 50.0;

    APaddleCar();
    void ResetTo(const FTransform& Start);
    void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
    bool IsBallCameraActive() const { return bBallCamera; }
    bool IsLookingBack() const { return bRearView; }
    bool IsDriving() const { return bOnDrivingSurface; }
    double GetBoostCharge() const { return BoostCharge; }
    bool RefillBoost(double Amount);
    void PlayContact(double Speed) const;
    void PlayGoal() const;
    void SetBotDriver() { bBot = true; }
    bool IsOut() const { return RespawnAt > 0; }
    double GetRespawnDelay() const;

protected:
    void BeginPlay() override;
    void Tick(float DeltaSeconds) override;
    void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
    void NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
        bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;

private:
    FPaddleBot Driver;
    bool bBot = false;
    FVector ApproachVelocity = FVector::ZeroVector;
    double RespawnAt = 0;
    void BuildBodywork();
    void UpdateBoostVisuals(float DeltaSeconds, bool bBoostActive);
    void ToggleBallCamera();
    FVector FindGroundNormal(bool& bTouchingGround, FVector& SurfaceTurnRate) const;
    FVector ResolveCameraPosition(const FVector& DesiredPosition, const FVector* BallPosition, float DeltaTime);
    void QueueJump();
    void UseSecondJump(const FVector2D& DodgeInput);
    FVector FlipTorque(const FVector2D& DodgeInput, const FVector& AngularVelocity, double DeltaSeconds);
    void ResetPractice();

    struct FBoostEmber
    {
        FVector Location = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        double Life = 0.0;
    };

    struct FJumpSpark
    {
        FVector Location = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        double Life = 0.0;
        double MaxLife = 1.0;
        double Size = 0.0;
        double Stretch = 1.0;
    };

    void SpawnJumpBurst(const FVector& Origin, const FVector& Normal, double Strength);
    void UpdateJumpBurst(float DeltaSeconds);

    TArray<FJumpSpark> JumpSparks;
    TArray<FTransform> JumpSparkTransforms;
    int32 NextJumpSpark = 0;
    TArray<FBoostEmber> Embers;
    TArray<FTransform> EmberTransforms;
    int32 NextEmber = 0;
    double EmberDelay = 0.0;
    double BoostCharge = StartingBoost;
    double JumpHoldRemaining = 0.0;
    double SupersonicGrace = 0.0;
    double FlipTimeRemaining = 0.0;
    double FlipPulse = 0.0;
    double FlipRecovery = 0.0;
    double BoostVisualStrength = 0.0;
    FVector JumpDirection = FVector::UpVector;
    FVector FlipAxis = FVector::ZeroVector;
    FVector2D FlipInput = FVector2D::ZeroVector;
    bool bJumpRequested = false;
    enum class EJumpState { Grounded, Launching, Timed, Free, Spent };
    EJumpState JumpState = EJumpState::Spent;
    double SecondJumpRemaining = 0.0;
    FVector FilteredTurnRate = FVector::ZeroVector;
    double SlideBlend = 0.0;
    double SlideDirection = 0.0;
    double SpeedTrailStrength = 0.0;
    double WheelAngle = 0.0;
    double SteerAngle = 0.0;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> WheelHubs;
    bool bGamepadJumpHeld = false;
    bool bGamepadResetHeld = false;
    bool bBallCamera = false;
    bool bRearView = false;
    bool bGamepadCameraHeld = false;
    bool bCameraInitialized = false;
    double CameraHeight = 158.0;
    FVector CameraAnchor = FVector::ZeroVector;
    FRotator CameraOrbit = FRotator::ZeroRotator;
    FRotator CameraView = FRotator::ZeroRotator;
    FVector BallCameraHeading = FVector::ForwardVector;
    FVector CameraOffset = FVector::ZeroVector;
    // Filtered car axes for the camera, so contact jitter on banks and walls doesn't shake the view.
    FVector CameraUp = FVector::UpVector;
    FVector CameraNose = FVector::ForwardVector;
    double CameraSide = 0.0;
    bool bOnDrivingSurface = false;

    UPROPERTY(VisibleAnywhere, Category = "Car")
    TObjectPtr<UBoxComponent> Chassis;

    UPROPERTY()
    TObjectPtr<UPaddleAudio> CourtAudio;

    UPROPERTY()
    TObjectPtr<UBoxComponent> RoofCollision;

    UPROPERTY()
    TObjectPtr<UStaticMesh> CubeMesh;

    UPROPERTY()
    TObjectPtr<UStaticMesh> CylinderMesh;

    UPROPERTY()
    TObjectPtr<UStaticMesh> ConeMesh;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> BoostPlumes;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> SpeedTrails;

    UPROPERTY()
    TObjectPtr<UPointLightComponent> BoostLight;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> BoostEmbers;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> JumpBurst;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> ColorMaterial;

    UPROPERTY()
    TObjectPtr<UMaterialInterface> GlowMaterial;
};
