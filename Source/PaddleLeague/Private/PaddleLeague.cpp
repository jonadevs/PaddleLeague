#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Older controllers don't understand the host removal RPC.
        FNetworkVersion::SetGameNetworkProtocolVersion(7);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(7);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
