#include "PaddleOnline.h"

#include "PaddleEpic.h"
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
        Travel({});
        return;
    }
#endif
    if (!Configured()) return Fail(TEXT("Online play needs PaddleOnline.ini. See ONLINE.txt."));
    if (!TransportInstalled()) return Fail(TEXT("Epic networking is missing. Check the build."));
    if (!Epic) Epic = FPaddleEpic::Open();
    if (!Epic) return Fail(TEXT("Epic services unavailable. Check the client setup."));
    Message = bHost ? TEXT("Signing in and opening a private match...") : TEXT("Signing in and finding the host...");
    Deadline = FPlatformTime::Seconds() + 40;
    Epic->Enter(bHost, Code, [Weak = TWeakObjectPtr<UPaddleOnline>(this)](const FString& Error, const FString& Owner)
    {
        if (!Weak.IsValid()) return;
        if (!Error.IsEmpty()) Weak->Fail(Error);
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
    Deadline = FPlatformTime::Seconds() + 45;
    if (bHost) UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"), true, TEXT("listen?PrivateMatch"));
    else Player->ClientTravel(Address, TRAVEL_Absolute);
}

void UPaddleOnline::Arrived()
{
    if (!bTravel) return;
    auto* Driver = GetWorld()->GetNetDriver();
    if (!Driver || (!bTest && Driver->GetClass()->GetPathName() != EpicDriver.ToString()))
        return Fail(TEXT("Could not start the private connection."));
    Deadline = 0;
    Message.Reset();
    UE_LOG(LogTemp, Display, TEXT("Private match %s connected"), bHost ? TEXT("host") : TEXT("guest"));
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
    Deadline = 0;
    bTravel = bHost = bTest = false;
    Message.Reset();
    Code.Reset();
}

void UPaddleOnline::Fail(const FString& Reason)
{
    const bool bReturn = bTravel;
    Leave();
    Message = Reason;
    if (bReturn && GetWorld()) UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"), true);
}

bool UPaddleOnline::Tick(float Delta)
{
#if WITH_DEV_AUTOMATION_TESTS
    RunMenuTest();
#endif
    if (IsBusy() && FPlatformTime::Seconds() >= Deadline) Fail(TEXT("Connection timed out. Try again."));
    else if (bTravel && Epic && !Epic->Connected()) Fail(TEXT("Private match closed. Please reconnect."));
    return true;
}

void UPaddleOnline::NetworkError(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Error, const FString& Reason)
{
    if (bTravel && (!World || World == GetWorld()) && (!bHost || IsBusy()))
        Fail(TEXT("Connection lost. Check the host and game version."));
}

void UPaddleOnline::TravelError(UWorld* World, ETravelFailure::Type Error, const FString& Reason)
{
    if (bTravel && (!World || World == GetWorld())) Fail(TEXT("Could not load the match. Try again."));
}
