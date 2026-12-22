#include "PaddlePlayStation.h"

#if PLATFORM_WINDOWS
#include "PaddlePlayerController.h"
#include "Containers/Ticker.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputKeyEventArgs.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Windows/WindowsHWrapper.h"
#include "SDL3/SDL_gamepad.h"
#include "SDL3/SDL_init.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Engine/World.h"
#endif

namespace
{
    // Load the bundled DLL by absolute path so a missing optional runtime cannot
    // prevent the game from starting or interfere with the engine's XInput module.
    class FWindowsPad final : public FPaddlePlayStation
    {
        void* Library = nullptr;
        SDL_Gamepad* Pad = nullptr;
        bool bStarted = false;
        TWeakObjectPtr<APaddlePlayerController> Player;
        double NextScan = 0;
        FTSTicker::FDelegateHandle Handle;
        uint32 Pressed = 0;
        bool bHadAxes = false;

#define PADDLE_SDL_FUNCTIONS(X) \
        X(SDL_InitSubSystem) X(SDL_QuitSubSystem) X(SDL_SetGamepadEventsEnabled) \
        X(SDL_GetGamepads) X(SDL_free) X(SDL_GetGamepadTypeForID) X(SDL_OpenGamepad) \
        X(SDL_CloseGamepad) X(SDL_GamepadConnected) X(SDL_UpdateGamepads) \
        X(SDL_GetGamepadAxis) X(SDL_GetGamepadButton) X(SDL_SetJoystickEventsEnabled) \
        X(SDL_RumbleGamepad)

#define DECLARE_SDL(Name) decltype(&::Name) Name = nullptr;
        PADDLE_SDL_FUNCTIONS(DECLARE_SDL)
#undef DECLARE_SDL

        // Windows keeps the motors of a pad running after its handle closes.
        void ClosePad()
        {
            Vibrate(0.f, 0.f);
            SDL_CloseGamepad(Pad);
            Pad = nullptr;
        }

        void Scan(SDL_JoystickID Only = 0)
        {
            int Count = 0;
            SDL_JoystickID* Devices = SDL_GetGamepads(&Count);
            SDL_JoystickID Candidate = 0;
            bool bXbox = false;
            for (int I = 0; I < Count; ++I)
            {
                if (Only && Devices[I] != Only) continue;
                const auto Type = SDL_GetGamepadTypeForID(Devices[I]);
                if (!Candidate && (Type == SDL_GAMEPAD_TYPE_PS4 || Type == SDL_GAMEPAD_TYPE_PS5))
                    Candidate = Devices[I];
                bXbox |= Type == SDL_GAMEPAD_TYPE_XBOX360 || Type == SDL_GAMEPAD_TYPE_XBOXONE;
            }
            SDL_free(Devices);
            // One local player. Prefer the XInput route if a mapper also exposes a virtual Xbox pad.
            if (bXbox && Pad) ClosePad();
            if (!Pad && Candidate && !bXbox)
            {
                Pad = SDL_OpenGamepad(Candidate);
                if (Pad) UE_LOG(LogTemp, Display, TEXT("PlayStation input connected (%s)"),
                    SDL_GetGamepadTypeForID(Candidate) == SDL_GAMEPAD_TYPE_PS5 ? TEXT("DualSense") : TEXT("DualShock 4"));
            }
        }

        bool Tick(float Delta)
        {
            auto* Owner = Player.Get();
            if (!Owner) return false;
            SDL_UpdateGamepads();
            if (Pad && !SDL_GamepadConnected(Pad))
            {
                ClosePad();
                NextScan = FPlatformTime::Seconds() + .25;
            }
            if (FPlatformTime::Seconds() >= NextScan)
            {
                Scan();
                NextScan = FPlatformTime::Seconds() + 1.;
            }
            Owner->SetPlayStation(Pad != nullptr);
            Dispatch(*Owner, Pad && FApp::HasFocus(), Delta);
            return true;
        }

        void Dispatch(APaddlePlayerController& Owner, bool Active, float Delta)
        {
            if (!Active && !Pressed && !bHadAxes) return;
            const auto Device = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
            const uint64 Now = FPlatformTime::Cycles64();
            static const FKey Axes[] = {EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftY, EKeys::Gamepad_RightX,
                EKeys::Gamepad_RightY, EKeys::Gamepad_LeftTriggerAxis, EKeys::Gamepad_RightTriggerAxis};
            static_assert(UE_ARRAY_COUNT(Axes) == SDL_GAMEPAD_AXIS_COUNT);
            for (int I = 0; I < UE_ARRAY_COUNT(Axes); ++I)
            {
                const int Raw = Active ? SDL_GetGamepadAxis(Pad, SDL_GamepadAxis(I)) : 0;
                const float Value = FMath::Clamp(Raw / 32767.f, -1.f, 1.f);
                const bool Flip = I == SDL_GAMEPAD_AXIS_LEFTY || I == SDL_GAMEPAD_AXIS_RIGHTY;
                Owner.InputKey(FInputKeyEventArgs(nullptr, Device, Axes[I], Flip ? -Value : Value, Delta, 1, Now));
            }
            bHadAxes = Active;
            static const FKey Buttons[] = {
                EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Right,
                EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_FaceButton_Top,
                EKeys::Gamepad_Special_Left, EKeys::Invalid, EKeys::Gamepad_Special_Right,
                EKeys::Gamepad_LeftThumbstick, EKeys::Gamepad_RightThumbstick,
                EKeys::Gamepad_LeftShoulder, EKeys::Gamepad_RightShoulder,
                EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right
            };
            static_assert(UE_ARRAY_COUNT(Buttons) == SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1);
            for (int I = 0; I < UE_ARRAY_COUNT(Buttons); ++I)
            {
                if (!Buttons[I].IsValid()) continue;
                const bool Down = Active && SDL_GetGamepadButton(Pad, SDL_GamepadButton(I));
                const uint32 Bit = 1u << I;
                if (Down == !!(Pressed & Bit)) continue;
                Pressed ^= Bit;
                Owner.InputKey(FInputKeyEventArgs(nullptr, Device, Buttons[I], Down ? IE_Pressed : IE_Released, Now));
            }
        }

    public:
        // One per open session. A settings controller can overlap the player's own.
        static TArray<FWindowsPad*>& Sessions()
        {
            static TArray<FWindowsPad*> List;
            return List;
        }

        bool Vibrate(float Low, float High)
        {
            const auto Motor = [](float Level) { return uint16(FMath::RoundToInt(FMath::Clamp(Level, 0.f, 1.f) * 65535.f)); };
            return Pad && SDL_RumbleGamepad(Pad, Motor(Low), Motor(High), Low > 0.f || High > 0.f ? 200 : 0);
        }

        bool BelongsTo(const APaddlePlayerController& Owner) const { return Player.Get() == &Owner; }

        bool Init(APaddlePlayerController* Owner, const TSharedRef<FWindowsPad>& Self)
        {
            Player = Owner;
            const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("ThirdParty/SDL3/SDL3.dll"));
            // GetDllHandle can return a borrowed GetModuleHandle result. Each
            // session needs its own reference until its ticker has stopped.
            Library = ::LoadLibraryExW(*Path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!Library) return false;
#define LOAD_SDL(Name) Name = reinterpret_cast<decltype(Name)>(FPlatformProcess::GetDllExport(Library, TEXT(#Name))); if (!Name) return false;
            PADDLE_SDL_FUNCTIONS(LOAD_SDL)
#undef LOAD_SDL
#undef PADDLE_SDL_FUNCTIONS
            bStarted = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
            if (!bStarted) return false;
            SDL_SetJoystickEventsEnabled(false);
            SDL_SetGamepadEventsEnabled(false);
            Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateSP(Self, &FWindowsPad::Tick));
            Sessions().Add(this);
            return true;
        }

#if WITH_DEV_AUTOMATION_TESTS
        void CheckVirtualPads(FAutomationTestBase& Test)
        {
            // These devices live inside this SDL instance. Never read or change a
            // physical controller in automation, even if the machine has one attached.
#define TEST_API(Name) auto Name = reinterpret_cast<decltype(&::Name)>(FPlatformProcess::GetDllExport(Library, TEXT(#Name))); if (!Name) { Test.AddError(TEXT(#Name)); return; }
            TEST_API(SDL_AttachVirtualJoystick)
            TEST_API(SDL_DetachVirtualJoystick)
            TEST_API(SDL_SetJoystickVirtualButton)
            TEST_API(SDL_SetJoystickVirtualAxis)
            TEST_API(SDL_GetGamepadJoystick)
#undef TEST_API
            auto* Owner = Player.Get();
            for (const uint16 Product : {0x05c4, 0x0ce6})
            {
                SDL_VirtualJoystickDesc Desc{};
                Desc.version = sizeof(Desc);
                Desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
                Desc.vendor_id = 0x054c;
                Desc.product_id = Product;
                Desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
                Desc.nbuttons = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1;
                Desc.name = Product == 0x05c4 ? "DualShock 4" : "DualSense";
                struct FMotors { int32 Calls = 0; uint16 Low = 0, High = 0; } Motors;
                Desc.userdata = &Motors;
                Desc.Rumble = [](void* User, Uint16 Low, Uint16 High)
                {
                    auto& To = *static_cast<FMotors*>(User);
                    To = {To.Calls + 1, Low, High};
                    return true;
                };
                const auto Id = SDL_AttachVirtualJoystick(&Desc);
                if (!Test.TestTrue(TEXT("Attached SDL test pad"), Id != 0)) return;
                SDL_UpdateGamepads();
                Scan(Id);
                if (Test.TestNotNull(TEXT("Recognised virtual PlayStation controller"), Pad))
                {
                    auto* Stick = SDL_GetGamepadJoystick(Pad);
                    // The path the vibration engine uses, down to the driver call.
                    Test.TestTrue(TEXT("The pad accepts vibration"), FPaddlePlayStation::Rumble(*Owner, .5f, .25f));
                    Test.TestTrue(TEXT("Both motors receive their level"), Motors.Calls == 1
                        && FMath::Abs(int32(Motors.Low) - 32768) <= 1 && FMath::Abs(int32(Motors.High) - 16384) <= 1);
                    FPaddlePlayStation::Rumble(*Owner, 0.f, 0.f);
                    Test.TestTrue(TEXT("Zero stops both motors"), Motors.Calls == 2 && !Motors.Low && !Motors.High);
                    FPaddlePlayStation::Rumble(*Owner, 1.f, 1.f);
                    const double Until = FPlatformTime::Seconds() + .3;
                    while (FPlatformTime::Seconds() < Until)
                    {
                        SDL_UpdateGamepads();
                        FPlatformProcess::Sleep(.01f);
                    }
                    Test.TestTrue(TEXT("Vibration ends by itself without further calls"), !Motors.Low && !Motors.High);
                    const auto Poll = [&]
                    {
                        SDL_UpdateGamepads();
                        Dispatch(*Owner, true, 1.f / 120.f);
                        Owner->PostProcessInput(1.f / 120.f, true);
                    };
                    SDL_SetJoystickVirtualButton(Stick, SDL_GAMEPAD_BUTTON_START, true);
                    Poll();
                    Poll();
                    Test.TestTrue(TEXT("Holding Options opens pause once"), Owner->IsFreePlayPaused());
                    SDL_SetJoystickVirtualButton(Stick, SDL_GAMEPAD_BUTTON_START, false);
                    SDL_SetJoystickVirtualAxis(Stick, SDL_GAMEPAD_AXIS_LEFTY, 29000);
                    Poll();
                    Test.TestEqual(TEXT("Stick down selects Change court"), Owner->GetPauseChoice(), 1);
                    SDL_SetJoystickVirtualAxis(Stick, SDL_GAMEPAD_AXIS_LEFTY, 0);
                    Poll();
                    SDL_SetJoystickVirtualAxis(Stick, SDL_GAMEPAD_AXIS_LEFTY, 29000);
                    Poll();
                    Test.TestEqual(TEXT("Next flick selects settings"), Owner->GetPauseChoice(), 2);
                    SDL_SetJoystickVirtualButton(Stick, SDL_GAMEPAD_BUTTON_SOUTH, true);
                    Poll();
                    Test.TestTrue(TEXT("Cross enters settings"), Owner->IsControlsMenuOpen() && !Owner->IsFreePlayPaused());
                    SDL_DetachVirtualJoystick(Id);
                    SDL_UpdateGamepads();
                    Test.TestFalse(TEXT("SDL reports disconnect"), SDL_GamepadConnected(Pad));
                    SDL_CloseGamepad(Pad);
                    Pad = nullptr;
                    Dispatch(*Owner, false, 1.f / 120.f);
                    Test.TestTrue(TEXT("Unplug releases buttons and axes"), !Pressed && !bHadAxes);
                    if (Owner->IsControlsMenuOpen())
                        Owner->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),
                            EKeys::Gamepad_Special_Right, IE_Pressed, FPlatformTime::Cycles64()));
                }
                else SDL_DetachVirtualJoystick(Id);
            }
        }
#endif

        ~FWindowsPad() override
        {
            FTSTicker::GetCoreTicker().RemoveTicker(Handle);
            Sessions().Remove(this);
            if (Pad) ClosePad();
            if (bStarted) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
            if (Library) FPlatformProcess::FreeDllHandle(Library);
        }
    };
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddlePadTest, "PaddleLeague.Practice.PlayStationInput",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddlePadTest::RunTest(const FString& Parameters)
{
    auto* World = AutomationCommon::GetAnyGameWorld();
    auto* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    if (!Player || Player->IsHome() || Player->IsControlsMenuOpen()) return false;
    auto Pad = MakeShared<FWindowsPad>();
    if (!TestTrue(TEXT("Load Windows controller runtime"), Pad->Init(Player, Pad))) return false;
    {
        // A temporary settings controller can be destroyed while the real one
        // is still polling. Its shutdown must leave the first instance usable.
        auto Temporary = MakeShared<FWindowsPad>();
        if (!TestTrue(TEXT("Open overlapping controller session"), Temporary->Init(Player, Temporary))) return false;
    }
    Pad->CheckVirtualPads(*this);
    return true;
}
#endif
#endif

bool FPaddlePlayStation::Rumble(const APaddlePlayerController& Owner, float Low, float High)
{
    bool bSent = false;
#if PLATFORM_WINDOWS
    for (FWindowsPad* Session : FWindowsPad::Sessions())
        if (Session->BelongsTo(Owner)) bSent |= Session->Vibrate(Low, High);
#endif
    return bSent;
}

TSharedPtr<FPaddlePlayStation> FPaddlePlayStation::Start(APaddlePlayerController* Owner)
{
#if PLATFORM_WINDOWS
    if (!FParse::Param(FCommandLine::Get(), TEXT("NoGamepad")) && !FParse::Param(FCommandLine::Get(), TEXT("NoPlayStation")))
    {
        auto Pad = MakeShared<FWindowsPad>();
        if (Pad->Init(Owner, Pad))
        {
            UE_LOG(LogTemp, Display, TEXT("PlayStation controller input ready"));
            return Pad;
        }
        UE_LOG(LogTemp, Warning, TEXT("PlayStation controller input unavailable. Check ThirdParty/SDL3."));
    }
#endif
    return nullptr;
}
