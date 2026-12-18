#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // The score snapshot now includes per-seat totals and goal attribution.
        FNetworkVersion::SetGameNetworkProtocolVersion(8);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(8);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
