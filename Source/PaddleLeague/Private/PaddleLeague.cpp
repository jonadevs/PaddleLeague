#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Host-assigned kickoff roles and additional team chat presets.
        FNetworkVersion::SetGameNetworkProtocolVersion(15);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(15);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
