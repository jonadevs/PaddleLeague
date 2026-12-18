#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Reshuffle draws its random parks from a new mix, so older builds would build different obstacles.
        FNetworkVersion::SetGameNetworkProtocolVersion(17);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(17);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
