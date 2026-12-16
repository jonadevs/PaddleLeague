#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Lobby map id and layout seed replace the old raised-goals bit. Reject
        // peers that would decode a different court before they join the match.
        FNetworkVersion::SetGameNetworkProtocolVersion(1);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(1);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
