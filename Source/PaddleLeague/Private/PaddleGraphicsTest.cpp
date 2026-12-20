#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/Base64.h"
#include "Misc/CommandLine.h"
#include "Misc/Guid.h"
#include "PaddleCourtStyle.h"
#include "PaddleGameMode.h"
#include "PaddleGraphics.h"
#include "PaddlePlayerController.h"
#include "Tests/AutomationCommon.h"

namespace
{
    // A settings save written by the build before graphics settings (main at 2de0385), by
    // UGameplayStatics::SaveGameToSlot. Its preferences: Distance 700, FOV 95, dead zone 12, ball cam 60, Windowed,
    // 1280x720, render scale 75, 144 FPS in play, 30 FPS idle, VSync on, FPS counter on; Boost and Jump swapped.
    const TCHAR* PreGraphicsSave =
    TEXT("R1ZBUwMAAAAKAgAA+gMAAAUACQAAAGfxqQMSAAAAKytVRTUrUmVsZWFzZS01LjkAAwAAAGMAAAAi1VScvk8mqEYHIZTQgrRhLAAAAKNckWL3S44c")
    TEXT("xxIOo/edIcgsAAAAJA1AzHtO6eCDovmbJ8DA3AAAAADkMtiwDU+JH7d+z6yiSv02CgAAAChDxuFTTSyiho5so4y9F2QAAAAAPMFeN/tI5AbwhAC1")
    TEXT("fnEqJgQAAADtaLDk6UKU9AvaMaJBu0YuKAAAAD90/M+ARLBD3xSRk3MgHRclAAAAtUkrsOlEILu3MgSjYAPkUgMAAABcEOSktUmhWcRAxafu335U")
    TEXT("AAAAAMkxyDncR+ZaF5xEmnyOHD4AAAAAMxvweJhP6uvqhLS5olq5zBQAAAAPODFm4ENNLSfPCYBaqVZpAAAAAJ+L+BL8SnWIDNl8pim9OjgxAAAA")
    TEXT("TOdaexBMcNKYV1ipWiohCw0AAAAYaSnX3UvWHahk4p2EOME8AwAAAHhSocL+Sue//5AXbFX3HVMBAAAA1KOsbsFM7EDti4a3xY9CCQMAAADddeUp")
    TEXT("J0aj4HbSEJ3q3CwjEQAAAF2mQ69HSdN/jj5zmAW7wdkPAAAA7Gwma49Lxx7Z5AujB/xCCQEAAABhPfcN6kc/oumJJ7eaSUEMAQAAAIYYHWCET2Ss")
    TEXT("3tMWqtbH6g0RAQAAWyy8jeBDp1S7/GinYJCifQgAAAC3Bkxb+EpjJHC/W4Dd0PXNDwAAAGhjCOdYTCNrcBs5hJFeJhYVAAAA1rz/nVgBT0mCEiHi")
    TEXT("iKiSPAsAAACs0K7yb0H+mn+qZIb81ib6AQAAAAsfTxelRca06C4/sX2R+9AKAAAAg0r5NWxAWOL1CRijfCQQlikAAABuwY+24kIbi1whU7T+RIgF")
    TEXT("AQAAAAaF4bLCz3NCu/ROpQe6i3UBAAAANon1ZLpCG/2Jcpa6TvrQ1QEAAACB1X1pq0FP5uxRSqootre+fwAAAEJem9hGTb0kqKwShHkXZN9EAAAA")
    TEXT("Ul3aWUhJMhJ4WXi4i+m4cAkAAAAn2A5vlUgJpo2ZkZykDhiQAgAAAOOL1TCCQuqVWbHjpmqw69gBAAAA555/cTpJsOkykbOIB4E4GxgAAACqHB7i")
    TEXT("XkJHr9Rqv4m7qERMAAAAAH4VShOjSeLVPIROjTGe/pgFAAAA/AnEaIZJlXDSrGOJg1GGxAMAAAAuIBOVebKh67rlf/Hyw5CrBQAAALPcfY67R9qA")
    TEXT("okbTn/ZNmJMBAAAAQ4xzkpxNiCm+mz2awJ//bgYAAACWUZar/AjYRY0i17eeVq14AQAAAM2wisveS4znkxNiqGLv6RQAAAAAYgMnwR8KI6s2xx7L")
    TEXT("q18ncQEAAADyCmj7o0vvWbUZqLo9RMhzAgAAAJGG4K9SSQ06O2dzth4t8nwCAAAAvf21LhBNrAGP8zaB2qWTMwUAAABPNZ1QL0nm9rKFSaccYzwH")
    TEXT("AAAAAOq3YqQ6Tpn0H+zBmbLhJIIEAAAAGU0MQ3BJVHFpm2mH5bCQ3w8AAAC9Mv6qFEyVUyVearbd0TIQAQAAAHhWNBJ4VjQSeFY0EnhWNBIFAAAA")
    TEXT("juGvI1hO4UxSwmGNt75TuQsAAAAcG+O27BGf0oWffoXicJlvAQAAAPIVwtzQTLRsoKKTliNtar4CAAAAipkXhOxDwLsZ0bOBIictBxMAAAAASorX")
    TEXT("l0ZY6LUZqLq0Rn1IEgAAAIb4eVUfTDqTewi6gy+5YWMCAAAAUr4vYQtAU9qRTw2RfIWxnwEAAAABU9J5+EGvR+cQz60WXEGXAgAAADZ6I6TJQerK")
    TEXT("+Biij/MbaFgGAAAAdT9OgElLiHAGjNak3LZ+PAUAAAD0SNAeaEwuL6RT0IktEI/xAQAAAPp69fyDQnZQWOapuTItoP9eAAAAp/vSQOVMSEt1Wjiw")
    TEXT("nklOiAoAAAApI6V2tUUjCUHYrpjYai/PBQAAAAdpvF+uQMhVhPFnjj/x/14BAAAA56MEY1lPWQC9IfyMTv0hdwAAAADzerskg09GVsItLx//lq1J")
    TEXT("BQAAAA63UJkXThq0DfrMu9Z/gVcBAAAAEgMnwR4Lc6tFxx4Lcw/HcZ8AAACblUnc503AU4jqVpE5XXxeGwAAAJs1SdznTcBTiOomkTldHF4AAAAA")
    TEXT("+wyCp1lDpyAULFSMUM8jljAAAAAxE+IoI0cfUGT6EIEe2hDqEwAAAN7wxGA0TCaLAXKTqswJ/10BAAAAqYzLi3xJK2RUmHWr4VyHRAEAAAAnwiZU")
    TEXT("skUxSx/tm5smsX8yAgAAAEcunbYDQKjipBh3v5nYxJICAAAATnzngqVDIzPFE2u08w0xlwAAAABA61ZK3BH1EH4005LnasmyAwAAAKrh7ZN1c8oQ")
    TEXT("KIr5TaBXsUkOAAAA7QoxEWFNVS6jmmevLAihxREAAACYveedskXUZ3OdDoxn4+H9BAAAAIhE5wQXh6xLlIaxu8/z+DkAAAAAiETnBBeHrEuUhrG7")
    TEXT("zvP4OQAAAAANkmMnOUt4D7NLbphtZo2oGwAAAC4v94RVwoFBtRxyJiKy3zcDAAAAGlyK5g3Kw0KyQRSw3fLBKCEAAACF0vO3CF4cSnGfay0Uig7F")
    TEXT("CAAAALOyoYERdxKvsrAR4glUIx0GAAAAe0clCQFAPXZz1pGdEbR1CwEAAAAbIYhCxhZIRbJndhoAKnpQAQAAACKsKCz+Rs8VEfAZvQU8KmUBAAAA")
    TEXT("eLvf9uSgULtNuBhAI6/LYA4AAAAqAAAAL1NjcmlwdC9QYWRkbGVMZWFndWUuUGFkZGxlQ29udHJvbGxlclNhdmUAAAkAAABCaW5kaW5ncwAOAAAA")
    TEXT("QXJyYXlQcm9wZXJ0eQABAAAADwAAAFN0cnVjdFByb3BlcnR5AAEAAAAEAAAAS2V5AAEAAAASAAAAL1NjcmlwdC9JbnB1dENvcmUAAAAAAF4EAAAA")
    TEXT("DwAAAAgAAABLZXlOYW1lAA0AAABOYW1lUHJvcGVydHkAAAAAAB0AAAAAGQAAAEdhbWVwYWRfUmlnaHRUcmlnZ2VyQXhpcwAFAAAATm9uZQAIAAAA")
    TEXT("S2V5TmFtZQANAAAATmFtZVByb3BlcnR5AAAAAAAcAAAAABgAAABHYW1lcGFkX0xlZnRUcmlnZ2VyQXhpcwAFAAAATm9uZQAIAAAAS2V5TmFtZQAN")
    TEXT("AAAATmFtZVByb3BlcnR5AAAAAAAbAAAAABcAAABHYW1lcGFkX0xlZnRTdGlja19MZWZ0AAUAAABOb25lAAgAAABLZXlOYW1lAA0AAABOYW1lUHJv")
    TEXT("cGVydHkAAAAAABwAAAAAGAAAAEdhbWVwYWRfTGVmdFN0aWNrX1JpZ2h0AAUAAABOb25lAAgAAABLZXlOYW1lAA0AAABOYW1lUHJvcGVydHkAAAAA")
    TEXT("AB4AAAAAGgAAAEdhbWVwYWRfRmFjZUJ1dHRvbl9Cb3R0b20ABQAAAE5vbmUACAAAAEtleU5hbWUADQAAAE5hbWVQcm9wZXJ0eQAAAAAAGwAAAAAX")
    TEXT("AAAAR2FtZXBhZF9GYWNlQnV0dG9uX1RvcAAFAAAATm9uZQAIAAAAS2V5TmFtZQANAAAATmFtZVByb3BlcnR5AAAAAAAcAAAAABgAAABHYW1lcGFk")
    TEXT("X0ZhY2VCdXR0b25fTGVmdAAFAAAATm9uZQAIAAAAS2V5TmFtZQANAAAATmFtZVByb3BlcnR5AAAAAAAdAAAAABkAAABHYW1lcGFkX0ZhY2VCdXR0")
    TEXT("b25fUmlnaHQABQAAAE5vbmUACAAAAEtleU5hbWUADQAAAE5hbWVQcm9wZXJ0eQAAAAAAGwAAAAAXAAAAR2FtZXBhZF9MZWZ0U3RpY2tfRG93bgAF")
    TEXT("AAAATm9uZQAIAAAAS2V5TmFtZQANAAAATmFtZVByb3BlcnR5AAAAAAAZAAAAABUAAABHYW1lcGFkX0xlZnRTdGlja19VcAAFAAAATm9uZQAIAAAA")
    TEXT("S2V5TmFtZQANAAAATmFtZVByb3BlcnR5AAAAAAAcAAAAABgAAABHYW1lcGFkX1JpZ2h0VGh1bWJzdGljawAFAAAATm9uZQAIAAAAS2V5TmFtZQAN")
    TEXT("AAAATmFtZVByb3BlcnR5AAAAAAAZAAAAABUAAABHYW1lcGFkX0xlZnRTaG91bGRlcgAFAAAATm9uZQAIAAAAS2V5TmFtZQANAAAATmFtZVByb3Bl")
    TEXT("cnR5AAAAAAAaAAAAABYAAABHYW1lcGFkX1JpZ2h0U2hvdWxkZXIABQAAAE5vbmUACAAAAEtleU5hbWUADQAAAE5hbWVQcm9wZXJ0eQAAAAAAGQAA")
    TEXT("AAAVAAAAR2FtZXBhZF9TcGVjaWFsX0xlZnQABQAAAE5vbmUACAAAAEtleU5hbWUADQAAAE5hbWVQcm9wZXJ0eQAAAAAAGwAAAAAXAAAAR2FtZXBh")
    TEXT("ZF9MZWZ0VGh1bWJzdGljawAFAAAATm9uZQAMAAAAUHJlZmVyZW5jZXMADwAAAFN0cnVjdFByb3BlcnR5AAEAAAASAAAAUGFkZGxlUHJlZmVyZW5j")
    TEXT("ZXMAAQAAABUAAAAvU2NyaXB0L1BhZGRsZUxlYWd1ZQAAAAAAFQIAAAAJAAAARGlzdGFuY2UADAAAAEludFByb3BlcnR5AAAAAAAEAAAAALwCAAAM")
    TEXT("AAAARmllbGRPZlZpZXcADAAAAEludFByb3BlcnR5AAAAAAAEAAAAAF8AAAAQAAAARGVhZFpvbmVQZXJjZW50AAwAAABJbnRQcm9wZXJ0eQAAAAAA")
    TEXT("BAAAAAAMAAAAEQAAAEJhbGxDYW1TdGlmZm5lc3MADAAAAEludFByb3BlcnR5AAAAAAAEAAAAADwAAAAMAAAARGlzcGxheU1vZGUADAAAAEludFBy")
    TEXT("b3BlcnR5AAAAAAAEAAAAAAIAAAAMAAAAUmVzb2x1dGlvblgADAAAAEludFByb3BlcnR5AAAAAAAEAAAAAAAFAAAMAAAAUmVzb2x1dGlvblkADAAA")
    TEXT("AEludFByb3BlcnR5AAAAAAAEAAAAANACAAAMAAAAUmVuZGVyU2NhbGUADAAAAEludFByb3BlcnR5AAAAAAAEAAAAAEsAAAAIAAAAR2FtZUZQUwAM")
    TEXT("AAAASW50UHJvcGVydHkAAAAAAAQAAAAAkAAAAAgAAABJZGxlRlBTAAwAAABJbnRQcm9wZXJ0eQAAAAAABAAAAAAeAAAABwAAAGJWU3luYwANAAAA")
    TEXT("Qm9vbFByb3BlcnR5AAAAAAAAAAAAEAkAAABiU2hvd0ZQUwANAAAAQm9vbFByb3BlcnR5AAAAAAAAAAAAEAUAAABOb25lAAUAAABOb25lAAAAAAA=")
        ;

    FString Describe(const Scalability::FQualityLevels& L)
    {
        return FString::Printf(TEXT("view %d aa %d shadow %d gi %d refl %d post %d tex %d fx %d foliage %d shading %d land %d scale %.0f"),
            L.ViewDistanceQuality, L.AntiAliasingQuality, L.ShadowQuality, L.GlobalIlluminationQuality, L.ReflectionQuality,
            L.PostProcessQuality, L.TextureQuality, L.EffectsQuality, L.FoliageQuality, L.ShadingQuality, L.LandscapeQuality,
            L.ResolutionQuality);
    }

    TArray<FKey> DefaultBindings()
    {
        TArray<FKey> Keys;
        for (int32 Index = 0; Index < APaddlePlayerController::ControlCount; ++Index)
        {
            Keys.Add(GetDefault<APaddlePlayerController>()->GetBinding(static_cast<EPaddleControl>(Index)));
        }
        return Keys;
    }

    bool AllGroupsAt(const Scalability::FQualityLevels& L, int32 Level)
    {
        for (int32 Value : {L.ViewDistanceQuality, L.AntiAliasingQuality, L.ShadowQuality, L.GlobalIlluminationQuality,
            L.ReflectionQuality, L.PostProcessQuality, L.TextureQuality, L.EffectsQuality, L.FoliageQuality,
            L.ShadingQuality, L.LandscapeQuality})
        {
            if (Value != Level) return false;
        }
        return true;
    }

    FPaddleGraphicsChoice MakeChoice(EPaddleGraphicsPreset Preset, int32 Grass = -1, int32 Environment = -1)
    {
        FPaddleGraphicsChoice Choice;
        Choice.Preset = static_cast<int32>(Preset);
        Choice.Grass = Grass;
        Choice.Environment = Environment;
        return Choice;
    }

    // Exercise three distinct styles and at least one grass override per case.
    struct FStyleRoles
    {
        EPaddleVisualStyle Active;
        EPaddleVisualStyle Other;
        EPaddleVisualStyle Third;
    };

    FStyleRoles PickRoles(EPaddleVisualStyle Active)
    {
        TArray<EPaddleVisualStyle> Inactive;
        for (int32 Index = 0; Index < PaddleGraphics::StyleCount; ++Index)
        {
            if (Index != static_cast<int32>(Active)) Inactive.Add(static_cast<EPaddleVisualStyle>(Index));
        }
        check(Inactive.Num() >= 2);
        if (!PaddleGraphics::HasGrass(Active) && !PaddleGraphics::HasGrass(Inactive[0]) && PaddleGraphics::HasGrass(Inactive[1]))
        {
            Inactive.Swap(0, 1);
        }
        return {Active, Inactive[0], Inactive[1]};
    }

    // What every graphics change must leave alone: video, frame caps, camera and controller settings.
    bool SameNonGraphics(const FPaddlePreferences& A, const FPaddlePreferences& B)
    {
        return A.Distance == B.Distance && A.FieldOfView == B.FieldOfView && A.DeadZonePercent == B.DeadZonePercent
            && A.BallCamStiffness == B.BallCamStiffness && A.DisplayMode == B.DisplayMode && A.ResolutionX == B.ResolutionX
            && A.ResolutionY == B.ResolutionY && A.RenderScale == B.RenderScale && A.GameFPS == B.GameFPS
            && A.IdleFPS == B.IdleFPS && A.bVSync == B.bVSync && A.bShowFPS == B.bShowFPS && A.VisualStyle == B.VisualStyle;
    }

    // A choice with every override this style allows, so it differs from all presets.
    FPaddleGraphicsChoice FullCustom(EPaddleVisualStyle Style, EPaddleGraphicsPreset Preset)
    {
        FPaddleGraphicsChoice Choice;
        Choice.SelectPreset(Preset);
        const int32 Level = Preset == EPaddleGraphicsPreset::Performance ? 2 : 0;
        Choice.SetEnvironment(Level);
        if (PaddleGraphics::HasGrass(Style)) Choice.SetGrass(Level, Style);
        return Choice;
    }
}

// The pure model: presets, overrides, Custom, repair of bad data and the mapping to engine scalability.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleGraphicsModelTest, "PaddleLeague.Settings.GraphicsModel",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleGraphicsModelTest::RunTest(const FString& Parameters)
{
    using namespace PaddleGraphics;
    constexpr EPaddleVisualStyle Stadium = EPaddleVisualStyle::Stadium;
    constexpr EPaddleVisualStyle Classic = EPaddleVisualStyle::Classic;
    constexpr EPaddleVisualStyle Alpine = EPaddleVisualStyle::AlpineDusk;

    // Section 3.2's table.
    const FPaddleGraphicsDetail Performance = GetPresetDetail(EPaddleGraphicsPreset::Performance);
    const FPaddleGraphicsDetail Balanced = GetPresetDetail(EPaddleGraphicsPreset::Balanced);
    const FPaddleGraphicsDetail Quality = GetPresetDetail(EPaddleGraphicsPreset::Quality);
    TestTrue(TEXT("Performance is Low everywhere"), Performance.Shadows == 0 && Performance.Reflections == 0
        && Performance.Grass == 0 && Performance.Environment == 0 && Performance.Effects == 0);
    TestTrue(TEXT("Balanced is Medium with High effects"), Balanced.Shadows == 1 && Balanced.Reflections == 1
        && Balanced.Grass == 1 && Balanced.Environment == 1 && Balanced.Effects == 2);
    TestTrue(TEXT("Quality is High everywhere, the style default"), Quality == FPaddleGraphicsDetail());
    TestEqual(TEXT("Preset names"), FString(GetPresetName(EPaddleGraphicsPreset::Balanced)), FString(TEXT("Balanced")));
    TestEqual(TEXT("Custom name"), FString(GetPresetName(EPaddleGraphicsPreset::Custom)), FString(TEXT("Custom")));
    TestTrue(TEXT("Stadium and Breakwater have grass"), HasGrass(Stadium) && HasGrass(EPaddleVisualStyle::Breakwater) && !HasGrass(Classic) && !HasGrass(Alpine));

    // A new choice is Quality without overrides.
    FPaddleGraphicsChoice Choice;
    TestTrue(TEXT("Default choice is Quality"), Choice.GetShownPreset() == EPaddleGraphicsPreset::Quality && !Choice.IsCustom());

    // Overrides make it Custom; the base preset is kept underneath.
    Choice.SelectPreset(EPaddleGraphicsPreset::Balanced);
    TestTrue(TEXT("Grass override on Stadium"), Choice.SetGrass(0, Stadium));
    TestTrue(TEXT("An override shows Custom"), Choice.GetShownPreset() == EPaddleGraphicsPreset::Custom);
    TestTrue(TEXT("The base preset stays"), Choice.GetPreset() == EPaddleGraphicsPreset::Balanced);
    TestTrue(TEXT("Environment override"), Choice.SetEnvironment(2));
    FPaddleGraphicsDetail Resolved = Resolve(Choice, Stadium);
    TestTrue(TEXT("Overrides resolve, the rest follows Balanced"), Resolved.Grass == 0 && Resolved.Environment == 2
        && Resolved.Shadows == 1 && Resolved.Reflections == 1 && Resolved.Effects == 2);
    // The two overrides are independent.
    TestTrue(TEXT("Grass back to the preset's level"), Choice.SetGrass(1, Stadium));
    TestTrue(TEXT("Clears only grass"), Choice.Grass == -1 && Choice.Environment == 2 && Choice.IsCustom());
    TestTrue(TEXT("Environment back to the preset's level"), Choice.SetEnvironment(1));
    TestTrue(TEXT("Matching the preset again is no longer Custom"), !Choice.IsCustom()
        && Choice.GetShownPreset() == EPaddleGraphicsPreset::Balanced);
    // Reselecting a preset clears overrides.
    Choice.SetGrass(2, Stadium);
    Choice.SetEnvironment(0);
    Choice.SelectPreset(EPaddleGraphicsPreset::Performance);
    TestTrue(TEXT("Selecting a preset clears overrides"), Choice == MakeChoice(EPaddleGraphicsPreset::Performance));
    Choice.SelectPreset(EPaddleGraphicsPreset::Custom);
    TestTrue(TEXT("Custom can't be selected as a preset"), Choice.GetPreset() == EPaddleGraphicsPreset::Performance);
    // Painted courts do not have grass; bad levels are refused.
    TestFalse(TEXT("No grass override for Classic"), Choice.SetGrass(2, Classic));
    TestFalse(TEXT("No grass override for Alpine Dusk"), Choice.SetGrass(2, Alpine));
    TestFalse(TEXT("Grass level 3 refused"), Choice.SetGrass(3, Stadium));
    TestFalse(TEXT("Environment level -1 refused"), Choice.SetEnvironment(-1));
    TestTrue(TEXT("Refused changes leave the choice alone"), Choice == MakeChoice(EPaddleGraphicsPreset::Performance));
    TestEqual(TEXT("Classic's grass follows the preset even with a stray override"),
        static_cast<int32>(Resolve(MakeChoice(EPaddleGraphicsPreset::Performance, 2), Classic).Grass), 0);

    // Repair of damaged or foreign data.
    FPaddleGraphicsChoice Bad = MakeChoice(static_cast<EPaddleGraphicsPreset>(7), 9, -3);
    Bad.Clamp(Stadium);
    TestTrue(TEXT("Unknown preset and out-of-range overrides become Quality"), Bad == FPaddleGraphicsChoice());
    Bad = MakeChoice(EPaddleGraphicsPreset::Custom, 0, 0);
    Bad.Clamp(Stadium);
    TestTrue(TEXT("Custom saved as a base preset becomes Quality, valid overrides stay"),
        Bad == MakeChoice(EPaddleGraphicsPreset::Quality, 0, 0));
    Bad = MakeChoice(EPaddleGraphicsPreset::Balanced, 1, 1);
    Bad.Clamp(Stadium);
    TestTrue(TEXT("Overrides equal to the preset are dropped"), Bad == MakeChoice(EPaddleGraphicsPreset::Balanced));
    Bad = MakeChoice(EPaddleGraphicsPreset::Quality, 0, 1);
    Bad.Clamp(Alpine);
    TestTrue(TEXT("Grass is dropped for a style without grass"), Bad == MakeChoice(EPaddleGraphicsPreset::Quality, -1, 1));

    FPaddlePreferences Preferences;
    TestEqual(TEXT("A new player has no chosen style"), Preferences.VisualStyle, FPaddlePreferences::NoStyleChosen);
    TestEqual(TEXT("One graphics choice per style"), Preferences.Graphics.Num(), StyleCount);
    Preferences.VisualStyle = StyleCount;
    Preferences.Graphics = {MakeChoice(EPaddleGraphicsPreset::Performance)};
    Preferences.Clamp();
    TestEqual(TEXT("An unknown style is forgotten"), Preferences.VisualStyle, FPaddlePreferences::NoStyleChosen);
    TestTrue(TEXT("Missing styles are added at Quality, saved ones kept"), Preferences.Graphics.Num() == StyleCount
        && Preferences.Graphics[0] == MakeChoice(EPaddleGraphicsPreset::Performance)
        && Preferences.Graphics[1] == FPaddleGraphicsChoice() && Preferences.Graphics[2] == FPaddleGraphicsChoice());
    Preferences.Graphics = {MakeChoice(EPaddleGraphicsPreset::Balanced), MakeChoice(EPaddleGraphicsPreset::Performance), FPaddleGraphicsChoice()};
    Preferences.VisualStyle = 2;
    Preferences.Clamp();
    TestTrue(TEXT("A three-court save retains its selection and adds Breakwater at Quality"),
        Preferences.VisualStyle == 2 && Preferences.Graphics.Num() == StyleCount
        && Preferences.Graphics[0] == MakeChoice(EPaddleGraphicsPreset::Balanced)
        && Preferences.Graphics[1] == MakeChoice(EPaddleGraphicsPreset::Performance)
        && Preferences.Graphics[3] == FPaddleGraphicsChoice());
    Preferences.Graphics.SetNum(4);
    Preferences.VisualStyle = 3;
    Preferences.Clamp();
    TestTrue(TEXT("Existing players retain Breakwater and get three new Quality defaults"),
        Preferences.VisualStyle == 3 && Preferences.Graphics.Num() == StyleCount
        && Preferences.Graphics[4] == FPaddleGraphicsChoice() && Preferences.Graphics[5] == FPaddleGraphicsChoice()
        && Preferences.Graphics[6] == FPaddleGraphicsChoice());
    Preferences.Graphics.SetNum(7);
    Preferences.Graphics[6] = MakeChoice(EPaddleGraphicsPreset::Performance);
    Preferences.VisualStyle = 6;
    Preferences.Clamp();
    TestTrue(TEXT("A seven-style save keeps Pocket League and its preset"),
        Preferences.VisualStyle == 6 && Preferences.Graphics[6] == MakeChoice(EPaddleGraphicsPreset::Performance));
    for (int32 Slot = 7; Slot < StyleCount; ++Slot)
        TestTrue(TEXT("New venues default to Quality"), Preferences.Graphics[Slot] == FPaddleGraphicsChoice());
    Preferences.Graphics.Init(MakeChoice(EPaddleGraphicsPreset::Balanced), StyleCount + 2);
    Preferences.Clamp();
    TestEqual(TEXT("Extra entries are trimmed"), Preferences.Graphics.Num(), StyleCount);
    Preferences.Graphics.Reset();
    TestTrue(TEXT("Reading a missing entry gives Quality"), Preferences.GetGraphics(Alpine) == FPaddleGraphicsChoice()
        && const_cast<const FPaddlePreferences&>(Preferences).GetGraphics(Classic) == FPaddleGraphicsChoice());
    Preferences.VisualStyle = static_cast<int32>(Alpine);
    Preferences.Clamp();
    TestEqual(TEXT("A known style is kept"), Preferences.VisualStyle, static_cast<int32>(Alpine));

    // Engine scalability. The render scale comes from Current and never changes.
    Scalability::FQualityLevels Current;
    Current.SetFromSingleQualityLevel(0);
    Current.ResolutionQuality = 67.f;
    const Scalability::FQualityLevels High = ToQualityLevels(FPaddleGraphicsChoice(), Classic, Current);
    TestTrue(TEXT("Quality is engine level 3 in every group: ") + Describe(High), AllGroupsAt(High, 3));
    TestEqual(TEXT("Quality keeps the render scale"), High.ResolutionQuality, 67.f);
    const Scalability::FQualityLevels Low = ToQualityLevels(MakeChoice(EPaddleGraphicsPreset::Performance), Classic, Current);
    TestTrue(TEXT("Performance is engine level 1, never 0, so car and ball keep shadows: ") + Describe(Low), AllGroupsAt(Low, 1));
    TestEqual(TEXT("Performance keeps the render scale"), Low.ResolutionQuality, 67.f);
    const Scalability::FQualityLevels Mid = ToQualityLevels(MakeChoice(EPaddleGraphicsPreset::Balanced), Stadium, Current);
    TestTrue(TEXT("Balanced: Medium groups at 2, effects and post at 3: ") + Describe(Mid), Mid.ShadowQuality == 2
        && Mid.ReflectionQuality == 2 && Mid.FoliageQuality == 2 && Mid.ViewDistanceQuality == 2 && Mid.EffectsQuality == 3
        && Mid.PostProcessQuality == 3 && Mid.AntiAliasingQuality == 2 && Mid.TextureQuality == 2 && Mid.ShadingQuality == 2);
    const Scalability::FQualityLevels Custom = ToQualityLevels(MakeChoice(EPaddleGraphicsPreset::Performance, 2, 1), Stadium, Current);
    TestTrue(TEXT("Grass drives foliage, environment drives view distance: ") + Describe(Custom), Custom.FoliageQuality == 3
        && Custom.ViewDistanceQuality == 2 && Custom.ShadowQuality == 1 && Custom.AntiAliasingQuality == 1);
    const Scalability::FQualityLevels NoGrass = ToQualityLevels(MakeChoice(EPaddleGraphicsPreset::Performance, 2, 1), Classic, Current);
    TestEqual(TEXT("A grass override has no effect on Classic"), NoGrass.FoliageQuality, 1);
    Bad = MakeChoice(static_cast<EPaddleGraphicsPreset>(-4), 7, 7);
    TestTrue(TEXT("Damaged data maps to Quality"), AllGroupsAt(ToQualityLevels(Bad, Stadium, Current), 3));

    // Saves store styles and presets as numbers. Renumbering would hand one style's settings to another.
    TestTrue(TEXT("Style numbers are fixed: Stadium 0, Classic 1, Alpine Dusk 2, Breakwater 3"),
        static_cast<int32>(Stadium) == 0 && static_cast<int32>(Classic) == 1 && static_cast<int32>(Alpine) == 2
        && static_cast<int32>(EPaddleVisualStyle::Breakwater) == 3
        && static_cast<int32>(EPaddleVisualStyle::Cove) == 4 && static_cast<int32>(EPaddleVisualStyle::Glasshouse) == 5
        && static_cast<int32>(EPaddleVisualStyle::PocketLeague) == 6
        && static_cast<int32>(EPaddleVisualStyle::Soundcheck) == 7
        && static_cast<int32>(EPaddleVisualStyle::BlueHour) == 8
        && static_cast<int32>(EPaddleVisualStyle::Kiln) == 9
        && static_cast<int32>(EPaddleVisualStyle::PaperValley) == 10
        && static_cast<int32>(EPaddleVisualStyle::NightMail) == 11
        && static_cast<int32>(EPaddleVisualStyle::Totality) == 12 && StyleCount == 13);
    TestTrue(TEXT("Preset numbers are fixed: Performance 0, Balanced 1, Quality 2, Custom 3"),
        static_cast<int32>(EPaddleGraphicsPreset::Performance) == 0 && static_cast<int32>(EPaddleGraphicsPreset::Balanced) == 1
        && static_cast<int32>(EPaddleGraphicsPreset::Quality) == 2 && static_cast<int32>(EPaddleGraphicsPreset::Custom) == 3);

    // Every style in turn as the one on screen: the roles the controller tests use, the saved entries, overrides,
    // preset switches and repair, with nothing assumed about which style is the default.
    for (int32 ActiveIndex = 0; ActiveIndex < StyleCount; ++ActiveIndex)
    {
        const EPaddleVisualStyle Active = static_cast<EPaddleVisualStyle>(ActiveIndex);
        const FString Name = PaddleStyle::GetName(Active);
        EPaddleVisualStyle Parsed = EPaddleVisualStyle::Count;
        TestTrue(Name + TEXT(": display and launch names resolve to the same style"),
            PaddleStyle::Parse(Name, Parsed) && Parsed == Active
            && PaddleStyle::Parse(Name.Replace(TEXT(" "), TEXT("")), Parsed) && Parsed == Active);
        const FStyleRoles Roles = PickRoles(Active);
        TestTrue(Name + TEXT(": active, other and third are the three different styles"), Roles.Other != Active
            && Roles.Third != Active && Roles.Other != Roles.Third);
        TestTrue(Name + TEXT(": the roles exercise the grass override"), HasGrass(Active) || HasGrass(Roles.Other));

        // Each style has its own entry. Writing one leaves the other entries alone.
        FPaddlePreferences P;
        P.GetGraphics(Roles.Other) = FullCustom(Roles.Other, EPaddleGraphicsPreset::Performance);
        P.GetGraphics(Roles.Third) = MakeChoice(EPaddleGraphicsPreset::Balanced);
        const FPaddlePreferences Before = P;
        P.GetGraphics(Active) = FullCustom(Active, EPaddleGraphicsPreset::Balanced);
        TestTrue(Name + TEXT(": writing the active entry keeps the others"), P.GetGraphics(Roles.Other) == Before.GetGraphics(Roles.Other)
            && P.GetGraphics(Roles.Third) == Before.GetGraphics(Roles.Third));
        TestTrue(Name + TEXT(": the active entry sits at its style's number"), P.Graphics[ActiveIndex] == FullCustom(Active, EPaddleGraphicsPreset::Balanced));
        TestTrue(Name + TEXT(": graphics never touch other preferences"), SameNonGraphics(P, FPaddlePreferences()));

        // Overrides make it Custom; a preset switch clears every override, grass included.
        FPaddleGraphicsChoice StyleChoice = FullCustom(Active, EPaddleGraphicsPreset::Quality);
        TestTrue(Name + TEXT(": overrides show Custom"), StyleChoice.GetShownPreset() == EPaddleGraphicsPreset::Custom);
        TestEqual(Name + TEXT(": grass override only where there is grass"), StyleChoice.Grass >= 0, HasGrass(Active));
        for (EPaddleGraphicsPreset Preset : {EPaddleGraphicsPreset::Performance, EPaddleGraphicsPreset::Balanced, EPaddleGraphicsPreset::Quality})
        {
            FPaddleGraphicsChoice Switched = StyleChoice;
            Switched.SelectPreset(Preset);
            TestTrue(Name + TEXT(": switching to ") + GetPresetName(Preset) + TEXT(" clears the overrides"), Switched == MakeChoice(Preset));
        }

        // Repair: an incomplete or damaged entry becomes valid for this style, keeping what is valid.
        FPaddleGraphicsChoice Damaged = MakeChoice(EPaddleGraphicsPreset::Performance, 2, 2);
        Damaged.Clamp(Active);
        TestTrue(Name + TEXT(": repair keeps a valid grass override only with grass"),
            Damaged == MakeChoice(EPaddleGraphicsPreset::Performance, HasGrass(Active) ? 2 : -1, 2));
        Damaged = MakeChoice(static_cast<EPaddleGraphicsPreset>(EPaddleGraphicsPreset::Custom), 5, -7);
        Damaged.Clamp(Active);
        TestTrue(Name + TEXT(": repair of unusable data gives Quality"), Damaged == FPaddleGraphicsChoice());
        FPaddlePreferences Short;
        Short.Graphics = {MakeChoice(EPaddleGraphicsPreset::Balanced)};
        Short.VisualStyle = ActiveIndex;
        Short.Clamp();
        TestTrue(Name + TEXT(": an incomplete save gets Quality for the missing styles and keeps the chosen style"),
            Short.Graphics.Num() == StyleCount && Short.Graphics[0] == MakeChoice(EPaddleGraphicsPreset::Balanced)
            && Short.Graphics[1] == FPaddleGraphicsChoice() && Short.Graphics[2] == FPaddleGraphicsChoice()
            && Short.VisualStyle == ActiveIndex);

        // Engine levels never take the render scale.
        TestEqual(Name + TEXT(": the engine levels keep the render scale"),
            ToQualityLevels(FullCustom(Active, EPaddleGraphicsPreset::Performance), Active, Current).ResolutionQuality, 67.f);
    }
    return true;
}

// Saving, loading, migration, restarts, Restore defaults and applying to the engine, through the player controller.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleGraphicsTest, "PaddleLeague.Settings.Graphics",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleGraphicsTest::RunTest(const FString& Parameters)
{
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddlePlayerController* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    if (!TestNotNull(TEXT("Local player"), Player)) return false;
    UGameUserSettings* Settings = GEngine->GetGameUserSettings();
    if (!TestNotNull(TEXT("User settings"), Settings)) return false;

    const FPaddlePreferences OriginalPreferences = Player->Preferences;
    const TArray<FKey> OriginalBindings = Player->Bindings;
    const FString OriginalSlot = Player->BindingsSlot;
    const int32 Section = Player->MenuSection;
    const Scalability::FQualityLevels OriginalLevels = Scalability::GetQualityLevels();
    const Scalability::FQualityLevels OriginalSettingsLevels = Settings->ScalabilityQuality;
    const float OriginalMaxFPS = GEngine->GetMaxFPS();
    const float OriginalLimit = Settings->GetFrameRateLimit();
    const bool bLive = Player->CanApplyGraphics();
    Player->BindingsSlot = TEXT("PaddleGraphicsTest-") + FGuid::NewGuid().ToString();
    FPaddlePreferences& P = Player->Preferences;

    const EPaddleVisualStyle Active = Player->GetActiveVisualStyle();
    const auto* Game = World->GetAuthGameMode<APaddleGameMode>();
    TestTrue(TEXT("A fresh session starts in Stadium at Quality"), Active == EPaddleVisualStyle::Stadium
        && Game && Game->GetStyle() && Game->GetStyle()->GetDetail() == FPaddleGraphicsDetail());
    const FStyleRoles Roles = PickRoles(Active);
    const EPaddleVisualStyle Other = Roles.Other;
    const int32 OtherIndex = static_cast<int32>(Other);
    const int32 ThirdIndex = static_cast<int32>(Roles.Third);
    AddInfo(FString::Printf(TEXT("Active %s, other %s, third %s"), PaddleStyle::GetName(Active), PaddleStyle::GetName(Other),
        PaddleStyle::GetName(Roles.Third)));

    // 1. Migration: a save from before graphics settings loads every old preference unchanged, Quality everywhere.
    TArray<uint8> OldBytes;
    if (TestTrue(TEXT("Decode the old save"), FBase64::Decode(FString(PreGraphicsSave), OldBytes))
        && TestTrue(TEXT("Write the old save"), UGameplayStatics::SaveDataToSlot(OldBytes, Player->BindingsSlot, 0)))
    {
        P = {};
        Player->Bindings = DefaultBindings();
        Player->LoadSettings();
        TestTrue(TEXT("Old camera scale and switch converted once"), P.Distance == 340 && P.FieldOfView == 95 && P.DeadZonePercent == 12
            && P.CameraHeight == 120 && P.TransitionSpeed == 15 && P.BallCamStiffness == 50);
        TestTrue(TEXT("Old video settings kept"), P.DisplayMode == 2 && P.RenderScale == 75 && P.GameFPS == 144
            && P.IdleFPS == 30 && P.bVSync && P.bShowFPS);
        // The fixture was saved with Boost on X / Square and Jump on B / Circle; it must not follow later default changes.
        TestTrue(TEXT("Old bindings kept"), Player->GetBinding(EPaddleControl::Boost) == EKeys::Gamepad_FaceButton_Left
            && Player->GetBinding(EPaddleControl::Jump) == EKeys::Gamepad_FaceButton_Right);
        TestEqual(TEXT("No style chosen yet: the build's default stays"), P.VisualStyle, FPaddlePreferences::NoStyleChosen);
        TestTrue(TEXT("Every style starts at Quality"), P.Graphics == FPaddlePreferences().Graphics);
        // Saving the migrated settings keeps the old fields too.
        TestTrue(TEXT("Save the migrated settings"), Player->SetGraphicsChoice(Active, FPaddleGraphicsChoice()));
        P = {};
        Player->LoadSettings();
        TestTrue(TEXT("Migrated save round-trips"), P.Distance == 340 && P.RenderScale == 75 && P.GameFPS == 144 && P.bShowFPS);
    }

    // 2. Each style remembers its own choice; choosing for another style doesn't touch the one on screen.
    P.VisualStyle = OtherIndex;
    const FPaddleGraphicsChoice ActiveChoice = []
    {
        FPaddleGraphicsChoice C;
        C.SelectPreset(EPaddleGraphicsPreset::Balanced);
        C.SetEnvironment(2);
        return C;
    }();
    FPaddleGraphicsChoice OtherChoice;
    OtherChoice.SelectPreset(EPaddleGraphicsPreset::Performance);
    if (PaddleGraphics::HasGrass(Other)) OtherChoice.SetGrass(2, Other);
    const float MaxFPSBefore = GEngine->GetMaxFPS();
    const float LimitBefore = Settings->GetFrameRateLimit();
    const Scalability::FQualityLevels LevelsBefore = Scalability::GetQualityLevels();
    const FPaddlePreferences BeforeChoices = P;
    const TArray<FKey> BindingsBefore = Player->Bindings;
    TestTrue(TEXT("Save the other style's choice"), Player->SetGraphicsChoice(Other, OtherChoice));
    TestTrue(TEXT("Another style's choice doesn't change the picture"), Scalability::GetQualityLevels().ShadowQuality == LevelsBefore.ShadowQuality
        && Scalability::GetQualityLevels().ViewDistanceQuality == LevelsBefore.ViewDistanceQuality);
    TestTrue(TEXT("Save the active style's choice"), Player->SetGraphicsChoice(Active, ActiveChoice));
    if (bLive)
    {
        const Scalability::FQualityLevels Applied = Scalability::GetQualityLevels();
        TestTrue(TEXT("The active choice reaches the engine: ") + Describe(Applied), Applied.ShadowQuality == 2
            && Applied.ReflectionQuality == 2 && Applied.ViewDistanceQuality == 3 && Applied.EffectsQuality == 3
            && Applied.AntiAliasingQuality == 2);
        TestEqual(TEXT("The engine keeps the render scale"), Applied.ResolutionQuality, 75.f);
        TestTrue(TEXT("User settings hold the same levels, so ApplySettings can't undo them"),
            Settings->ScalabilityQuality.ShadowQuality == 2 && Settings->ScalabilityQuality.ViewDistanceQuality == 3);
        // Re-applying video settings keeps them.
        Player->ApplyVideo(false);
        TestEqual(TEXT("Applying video again keeps the preset"), Scalability::GetQualityLevels().ShadowQuality, 2);
    }
    TestEqual(TEXT("The style detail follows the choice"), static_cast<int32>(Player->GetWorld()->GetAuthGameMode<APaddleGameMode>()
        ->GetStyle()->GetDetail().Environment), 2);

    // Every preset leaves the frame caps alone.
    for (EPaddleGraphicsPreset Preset : {EPaddleGraphicsPreset::Performance, EPaddleGraphicsPreset::Quality, EPaddleGraphicsPreset::Balanced})
    {
        FPaddleGraphicsChoice C;
        C.SelectPreset(Preset);
        Player->SetGraphicsChoice(Active, C);
        if (bLive)
        {
            TestEqual(FString::Printf(TEXT("%s level reaches the engine"), PaddleGraphics::GetPresetName(Preset)),
                Scalability::GetQualityLevels().ShadowQuality, static_cast<int32>(Preset) + 1);
        }
        TestEqual(TEXT("Presets never move the frame cap"), GEngine->GetMaxFPS(), MaxFPSBefore);
        TestEqual(TEXT("Presets never move the frame rate limit"), Settings->GetFrameRateLimit(), LimitBefore);
        TestEqual(TEXT("Presets never move the render scale"), Scalability::GetQualityLevels().ResolutionQuality,
            bLive ? 75.f : LevelsBefore.ResolutionQuality);
    }
    Player->SetGraphicsChoice(Active, ActiveChoice);
    TestTrue(TEXT("Graphics choices leave video, frame caps, camera and the chosen style alone"), SameNonGraphics(P, BeforeChoices));
    TestTrue(TEXT("Graphics choices leave the controller bindings alone"), Player->Bindings == BindingsBefore);

    // 3. Two restarts: the choices, the chosen style and every other preference load back each time.
    FPaddlePreferences Expected = P;
    for (int32 Restart = 1; Restart <= 2; ++Restart)
    {
        P = {};
        Player->LoadSettings();
        TestTrue(FString::Printf(TEXT("Restart %d keeps every style's choice"), Restart), P.Graphics == Expected.Graphics);
        TestTrue(FString::Printf(TEXT("Restart %d keeps the active style's custom choice"), Restart),
            P.GetGraphics(Active) == ActiveChoice && P.GetGraphics(Active).GetShownPreset() == EPaddleGraphicsPreset::Custom);
        TestTrue(FString::Printf(TEXT("Restart %d keeps the other style's choice"), Restart), P.GetGraphics(Other) == OtherChoice);
        TestEqual(FString::Printf(TEXT("Restart %d keeps the chosen style"), Restart), P.VisualStyle, OtherIndex);
        TestTrue(FString::Printf(TEXT("Restart %d keeps the other preferences"), Restart), P.Distance == Expected.Distance
            && P.RenderScale == Expected.RenderScale && P.GameFPS == Expected.GameFPS && P.bShowFPS == Expected.bShowFPS);
        // Something changes between restarts, as a player would.
        if (Restart == 1)
        {
            FPaddleGraphicsChoice Third;
            Third.SelectPreset(EPaddleGraphicsPreset::Balanced);
            TestTrue(TEXT("Save a third style's choice"), Player->SetGraphicsChoice(static_cast<EPaddleVisualStyle>(ThirdIndex), Third));
            Expected.Graphics[ThirdIndex] = Third;
        }
    }
    TestTrue(TEXT("The last change survived the second restart"),
        P.Graphics[ThirdIndex].GetPreset() == EPaddleGraphicsPreset::Balanced);
    // BeginPlay applies video settings right after loading them.
    Player->ApplyVideo(false);
    if (bLive)
    {
        TestEqual(TEXT("The loaded choice is applied at startup"), Scalability::GetQualityLevels().ViewDistanceQuality, 3);
        TestEqual(TEXT("with the loaded preset underneath"), Scalability::GetQualityLevels().ShadowQuality, 2);
    }

    // 4. Video > Restore defaults: the style on screen goes back to Quality, the chosen style and other styles stay.
    const FPaddlePreferences BeforeRestore = P;
    Player->SelectMenuSection(3);
    Player->ActivateMenuRow(APaddlePlayerController::ControlCount);
    TestEqual(TEXT("Restore defaults feedback"), Player->GetMenuFeedback(), FString(TEXT("Defaults restored")));
    TestTrue(TEXT("Restore defaults sets the active style to Quality"), P.GetGraphics(Active) == FPaddleGraphicsChoice());
    TestTrue(TEXT("Restore defaults keeps the other styles"), P.GetGraphics(Other) == OtherChoice
        && P.Graphics[ThirdIndex].GetPreset() == EPaddleGraphicsPreset::Balanced);
    TestEqual(TEXT("Restore defaults keeps the chosen style"), P.VisualStyle, OtherIndex);
    TestTrue(TEXT("Restore defaults restores fullscreen native at 100%, 200/60 caps, VSync and counter off"),
        P.DisplayMode == 0 && P.ResolutionX == 0 && P.ResolutionY == 0 && P.RenderScale == 100
        && P.GameFPS == 200 && P.IdleFPS == 60 && !P.bVSync && !P.bShowFPS);
    P = {};
    Player->LoadSettings();
    TestTrue(TEXT("Video reset persists while retaining inactive choices"), P.GetGraphics(Active) == FPaddleGraphicsChoice()
        && P.GetGraphics(Other) == OtherChoice && P.Graphics[ThirdIndex].GetPreset() == EPaddleGraphicsPreset::Balanced
        && P.VisualStyle == OtherIndex && P.GameFPS == 200 && P.IdleFPS == 60 && P.RenderScale == 100
        && P.DisplayMode == 0 && !P.bVSync && !P.bShowFPS);
    TestTrue(TEXT("Video defaults keep camera and controller settings"), P.Distance == BeforeRestore.Distance
        && P.FieldOfView == BeforeRestore.FieldOfView && P.DeadZonePercent == BeforeRestore.DeadZonePercent
        && P.BallCamStiffness == BeforeRestore.BallCamStiffness && Player->Bindings == BindingsBefore);
    if (bLive) TestTrue(TEXT("Quality reaches the engine after Restore defaults"), AllGroupsAt(Scalability::GetQualityLevels(), 3));
    const FString Scope = bLive ? TEXT("Engine scalability checked: ") + Describe(Scalability::GetQualityLevels())
        : FString(TEXT("Editor viewport: only the saved choices and the style detail were checked"));
    AddInfo(Scope);
    UE_LOG(LogTemp, Display, TEXT("PaddleLeague.Settings.Graphics: %s"), *Scope);
    // The Camera tab's reset leaves graphics alone.
    Player->SetGraphicsChoice(Active, ActiveChoice);
    Player->SelectMenuSection(APaddlePlayerController::CameraTab);
    Player->ActivateMenuRow(APaddlePlayerController::ControlCount);
    TestTrue(TEXT("Camera reset keeps graphics"), P.GetGraphics(Active) == ActiveChoice);

    // 5. A damaged save is repaired on load, with everything valid kept.
    auto* Damaged = NewObject<UPaddleControllerSave>();
    Damaged->Bindings = DefaultBindings();
    Damaged->Preferences.FieldOfView = 100;
    Damaged->Preferences.VisualStyle = 42;
    Damaged->Preferences.Graphics = {MakeChoice(static_cast<EPaddleGraphicsPreset>(12), 5, -9),
        MakeChoice(EPaddleGraphicsPreset::Performance, 2, 2)};
    TestTrue(TEXT("Write a damaged save"), UGameplayStatics::SaveGameToSlot(Damaged, Player->BindingsSlot, 0));
    P = {};
    Player->LoadSettings();
    TestEqual(TEXT("Damaged save keeps valid fields"), P.FieldOfView, 100);
    TestEqual(TEXT("Unknown style is forgotten"), P.VisualStyle, FPaddlePreferences::NoStyleChosen);
    TestEqual(TEXT("Missing styles are added"), P.Graphics.Num(), PaddleGraphics::StyleCount);
    TestTrue(TEXT("Damaged entry becomes Quality"), P.Graphics[0] == FPaddleGraphicsChoice());
    TestTrue(TEXT("Valid entry is kept; a grass override only where the style has grass"),
        P.Graphics[1] == MakeChoice(EPaddleGraphicsPreset::Performance, PaddleGraphics::HasGrass(static_cast<EPaddleVisualStyle>(1)) ? 2 : -1, 2));
    TestTrue(TEXT("Missing entry is Quality"), P.Graphics[2] == FPaddleGraphicsChoice());
    TestFalse(TEXT("A style outside the enum is refused"), Player->SetGraphicsChoice(EPaddleVisualStyle::Count, FPaddleGraphicsChoice()));

    // Put everything back.
    UGameplayStatics::DeleteGameInSlot(Player->BindingsSlot, 0);
    Player->BindingsSlot = OriginalSlot;
    Player->Preferences = OriginalPreferences;
    Player->Bindings = OriginalBindings;
    Player->MenuSection = Section;
    Scalability::SetQualityLevels(OriginalLevels);
    Settings->ScalabilityQuality = OriginalSettingsLevels;
    Player->ApplyGraphics();
    Scalability::SetQualityLevels(OriginalLevels);
    Settings->ScalabilityQuality = OriginalSettingsLevels;
    GEngine->SetMaxFPS(OriginalMaxFPS);
    Settings->SetFrameRateLimit(OriginalLimit);
    return true;
}

// Real restarts: three separate game processes share one save slot. Without -PaddleGraphicsRestart=<1|2|3> it passes
// without doing anything, so the regular suite is unaffected. Tools/TestGraphicsRestarts.ps1 runs the three steps.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleGraphicsRestartTest, "PaddleLeague.Settings.GraphicsRestart",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleGraphicsRestartTest::RunTest(const FString& Parameters)
{
    int32 Step = 0;
    if (!FParse::Value(FCommandLine::Get(), TEXT("PaddleGraphicsRestart="), Step))
    {
        AddInfo(TEXT("Runs only with -PaddleGraphicsRestart=<step>."));
        return true;
    }
    UWorld* World = AutomationCommon::GetAnyGameWorld();
    APaddlePlayerController* Player = World ? Cast<APaddlePlayerController>(World->GetFirstPlayerController()) : nullptr;
    if (!TestNotNull(TEXT("Local player"), Player)) return false;
    const FString OriginalSlot = Player->BindingsSlot;
    const FPaddlePreferences OriginalPreferences = Player->Preferences;
    Player->BindingsSlot = TEXT("PaddleGraphicsRestartTest");
    FPaddlePreferences& P = Player->Preferences;
    P = {};
    Player->LoadSettings();
    // Whichever style is on screen: Other is an inactive style (with grass when the active one has none), saved as
    // the chosen style; Third is the remaining style, changed between the two restarts.
    const FStyleRoles Roles = PickRoles(Player->GetActiveVisualStyle());
    const EPaddleVisualStyle Active = Roles.Active;
    const EPaddleVisualStyle Other = Roles.Other;
    const EPaddleVisualStyle Third = Roles.Third;
    FPaddleGraphicsChoice First;
    First.SelectPreset(EPaddleGraphicsPreset::Performance);
    First.SetEnvironment(2);
    const FPaddleGraphicsChoice OtherChoice = FullCustom(Other, EPaddleGraphicsPreset::Balanced);
    FPaddleGraphicsChoice Second;
    Second.SelectPreset(EPaddleGraphicsPreset::Balanced);
    const FPaddleGraphicsChoice ThirdChoice = FullCustom(Third, EPaddleGraphicsPreset::Performance);
    AddInfo(FString::Printf(TEXT("Active %s, other %s, third %s"), PaddleStyle::GetName(Active), PaddleStyle::GetName(Other),
        PaddleStyle::GetName(Third)));

    if (Step == 1)
    {
        // Start from an old save, as a player updating the game would.
        TArray<uint8> OldBytes;
        FBase64::Decode(FString(PreGraphicsSave), OldBytes);
        TestTrue(TEXT("Write the old save"), UGameplayStatics::SaveDataToSlot(OldBytes, Player->BindingsSlot, 0));
        P = {};
        Player->LoadSettings();
        TestTrue(TEXT("Old save loads at Quality"), P.GetGraphics(Active) == FPaddleGraphicsChoice() && P.FieldOfView == 95);
        TestTrue(TEXT("Old save: every style at Quality"), P.GetGraphics(Other) == FPaddleGraphicsChoice()
            && P.GetGraphics(Third) == FPaddleGraphicsChoice());
        P.VisualStyle = static_cast<int32>(Other);
        TestTrue(TEXT("Save the other style's choice"), Player->SetGraphicsChoice(Other, OtherChoice));
        TestTrue(TEXT("Save the active style's choice"), Player->SetGraphicsChoice(Active, First));
    }
    else if (Step == 2)
    {
        TestTrue(TEXT("First restart: active style's choice"), P.GetGraphics(Active) == First);
        TestTrue(TEXT("First restart: other style's choice"), P.GetGraphics(Other) == OtherChoice);
        TestTrue(TEXT("First restart: third style still at Quality"), P.GetGraphics(Third) == FPaddleGraphicsChoice());
        TestEqual(TEXT("First restart: chosen style"), P.VisualStyle, static_cast<int32>(Other));
        TestTrue(TEXT("First restart: old preferences"), P.FieldOfView == 95 && P.RenderScale == 75 && P.GameFPS == 144
            && P.Distance == 340 && P.bVSync && P.DisplayMode == 2);
        TestTrue(TEXT("Change the choice"), Player->SetGraphicsChoice(Active, Second));
        TestTrue(TEXT("Save the third style's choice"), Player->SetGraphicsChoice(Third, ThirdChoice));
    }
    else
    {
        TestTrue(TEXT("Second restart: the later choice stuck"), P.GetGraphics(Active) == Second);
        TestTrue(TEXT("Second restart: other style's choice"), P.GetGraphics(Other) == OtherChoice);
        TestTrue(TEXT("Second restart: third style's choice"), P.GetGraphics(Third) == ThirdChoice);
        TestEqual(TEXT("Second restart: chosen style"), P.VisualStyle, static_cast<int32>(Other));
        TestTrue(TEXT("Second restart: old preferences"), P.FieldOfView == 95 && P.RenderScale == 75 && P.GameFPS == 144
            && P.Distance == 340 && P.bVSync && P.DisplayMode == 2);
        UGameplayStatics::DeleteGameInSlot(Player->BindingsSlot, 0);
    }
    AddInfo(FString::Printf(TEXT("Restart step %d checked"), Step));
    // The restart script looks for this line, and only when every check of the step passed.
    if (!HasAnyErrors()) UE_LOG(LogTemp, Display, TEXT("PaddleLeague.Settings.GraphicsRestart: Restart step %d checked"), Step);
    Player->BindingsSlot = OriginalSlot;
    Player->Preferences = OriginalPreferences;
    Player->ApplyGraphics();
    return true;
}

#endif
