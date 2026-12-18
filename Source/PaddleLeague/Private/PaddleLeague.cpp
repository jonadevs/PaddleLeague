#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Seat models, transformation steps and the rounded court change snapshots and prediction.
        FNetworkVersion::SetGameNetworkProtocolVersion(7);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(7);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
