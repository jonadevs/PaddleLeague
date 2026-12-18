#include "PaddleOnline.h"
#include "Misc/NetworkVersion.h"

#include "PaddleEpic.h"
#include "PaddlePlayerController.h"
#include "PaddleLan.h"
#include "PaddleCar.h"
#include "Engine/NetConnection.h"
#include "IEOSSDKManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace
{
    const FName EpicDriver(TEXT("/Script/SocketSubsystemEOS.NetDriverEOS"));
    FNetDriverDefinition* GameDriver()
    {
        return GEngine ? GEngine->NetDriverDefinitions.FindByPredicate([](const FNetDriverDefinition& Def)
        {
            return Def.DefName == NAME_GameNetDriver;
        }) : nullptr;
    }
}

UPaddleOnline* UPaddleOnline::Get(const UWorld* World)
{
    auto* Game = World ? World->GetGameInstance() : nullptr;
    return Game ? Game->GetSubsystem<UPaddleOnline>() : nullptr;
}

void UPaddleOnline::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    GEngine->OnNetworkFailure().AddUObject(this, &UPaddleOnline::NetworkError);
    GEngine->OnTravelFailure().AddUObject(this, &UPaddleOnline::TravelError);
    Timer = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPaddleOnline::Tick), .25f);
}

void UPaddleOnline::Deinitialize()
{
    FTSTicker::GetCoreTicker().RemoveTicker(Timer);
    if (GEngine)
    {
        GEngine->OnNetworkFailure().RemoveAll(this);
        GEngine->OnTravelFailure().RemoveAll(this);
    }
    Leave();
    Epic.Reset();
    Super::Deinitialize();
}

FString UPaddleOnline::Normalize(const FString& Text)
{
    FString Clean;
    for (TCHAR C : Text)
    {
        if (C == '-' || FChar::IsWhitespace(C)) continue;
        if (!FChar::IsHexDigit(C) || Clean.Len() == 20) return {};
        Clean.AppendChar(FChar::ToUpper(C));
    }
    return Clean.Len() == 20 ? Clean : FString();
}

FString UPaddleOnline::Format(const FString& Value)
{
    FString Out;
    for (int32 I = 0; I < Value.Len(); ++I)
    {
        if (I && I % 4 == 0) Out += TEXT("-");
        Out.AppendChar(Value[I]);
    }
    return Out;
}

FString UPaddleOnline::Destination(const FString& User)
{
    // Match UE 5.9's EOS address convention. Brackets preserve EOS: as part of the host.
    if (User.Len() != 32) return {};
    for (TCHAR C : User) if (!FChar::IsHexDigit(C)) return {};
    return FString::Printf(TEXT("[EOS:%s]"), *User);
}

bool UPaddleOnline::Configured()
{
    return FPaddleEpic::Configured();
}

bool UPaddleOnline::TransportInstalled()
{
    auto* Manager = IEOSSDKManager::Get();
    auto* Driver = LoadClass<UNetDriver>(nullptr, *EpicDriver.ToString());
    if (!Manager || !Manager->IsInitialized() || !Driver) return false;
    const auto& Connection = Driver->GetDefaultObject<UNetDriver>()->NetConnectionClassName;
    return Connection == TEXT("/Script/SocketSubsystemEOS.NetConnectionEOS") &&
        LoadClass<UNetConnection>(nullptr, *Connection) != nullptr;
}

void UPaddleOnline::Start(bool bCreate, const FString& Input)
{
    if (IsBusy() || bTravel) return;
    Recovery = {};
    BeginPrivate(bCreate, Input);
}

void UPaddleOnline::BeginPrivate(bool bCreate, const FString& Input)
{
    if (!GetWorld() || GetWorld()->WorldType != EWorldType::Game || GetWorld()->GetNetMode() != NM_Standalone)
        return Fail(TEXT("Use a standalone game for online play."));
    bHost = bCreate;
    Code = bHost ? FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(20) : Normalize(Input);
    if (Code.IsEmpty()) return Fail(TEXT("Enter the full 20-character match code."));
#if WITH_DEV_AUTOMATION_TESTS
    // Exercise menu travel and disconnect without credentials. Never open a public IP listener.
    const TCHAR* Args = FCommandLine::Get();
    FString Bind;
    if (FParse::Param(Args, TEXT("LanSmoke")) && FParse::Param(Args, TEXT("PrivateLoopback"))
        && FParse::Value(Args, TEXT("multihome="), Bind) && Bind == TEXT("127.0.0.1"))
    {
        bTest = true;
        // Unreal loads the configured release after module startup. Override only
        // for the isolated guest, immediately before its loopback handshake.
        if (!bHost && FParse::Param(Args, TEXT("TestOldBuild")))
            FNetworkVersion::SetProjectVersion(TEXT("0.9.1"));
        Travel({});
        return;
    }
#endif
    if (!Configured()) return Fail(TEXT("Online play needs PaddleOnline.ini. See ONLINE.txt."));
    if (!TransportInstalled()) return Fail(TEXT("Epic networking is missing. Check the build."));
    if (!Epic) Epic = FPaddleEpic::Open();
    if (!Epic) return Fail(TEXT("Epic services unavailable. Check the client setup."));
    Message = bHost ? TEXT("Signing in and opening a private match...") : TEXT("Signing in and finding the host...");
    Deadline = FPlatformTime::Seconds() + (Recovery.Attempts ? 15 : 40);
    Epic->Enter(bHost, Code, [Weak = TWeakObjectPtr<UPaddleOnline>(this)](const FString& Error, const FString& Owner)
    {
        if (!Weak.IsValid()) return;
        if (!Error.IsEmpty()) Weak->Fail(Error, Weak->Recovery.Attempts > 0);
        else Weak->Travel(Owner);
    });
}

void UPaddleOnline::Travel(const FString& HostId)
{
    auto* Player = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!Player) return Fail(TEXT("Player unavailable. Please retry."));
    FString Address = Destination(HostId);
    if (!bTest)
    {
        FNetDriverDefinition* Driver = GameDriver();
        if (!Driver || Address.IsEmpty()) return Fail(TEXT("Invalid online match address."));
        // Standalone games only. Do not silently fall back to opening an IP port.
        OriginalDriver = Driver->DriverClassName;
        OriginalFallback = Driver->DriverClassNameFallback;
        Driver->DriverClassName = Driver->DriverClassNameFallback = EpicDriver;
    }
#if WITH_DEV_AUTOMATION_TESTS
    else
    {
        int32 Port = 7777;
        FParse::Value(FCommandLine::Get(), TEXT("port="), Port);
        Address = FString::Printf(TEXT("127.0.0.1:%d"), Port);
    }
#endif
    Message = bHost ? TEXT("Opening the court...") : TEXT("Connecting to the host...");
    bTravel = true;
    Deadline = FPlatformTime::Seconds() + (Recovery.Attempts ? 12 : 30);
    if (bHost) UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"), true, TEXT("listen?PrivateMatch"));
    else Player->ClientTravel(Address, TRAVEL_Absolute);
}

void UPaddleOnline::Arrived()
{
    auto* Driver = GetWorld()->GetNetDriver();
    if (!Driver || (bTravel && !bTest && Driver->GetClass()->GetPathName() != EpicDriver.ToString()))
        return Fail(TEXT("Could not start the match connection."));
    Driver->ConnectionTimeout = 12.f;
    if (Recovery.Attempts) UE_LOG(LogTemp, Display, TEXT("Guest reconnected to lobby"));
    Recovery = {};
    if (Driver->ServerConnection)
    {
        if (bTravel) Recovery.PrivateCode = Code;
        else Recovery.LanAddress = Driver->ServerConnection->LowLevelGetRemoteAddress(true);
    }
    Deadline = 0;
    Message.Reset();
    if (bTravel) UE_LOG(LogTemp, Display, TEXT("Private match %s connected"), bHost ? TEXT("host") : TEXT("guest"));
}

bool UPaddleOnline::Accepts(const FString& Address) const
{
    if (!bTravel || !bHost) return false;
#if WITH_DEV_AUTOMATION_TESTS
    if (bTest) return Address == TEXT("127.0.0.1") || Address.StartsWith(TEXT("127.0.0.1:"));
#endif
    return Epic && Epic->Connected() && Epic->ContainsPeer(Address);
}

void UPaddleOnline::Leave()
{
    Recovery = {};
    ResetTransport();
}

void UPaddleOnline::ResetTransport()
{
    if (Epic) Epic->Leave();
    if (!OriginalDriver.IsNone())
    {
        if (auto* Driver = GameDriver(); Driver && Driver->DriverClassName == EpicDriver)
        {
            Driver->DriverClassName = OriginalDriver;
            Driver->DriverClassNameFallback = OriginalFallback;
        }
        OriginalDriver = NAME_None;
    }
    CloseAt = Deadline = 0;
    bTravel = bHost = bTest = false;
    Message.Reset();
    Code.Reset();
}

void UPaddleOnline::Fail(const FString& Reason, bool bRetry)
{
    const bool bReturn = bTravel || (GetWorld() && GetWorld()->GetNetMode() == NM_Client) ||
        (IsLanRecovery() && Deadline != 0);
    ResetTransport();
    Message = Reason;
    if (bRetry && Recovery.HasTarget())
    {
        if (!Recovery.Schedule(FPlatformTime::Seconds()))
            Message = TEXT("Could not reconnect. Check the host and retry.");
        else
            UE_LOG(LogTemp, Display, TEXT("Guest reconnect scheduled, attempt %d"), Recovery.Attempts + 1);
    }
    if (bReturn && GetWorld()) UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"), true);
}

void UPaddleOnline::WaitForGuestExit()
{
    // Keep the driver alive until the closing RPC is delivered, even with lag.
    if (!CloseAt) CloseAt = FPlatformTime::Seconds() + 2.;
}

FString UPaddleOnline::Release()
{
    return FNetworkVersion::GetProjectVersion();
}

void UPaddleOnline::RemovedFromLobby()
{
    Leave();
    Message = TEXT("The host removed you from the lobby.");
    UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"), true);
}

void UPaddleOnline::HostClosed()
{
    Leave();
    Message = TEXT("The host closed the match.");
    UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"), true);
}

void UPaddleOnline::RetryLan()
{
    if (!IsLanRecovery() || IsBusy() || bTravel) return;
    Recovery.Attempts = 0;
    ConnectLan();
}

void UPaddleOnline::ConnectLan()
{
    auto* Player = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!Player || !IsLanRecovery() || GetWorld()->GetNetMode() != NM_Standalone)
        return Fail(TEXT("LAN host unavailable. Use Join LAN again."));
    Deadline = FPlatformTime::Seconds() + 12.;
    Message = TEXT("Reconnecting to LAN host...");
    Player->ClientTravel(Recovery.LanAddress, TRAVEL_Absolute);
}

bool UPaddleOnline::Tick(float Delta)
{
#if WITH_DEV_AUTOMATION_TESTS
    RunMenuTest();
#endif
    const double Now = FPlatformTime::Seconds();
    if (IsClosing())
    {
        const auto* State = GetWorld() ? GetWorld()->GetGameState<APaddleLanState>() : nullptr;
        if (Now >= CloseAt || !State || State->Lobby.Count() <= 1)
        {
            Leave();
            if (GetWorld()) UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"), true);
        }
        return true;
    }
    if (Recovery.RetryAt)
    {
        // Wait for the standalone menu to load before beginning another travel.
        auto* Player = GetWorld() ? Cast<APaddlePlayerController>(GetWorld()->GetFirstPlayerController()) : nullptr;
        if (!Player || !Player->IsHome() || GetWorld()->GetNetMode() != NM_Standalone) return true;
        Message = FString::Printf(TEXT("Connection lost. Retry %d/%d in %d s. Esc to cancel."),
            Recovery.Attempts + 1, FPaddleReconnect::MaxAttempts, FMath::Max(0, FMath::CeilToInt32(Recovery.RetryAt - Now)));
        if (Recovery.BeginIfDue(Now))
        {
            if (IsLanRecovery()) ConnectLan();
            else BeginPrivate(false, Recovery.PrivateCode);
        }
    }
    else if (Deadline && Now >= Deadline)
        Fail(bHost ? TEXT("Room creation timed out. Try hosting again.") :
            TEXT("Host timed out. Check the code and try again."), true);
    else if (bTravel && Epic && !Epic->Connected())
        Fail(bHost ? TEXT("Lost the online service. Open a new room.") :
            TEXT("Lost the room. Ask the host for a new code."), true);
    return true;
}

void UPaddleOnline::NetworkError(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Error, const FString& Reason)
{
    if ((World && World != GetWorld()) || !Driver || Recovery.RetryAt || IsClosing() ||
        (Driver->NetDriverName != NAME_GameNetDriver && Driver->NetDriverName != NAME_PendingNetDriver)) return;
    // A client leaving or being refused must never take down the listen server.
    if ((bHost && !Deadline) || (World && World->GetNetMode() == NM_ListenServer && !Deadline)) return;
    if (!bTravel && !Recovery.HasTarget() && Driver->NetDriverName != NAME_PendingNetDriver) return;
    // PendingNetGame reports the localized upgrade message as a pending failure.
    FText Upgrade;
    const bool bUpgrade = Error == ENetworkFailure::PendingConnectionFailure &&
        (Reason.Contains(TEXT("incompatible version")) ||
            (FText::FindTextInLiveTable_Advanced(TEXT("Engine"), TEXT("ClientOutdated"), Upgrade) && Reason == Upgrade.ToString()));
    if (FPaddleReconnect::IsMismatch(Error) || bUpgrade)
    {
        UE_LOG(LogTemp, Display, TEXT("Match version mismatch"));
        Recovery = {};
        return Fail(FString::Printf(TEXT("Version mismatch. You have %s. Update all PCs."), *Release()));
    }
    // UE can follow the host's terminal failure message with ConnectionLost.
    // Forget the previous endpoint before the second notification arrives.
    if (Reason.Contains(TEXT("Removed by host"))) return RemovedFromLobby();
    if (Reason.Contains(TEXT("Host is closing"))) return HostClosed();
    if (Reason.Contains(TEXT("current code")))
        return Fail(TEXT("Room unavailable. Ask the host for the current code."));
    if (Error == ENetworkFailure::FailureReceived && Recovery.HasTarget() && !Deadline)
        return HostClosed();
    if (Reason.Contains(TEXT("Seat reserved")))
        return Fail(TEXT("Seat reserved for the previous player. Try again in a minute."));
    // On a one-sided outage the host may still be timing out the old socket.
    if (Recovery.Attempts && Reason.Contains(TEXT("Match is full")))
        return Fail(TEXT("Waiting for the previous connection to close."), true);
    if (Error == ENetworkFailure::FailureReceived || Reason.Contains(TEXT("Match is full")))
        return Fail(Reason.Contains(TEXT("Match is full")) ? TEXT("Room full. Ask the host to check 1v1 or 2v2.")
            : TEXT("The host refused this connection. Check the room."));
    const bool bTransient = Error == ENetworkFailure::ConnectionLost ||
        Error == ENetworkFailure::ConnectionTimeout || Error == ENetworkFailure::PendingConnectionFailure;
    Fail(bTransient ? TEXT("Lost contact with the host. Check the connection.")
        : TEXT("Could not open the connection. Check the game setup."), bTransient);
}

void UPaddleOnline::TravelError(UWorld* World, ETravelFailure::Type Error, const FString& Reason)
{
    if ((World && World != GetWorld()) || Recovery.RetryAt) return;
    if (bTravel || (IsLanRecovery() && Deadline)) Fail(TEXT("Could not load the match. Check both installations."));
}
