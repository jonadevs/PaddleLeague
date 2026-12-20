#include "Modules/ModuleManager.h"
#include "Misc/NetworkVersion.h"

class FPaddleLeagueModule final : public FDefaultGameModuleImpl
{
public:
    void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // SHIFT-01 runs on its own button, a new bit in the driving input that older builds would ignore.
        FNetworkVersion::SetGameNetworkProtocolVersion(18);
        FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(18);
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FPaddleLeagueModule, PaddleLeague, "PaddleLeague");
