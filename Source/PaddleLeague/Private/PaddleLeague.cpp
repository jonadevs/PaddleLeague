#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Older peers lack the replicated park controls and would build different collision.
        FNetworkVersion::SetGameNetworkProtocolVersion(2);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(2);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
