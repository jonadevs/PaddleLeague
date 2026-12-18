#pragma once

#include "PaddleSceneryFinish.h"
#include "PaddleStyle.h"

namespace PaddleClub
{
    // Match the analytic joint stamps in M_ClubGlass. Pitch and fade behaviour
    // are common to all courts so the same distances read the same in play.
    enum class EJoint : uint8 { Cross, Rivet, Diamond, Ring, Stitch };

    struct FFinish
    {
        PaddleScenery::EFinish Shell, Edge;
        FColor Body, Inlay, Rail, Glass;
        EJoint Joint;
        float ThreadWidth; // centimetres, shared by the goal walls and curved backing
    };

    inline FFinish Finish(EPaddleVisualStyle Style)
    {
        using E = PaddleScenery::EFinish;
        using V = EPaddleVisualStyle;
        using J = EJoint;
        switch (Style)
        {
        // Powder-coated steel and white lacing.
        case V::Classic:      return {E::Alloy, E::Enamel, {48,66,79}, {221,230,215}, {77,98,109}, {176,218,217}, J::Rivet, 3.4f};
        case V::AlpineDusk:   return {E::Alloy, E::Enamel, {174,193,213}, {67,105,154}, {185,202,225}, {182,210,255}, J::Diamond, 2.2f};
        case V::Stadium:      return {E::Alloy, E::Alloy, {45,55,67}, {198,211,225}, {81,96,115}, {214,231,247}, J::Cross, 2.5f};
        case V::Breakwater:   return {E::Alloy, E::Enamel, {108,149,164}, {242,229,193}, {148,181,190}, {228,240,229}, J::Ring, 3.f};
        case V::Cove:         return {E::Enamel,E::Alloy, {244,229,199}, {55,99,122}, {242,234,222}, {244,250,255}, J::Cross, 2.5f};
        case V::Glasshouse:   return {E::Alloy, E::Brass, {47,91,78}, {217,167,84}, {118,156,132}, {234,222,164}, J::Diamond, 2.3f};
        case V::PocketLeague: return {E::Enamel,E::Enamel, {225,74,60}, {255,233,162}, {251,198,100}, {253,224,172}, J::Stitch, 3.6f};
        case V::BlueHour:     return {E::Alloy, E::Alloy, {29,57,79}, {76,223,227}, {147,206,214}, {139,234,254}, J::Cross, 2.5f};
        case V::NightMail:    return {E::Alloy, E::Brass, {49,56,63}, {233,168,65}, {89,96,99}, {253,204,126}, J::Rivet, 2.9f};
        case V::Kiln:         return {E::Alloy, E::Enamel, {58,45,43}, {224,112,57}, {190,103,63}, {255,189,120}, J::Diamond, 2.8f};
        case V::Soundcheck:   return {E::Rubber,E::Alloy, {45,42,55}, {186,173,207}, {98,79,132}, {215,176,255}, J::Rivet, 2.6f};
        case V::PaperValley:  return {E::Paper, E::Gouache, {234,216,176}, {60,127,114}, {224,205,158}, {246,223,168}, J::Stitch, 1.9f};
        case V::Totality:     return {E::Enamel,E::Brass, {26,22,44}, {244,178,85}, {91,73,118}, {255,202,144}, J::Ring, 2.2f};
        default: checkNoEntry(); return {};
        }
    }

    inline FLinearColor Linear(FColor Color) { return FLinearColor::FromSRGBColor(Color); }
}
