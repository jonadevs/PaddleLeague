#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Resume state and the guest departure RPC require matching peers.
        FNetworkVersion::SetGameNetworkProtocolVersion(4);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(4);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
