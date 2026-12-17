#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Older peers cannot build or predict the Split Goals court selected by the host.
        FNetworkVersion::SetGameNetworkProtocolVersion(6);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(6);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
