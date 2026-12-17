#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Guest jump directions and pre-step press counters require matching peers.
        FNetworkVersion::SetGameNetworkProtocolVersion(3);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(3);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
