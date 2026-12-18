#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // SHIFT-01 movement state in each vehicle snapshot.
        FNetworkVersion::SetGameNetworkProtocolVersion(16);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(16);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
