#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Private series, arena votes and match-scoped result actions.
        FNetworkVersion::SetGameNetworkProtocolVersion(14);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(14);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
