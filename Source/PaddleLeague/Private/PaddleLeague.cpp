#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Four replicated cars and per-driver input acknowledgements require matching peers.
        FNetworkVersion::SetGameNetworkProtocolVersion(5);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(5);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
