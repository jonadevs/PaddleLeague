#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Quick Chat adds client and server controller RPCs.
        FNetworkVersion::SetGameNetworkProtocolVersion(10);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(10);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
