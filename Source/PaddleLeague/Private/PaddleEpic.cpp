#include "PaddleEpic.h"

#include "IEOSSDKManager.h"
#include "SocketSubsystemEOS.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "eos_sdk.h"
#include "eos_connect.h"
#include "eos_lobby.h"
#include "eos_p2p.h"

namespace
{
    // Each source must be complete. Never mix a packaged deployment with
    // credentials from the host PC, or switch deployments on a malformed file.
    bool ReadClientAt(FEOSSDKPlatformConfig& Config, const FString& Project, const FString& Profile)
    {
        FString Path = Project / TEXT("Content/PrivatePlaytest/PaddleFriends.cfg");
        if (!FPaths::FileExists(Path)) Path = Project / TEXT("PaddleOnline.ini");
        if (!FPaths::FileExists(Path)) Path = Profile / TEXT("PaddleOnline.ini");
        FString Contents;
        if (!FPaths::FileExists(Path) || !FFileHelper::LoadFileToString(Contents, *Path)) return false;
        FConfigFile File;
        File.ProcessInputFileContents(Contents, Path);
        Config.Name = TEXT("PaddlePrivate");
        Config.bDisableOverlay = Config.bDisableSocialOverlay = true;
        Config.bEnableRTC = false;
        auto Field = [&](const TCHAR* Key, FString& Out)
        {
            return File.GetString(TEXT("Epic"), Key, Out) && !Out.TrimStartAndEnd().IsEmpty() && !Out.StartsWith(TEXT("<"));
        };
        return Field(TEXT("ProductId"), Config.ProductId) && Field(TEXT("SandboxId"), Config.SandboxId)
            && Field(TEXT("DeploymentId"), Config.DeploymentId) && Field(TEXT("ClientId"), Config.ClientId)
            && Field(TEXT("ClientSecret"), Config.ClientSecret);
    }

    bool ReadClient(FEOSSDKPlatformConfig& Config)
    {
        return ReadClientAt(Config, FPaths::ProjectDir(),
            FString(FPlatformProcess::UserSettingsDir()) / TEXT("PaddleLeague/Online"));
    }

    FString UserString(EOS_ProductUserId Id)
    {
        char Buffer[EOS_PRODUCTUSERID_MAX_LENGTH + 1];
        int32 Size = sizeof(Buffer);
        if (!Id || EOS_ProductUserId_ToString(Id, Buffer, &Size) != EOS_EResult::EOS_Success) return {};
        return UTF8_TO_TCHAR(Buffer);
    }

    struct FSocketUser final : ISocketSubsystemEOSUtils
    {
        EOS_ProductUserId Local = nullptr;
        FString Lobby;
        EOS_ProductUserId GetLocalUserId() override { return Local; }
        FString GetSessionId() override { return Lobby; }
        FName GetSubsystemInstanceName() override { return NAME_None; }
        bool IsLoggedIn() override { return Local != nullptr; }
    };

    class FRoom final : public FPaddleEpic, public TSharedFromThis<FRoom>
    {
        IEOSPlatformHandlePtr Platform;
        EOS_HConnect Connect;
        EOS_HLobby Lobbies;
        TSharedPtr<FSocketUser> User = MakeShared<FSocketUser>();
        TUniquePtr<ISocketSubsystem> Sockets;
        EOS_NotificationId Expiration = EOS_INVALID_NOTIFICATIONID;
        EOS_NotificationId Membership = EOS_INVALID_NOTIFICATIONID;
        bool bHosting = false;
        bool bClosed = false;
        bool bAuthLost = false;
        FString Requested;
        FResult Complete;
        uint32 Serial = 0;

        struct FRequest
        {
            TWeakPtr<FRoom> Room;
            uint32 Serial;
            bool bHost;
            TSharedPtr<FRoom> Current() const
            {
                auto Pinned = Room.Pin();
                return Pinned && Pinned->Serial == Serial ? Pinned : nullptr;
            }
        };
        FRequest* Request() { return new FRequest{AsShared(), Serial, bHosting}; }

        void Error(EOS_EResult Result, const TCHAR* Message)
        {
            UE_LOG(LogTemp, Warning, TEXT("Private match: %s (%s)"), Message, UTF8_TO_TCHAR(EOS_EResult_ToString(Result)));
            FResult Callback = MoveTemp(Complete);
            if (Callback) Callback(Message, FString());
        }

        static void EOS_CALL Device(const EOS_Connect_CreateDeviceIdCallbackInfo* Data)
        {
            TUniquePtr<FRequest> Op(static_cast<FRequest*>(Data->ClientData));
            if (auto Self = Op->Current())
            {
                if (Data->ResultCode == EOS_EResult::EOS_Success || Data->ResultCode == EOS_EResult::EOS_DuplicateNotAllowed)
                    Self->Login();
                else Self->Error(Data->ResultCode, TEXT("Device sign-in failed. Check your connection."));
            }
        }

        void Login()
        {
            EOS_Connect_Credentials Credential{};
            Credential.ApiVersion = EOS_CONNECT_CREDENTIALS_API_LATEST;
            Credential.Type = EOS_EExternalCredentialType::EOS_ECT_DEVICEID_ACCESS_TOKEN;
            EOS_Connect_UserLoginInfo UserInfo{};
            UserInfo.ApiVersion = EOS_CONNECT_USERLOGININFO_API_LATEST;
            UserInfo.DisplayName = "Paddle Player";
            EOS_Connect_LoginOptions Options{};
            Options.ApiVersion = EOS_CONNECT_LOGIN_API_LATEST;
            Options.Credentials = &Credential;
            Options.UserLoginInfo = &UserInfo;
            EOS_Connect_Login(Connect, &Options, Request(), &LoggedIn);
        }

        static void EOS_CALL LoggedIn(const EOS_Connect_LoginCallbackInfo* Data)
        {
            TUniquePtr<FRequest> Op(static_cast<FRequest*>(Data->ClientData));
            auto Self = Op->Current();
            if (!Self) return;
            if (Data->ResultCode == EOS_EResult::EOS_Success) Self->Authenticated(Data->LocalUserId);
            else if (Data->ResultCode == EOS_EResult::EOS_InvalidUser && Data->ContinuanceToken && Self->Complete)
            {
                EOS_Connect_CreateUserOptions Options{};
                Options.ApiVersion = EOS_CONNECT_CREATEUSER_API_LATEST;
                Options.ContinuanceToken = Data->ContinuanceToken;
                EOS_Connect_CreateUser(Self->Connect, &Options, Self->Request(), &CreatedUser);
            }
            else
            {
                Self->bAuthLost = true;
                Self->Error(Data->ResultCode, TEXT("Epic sign-in failed. Check the game client setup."));
            }
        }

        static void EOS_CALL CreatedUser(const EOS_Connect_CreateUserCallbackInfo* Data)
        {
            TUniquePtr<FRequest> Op(static_cast<FRequest*>(Data->ClientData));
            if (auto Self = Op->Current())
            {
                if (Data->ResultCode == EOS_EResult::EOS_Success) Self->Authenticated(Data->LocalUserId);
                else Self->Error(Data->ResultCode, TEXT("Could not register this player with Epic."));
            }
        }

        void Authenticated(EOS_ProductUserId Local)
        {
            bAuthLost = false;
            User->Local = Local;
            if (!Complete) return; // Token refresh during a match.
            if (!Sockets)
            {
                FString Reason;
                Sockets.Reset(new FSocketSubsystemEOS(Platform, User));
                if (!Sockets->Init(Reason) || ISocketSubsystem::Get(EOS_SOCKETSUBSYSTEM) != Sockets.Get())
                {
                    Sockets->Shutdown();
                    Sockets.Reset();
                    Error(EOS_EResult::EOS_UnexpectedError, TEXT("Epic networking unavailable. Restart the game."));
                    return;
                }
            }
            EOS_P2P_GetRelayControlOptions RelayOptions{};
            RelayOptions.ApiVersion = EOS_P2P_GETRELAYCONTROL_API_LATEST;
            EOS_ERelayControl Relay{};
            const auto RelayResult = EOS_P2P_GetRelayControl(EOS_Platform_GetP2PInterface(*Platform), &RelayOptions, &Relay);
            if (RelayResult != EOS_EResult::EOS_Success || Relay != EOS_ERelayControl::EOS_RC_ForceRelays)
            {
                Error(RelayResult, TEXT("Epic relay configuration unavailable."));
                return;
            }
            const FTCHARToUTF8 Id(*Requested);
            if (bHosting)
            {
                EOS_Lobby_CreateLobbyOptions Options{};
                Options.ApiVersion = EOS_LOBBY_CREATELOBBY_API_LATEST;
                Options.LocalUserId = Local;
                Options.MaxLobbyMembers = 2;
                // Unlisted, no presence association. Share the ID only with the invited guest.
                Options.PermissionLevel = EOS_ELobbyPermissionLevel::EOS_LPL_JOINVIAPRESENCE;
                Options.BucketId = "PaddlePrivate07";
                Options.bDisableHostMigration = EOS_TRUE;
                Options.bEnableJoinById = EOS_TRUE;
                Options.LobbyId = Id.Get();
                EOS_Lobby_CreateLobby(Lobbies, &Options, Request(), &Opened<EOS_Lobby_CreateLobbyCallbackInfo>);
            }
            else
            {
                EOS_Lobby_JoinLobbyByIdOptions Options{};
                Options.ApiVersion = EOS_LOBBY_JOINLOBBYBYID_API_LATEST;
                Options.LocalUserId = Local;
                Options.LobbyId = Id.Get();
                EOS_Lobby_JoinLobbyById(Lobbies, &Options, Request(), &Opened<EOS_Lobby_JoinLobbyByIdCallbackInfo>);
            }
        }

        template<typename T>
        static void EOS_CALL Opened(const T* Data)
        {
            TUniquePtr<FRequest> Op(static_cast<FRequest*>(Data->ClientData));
            auto Self = Op->Room.Pin();
            if (!Self) return;
            const bool bOpened = Data->ResultCode == EOS_EResult::EOS_Success && Data->LobbyId;
            if (Self->Serial != Op->Serial)
            {
                if (bOpened) Self->Close(Data->LobbyId, Op->bHost);
                return;
            }
            if (!bOpened)
            {
                Self->Error(Data->ResultCode, Op->bHost ? TEXT("Could not host. Try again.")
                    : TEXT("Match unavailable. Check code and game version."));
                return;
            }
            Self->User->Lobby = UTF8_TO_TCHAR(Data->LobbyId);
            EOS_HLobbyDetails Detail = Self->Details();
            if (!Detail)
            {
                Self->Error(EOS_EResult::EOS_NotFound, TEXT("Match details unavailable. Try again."));
                return;
            }
            EOS_LobbyDetails_GetLobbyOwnerOptions Options{};
            Options.ApiVersion = EOS_LOBBYDETAILS_GETLOBBYOWNER_API_LATEST;
            const EOS_ProductUserId Host = EOS_LobbyDetails_GetLobbyOwner(Detail, &Options);
            EOS_LobbyDetails_Release(Detail);
            const FString Owner = UserString(Host);
            if (Owner.IsEmpty() || (Host == Self->User->Local) != Op->bHost || Self->Requested != Self->User->Lobby)
            {
                Self->Error(EOS_EResult::EOS_UnexpectedError, TEXT("Invalid match owner or code."));
                return;
            }
            FResult Callback = MoveTemp(Self->Complete);
            Callback(FString(), Owner);
        }

        EOS_HLobbyDetails Details() const
        {
            if (User->Lobby.IsEmpty()) return nullptr;
            const FTCHARToUTF8 Id(*User->Lobby);
            EOS_Lobby_CopyLobbyDetailsHandleOptions Options{};
            Options.ApiVersion = EOS_LOBBY_COPYLOBBYDETAILSHANDLE_API_LATEST;
            Options.LocalUserId = User->Local;
            Options.LobbyId = Id.Get();
            EOS_HLobbyDetails Detail = nullptr;
            EOS_Lobby_CopyLobbyDetailsHandle(Lobbies, &Options, &Detail);
            return Detail;
        }

        static void EOS_CALL Closed(const EOS_Lobby_DestroyLobbyCallbackInfo*) {}
        static void EOS_CALL Left(const EOS_Lobby_LeaveLobbyCallbackInfo*) {}

        void Close(const char* LobbyId, bool bOwner)
        {
            if (bOwner)
            {
                EOS_Lobby_DestroyLobbyOptions Options{};
                Options.ApiVersion = EOS_LOBBY_DESTROYLOBBY_API_LATEST;
                Options.LocalUserId = User->Local;
                Options.LobbyId = LobbyId;
                EOS_Lobby_DestroyLobby(Lobbies, &Options, nullptr, &Closed);
            }
            else
            {
                EOS_Lobby_LeaveLobbyOptions Options{};
                Options.ApiVersion = EOS_LOBBY_LEAVELOBBY_API_LATEST;
                Options.LocalUserId = User->Local;
                Options.LobbyId = LobbyId;
                EOS_Lobby_LeaveLobby(Lobbies, &Options, nullptr, &Left);
            }
        }

        static void EOS_CALL MemberChanged(const EOS_Lobby_LobbyMemberStatusReceivedCallbackInfo* Data)
        {
            auto* Self = static_cast<FRoom*>(Data->ClientData);
            if (!Data->LobbyId || Self->User->Lobby != UTF8_TO_TCHAR(Data->LobbyId)) return;
            using Status = EOS_ELobbyMemberStatus;
            if (Data->CurrentStatus == Status::EOS_LMS_CLOSED ||
                (Self->User->Local == Data->TargetUserId && (Data->CurrentStatus == Status::EOS_LMS_KICKED ||
                    Data->CurrentStatus == Status::EOS_LMS_DISCONNECTED || Data->CurrentStatus == Status::EOS_LMS_LEFT)))
                Self->bClosed = true;
        }

        static void EOS_CALL Refresh(const EOS_Connect_AuthExpirationCallbackInfo* Data)
        {
            auto* Self = static_cast<FRoom*>(Data->ClientData);
            if (!Self->User->Lobby.IsEmpty() && Self->User->Local == Data->LocalUserId) Self->Login();
        }

    public:
        explicit FRoom(IEOSPlatformHandlePtr Handle) : Platform(MoveTemp(Handle))
        {
            Connect = EOS_Platform_GetConnectInterface(*Platform);
            Lobbies = EOS_Platform_GetLobbyInterface(*Platform);
            EOS_Connect_AddNotifyAuthExpirationOptions Options{};
            Options.ApiVersion = EOS_CONNECT_ADDNOTIFYAUTHEXPIRATION_API_LATEST;
            Expiration = EOS_Connect_AddNotifyAuthExpiration(Connect, &Options, this, &Refresh);
            EOS_Lobby_AddNotifyLobbyMemberStatusReceivedOptions Status{};
            Status.ApiVersion = EOS_LOBBY_ADDNOTIFYLOBBYMEMBERSTATUSRECEIVED_API_LATEST;
            Membership = EOS_Lobby_AddNotifyLobbyMemberStatusReceived(Lobbies, &Status, this, &MemberChanged);
        }

        ~FRoom() override
        {
            Leave();
            if (Membership != EOS_INVALID_NOTIFICATIONID) EOS_Lobby_RemoveNotifyLobbyMemberStatusReceived(Lobbies, Membership);
            if (Expiration != EOS_INVALID_NOTIFICATIONID) EOS_Connect_RemoveNotifyAuthExpiration(Connect, Expiration);
            if (Sockets) Sockets->Shutdown();
        }

        void Enter(bool bHost, const FString& Code, FResult Callback) override
        {
            Leave();
            Complete = MoveTemp(Callback);
            bHosting = bHost;
            bClosed = false;
            Requested = TEXT("pl07") + Code.ToLower();
            EOS_Connect_CreateDeviceIdOptions Options{};
            Options.ApiVersion = EOS_CONNECT_CREATEDEVICEID_API_LATEST;
            Options.DeviceModel = "Windows PC";
            EOS_Connect_CreateDeviceId(Connect, &Options, Request(), &Device);
        }

        void Leave() override
        {
            ++Serial;
            Complete = nullptr;
            if (!User->Lobby.IsEmpty()) Close(TCHAR_TO_UTF8(*User->Lobby), bHosting);
            User->Lobby.Reset();
        }

        bool Connected() const override
        {
            return !bClosed && !bAuthLost && User->Local &&
                EOS_Connect_GetLoginStatus(Connect, User->Local) == EOS_ELoginStatus::EOS_LS_LoggedIn;
        }

        bool ContainsPeer(const FString& Address) const override
        {
            // Use the remote EOS socket identity, never an id supplied in travel options.
            EOS_HLobbyDetails Detail = Details();
            if (!Detail) return false;
            ON_SCOPE_EXIT { EOS_LobbyDetails_Release(Detail); };
            EOS_LobbyDetails_GetMemberCountOptions Count{};
            Count.ApiVersion = EOS_LOBBYDETAILS_GETMEMBERCOUNT_API_LATEST;
            const uint32 N = EOS_LobbyDetails_GetMemberCount(Detail, &Count);
            EOS_LobbyDetails_GetMemberByIndexOptions Options{};
            Options.ApiVersion = EOS_LOBBYDETAILS_GETMEMBERBYINDEX_API_LATEST;
            for (Options.MemberIndex = 0; Options.MemberIndex < N; ++Options.MemberIndex)
            {
                const auto Peer = EOS_LobbyDetails_GetMemberByIndex(Detail, &Options);
                if (Peer && Peer != User->Local && Address == TEXT("EOS:") + UserString(Peer)) return true;
            }
            return false;
        }
    };
}

bool FPaddleEpic::Configured()
{
    FEOSSDKPlatformConfig Config;
    return ReadClient(Config);
}

TSharedPtr<FPaddleEpic> FPaddleEpic::Open()
{
    FEOSSDKPlatformConfig Config;
    auto* Manager = IEOSSDKManager::Get();
    if (!Manager || !Manager->IsInitialized() || !ReadClient(Config)) return {};
    if (!Manager->AddPlatformConfig(Config, true)) return {};
    auto Platform = Manager->CreatePlatform(Config.Name);
    if (!Platform || !EOS_Platform_GetConnectInterface(*Platform) || !EOS_Platform_GetLobbyInterface(*Platform)
        || !EOS_Platform_GetP2PInterface(*Platform)) return {};
    return MakeShared<FRoom>(MoveTemp(Platform));
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleOnlineConfigTest, "PaddleLeague.Online.Configuration",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPaddleOnlineConfigTest::RunTest(const FString& Parameters)
{
    const FString Root = FPaths::ProjectSavedDir() / TEXT("OnlineTests") / FGuid::NewGuid().ToString();
    const FString Project = Root / TEXT("Game");
    const FString Profile = Root / TEXT("Profile");
    ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
    auto Write = [](const FString& Path, const TCHAR* Product)
    {
        const FString Ini = FString::Printf(TEXT("[Epic]\nProductId=%s\nSandboxId=test\nDeploymentId=test\nClientId=test\nClientSecret=test\n"), Product);
        return FFileHelper::SaveStringToFile(Ini, *Path);
    };
    auto Read = [&]()
    {
        FEOSSDKPlatformConfig Config;
        return ReadClientAt(Config, Project, Profile) ? Config.ProductId : FString();
    };
    TestTrue(TEXT("No settings"), Read().IsEmpty());
    TestTrue(TEXT("Write profile"), Write(Profile / TEXT("PaddleOnline.ini"), TEXT("local")));
    TestEqual(TEXT("Fresh build uses profile"), Read(), FString(TEXT("local")));
    TestTrue(TEXT("Write override"), Write(Project / TEXT("PaddleOnline.ini"), TEXT("override")));
    TestEqual(TEXT("Explicit build settings win"), Read(), FString(TEXT("override")));
    TestTrue(TEXT("Write template"), Write(Project / TEXT("PaddleOnline.ini"), TEXT("<product>")));
    TestTrue(TEXT("Invalid override fails closed"), Read().IsEmpty());
    TestTrue(TEXT("Write friends settings"), Write(Project / TEXT("Content/PrivatePlaytest/PaddleFriends.cfg"), TEXT("friends")));
    TestEqual(TEXT("Friends use the bundled deployment"), Read(), FString(TEXT("friends")));
    return true;
}
#endif
