#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PaddleReconnect.h"
#include "PaddleOnline.generated.h"

// Survives travel between the parked-car menu and the networked court.
UCLASS()
class UPaddleOnline : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    static UPaddleOnline* Get(const UWorld* World);
    void Initialize(FSubsystemCollectionBase& Collection) override;
    void Deinitialize() override;

    static FString Normalize(const FString& Text);
    static FString Format(const FString& Code);
    static FString Destination(const FString& User);
    static bool Configured();
    static bool TransportInstalled();
    void Start(bool bHost, const FString& Code);
    void Leave();
    void Arrived();
    bool Accepts(const FString& Address) const;
    bool IsBusy() const { return Deadline != 0 || Recovery.RetryAt != 0; }
    bool IsLanRecovery() const { return !Recovery.LanAddress.IsEmpty(); }
    const FString& PreviousCode() const { return Recovery.PrivateCode; }
    void RetryLan();
    void HostClosed();
    void RemovedFromLobby();
    static FString Release();
    void WaitForGuestExit();
    bool IsClosing() const { return CloseAt != 0; }
    bool IsPrivate() const { return bTravel; }
    FString HostCode() const { return bHost && bTravel ? Format(Code) : FString(); }
    const FString& Feedback() const { return Message; }
    void ClearFeedback() { if (!IsBusy()) Message.Reset(); }

private:
    TSharedPtr<class FPaddleEpic> Epic;
    FPaddleReconnect Recovery;
    FString Message;
    FString Code;
    bool bTravel = false;
    bool bHost = false;
    double Deadline = 0;
    double CloseAt = 0;
    FTSTicker::FDelegateHandle Timer;

    bool Tick(float Delta);
#if WITH_DEV_AUTOMATION_TESTS
    void RunMenuTest();
#endif
    FName OriginalDriver, OriginalFallback;
    bool bTest = false;
    void Travel(const FString& HostId);
    void ResetTransport();
    void BeginPrivate(bool bCreate, const FString& Input);
    void ConnectLan();
    void Fail(const FString& Reason, bool bRetry = false);
    void NetworkError(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Error, const FString& Reason);
    void TravelError(UWorld* World, ETravelFailure::Type Error, const FString& Reason);
};
