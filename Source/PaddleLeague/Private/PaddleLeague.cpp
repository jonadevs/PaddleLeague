#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Replicated bot seats, difficulty and three-driver matches.
        FNetworkVersion::SetGameNetworkProtocolVersion(13);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(13);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
