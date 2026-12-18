#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Career adds a match ID and personal goal speeds to the replicated score.
        FNetworkVersion::SetGameNetworkProtocolVersion(11);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(11);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
