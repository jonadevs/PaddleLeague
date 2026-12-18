#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Protocol 8 combines the removal RPC with seat models, transformation and new court prediction.
        FNetworkVersion::SetGameNetworkProtocolVersion(8);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(8);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
