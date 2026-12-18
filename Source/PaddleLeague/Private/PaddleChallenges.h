#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "PaddleChallenges.generated.h"

class APaddleCar;
class APaddleBall;

enum class EPaddleDrill : uint8 { Shot, Save, Aerial, Carry, Wall, Flick, DoubleTouch, Reset, None };

UCLASS()
class UPaddleDrillRecords : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY()
    TMap<FName,int32> Best;
};

struct FPaddleDrill
{
    FName Id;
    const TCHAR* Name;
    const TCHAR* Goal;
    const TCHAR* Tip;
    const TCHAR* Unit;
    int32 Silver;
    int32 Gold;

    FString Value(int32 Score) const;
    FString Medal(int32 Score) const;
    static const FPaddleDrill& Get(EPaddleDrill Id);
};

struct FPaddleChallenges
{
    EPaddleDrill Active = EPaddleDrill::None;
    bool InProgress() const { return Active != EPaddleDrill::None; }
    void LoadRecords(const FString& Slot);
    int32 Best(EPaddleDrill Id) const { return Records.FindRef(FPaddleDrill::Get(Id).Id); }
    void Reset(APaddleCar& Car, APaddleBall& Ball);
    bool Tick(APaddleCar& Car, APaddleBall& Ball, bool Scored, double Now);
    FString Status() const;

    bool Finished = false;
    bool NewBest = false;
    bool SaveFailed = false;
    int32 Score = 0;
    double Remaining = 0;

private:
    FString SaveSlot;
    TMap<FName,int32> Records;
    double Started = -1;
    double LastHit = -1;
    int32 CarryDistance = 0;
    FVector Origin = FVector::ZeroVector;
    bool OnRoof = false;
    bool FirstTouch = false;
    bool Backboard = false;
    bool SecondTouch = false;
    bool Finish(int32 Points);
};
