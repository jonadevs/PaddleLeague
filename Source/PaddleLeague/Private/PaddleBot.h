#pragma once

#include "CoreMinimal.h"

class APaddleCar;
class APaddleBall;

// The bot only supplies driving inputs. The same pawn simulates both cars.
struct FPaddleBot
{
    void Drive(const APaddleCar& Car, const APaddleBall& Ball, bool bKickoff, double Delta);

    double Throttle = 0;
    double Steering = 0;
    bool bBoost = false;
    bool bSlide = false;
    bool bJump = false;
    double Pitch = 0;
    double Roll = 0;

private:
    double StuckTime = 0;
    FVector LastPosition = FVector::ZeroVector;
    double EscapeTime = 0;
    double ReverseTime = 0;
    double ReconsiderIn = 0;
    double PursuitTime = 0;
    double LastContact = -1;
    FVector Target = FVector::ZeroVector;
    bool bDefending = false;
};
