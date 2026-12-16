#pragma once

#include "CoreMinimal.h"

// Own the native EOS handles in one translation unit. Authentication is lazy,
// and a lobby is left or destroyed even if it finishes opening after cancellation.
class FPaddleEpic
{
public:
    using FResult = TFunction<void(const FString& Error, const FString& OwnerId)>;
    static bool Configured();
    static TSharedPtr<FPaddleEpic> Open();
    virtual ~FPaddleEpic() = default;
    virtual void Enter(bool bHost, const FString& Code, FResult Callback) = 0;
    virtual void Leave() = 0;
    virtual bool ContainsPeer(const FString& Address) const = 0;
    virtual bool Connected() const = 0;
};
