#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // The score snapshot now includes per-seat totals and goal attribution.
        FNetworkVersion::SetGameNetworkProtocolVersion(9);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(9);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
