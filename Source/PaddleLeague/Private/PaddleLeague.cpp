#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Instant replays add a match phase, a lobby option and a skip vote RPC.
        FNetworkVersion::SetGameNetworkProtocolVersion(12);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(12);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
