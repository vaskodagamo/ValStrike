#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "VSFirearmBodyAnimInstance.generated.h"

class UAnimSequence;

// The component owns the sequence assets. The proxy snapshots these inputs on
// the game thread, so evaluation never reads a pawn or a gameplay component.
struct FVSFirearmPose
{
    const UAnimSequence* Hold = nullptr;
    const UAnimSequence* Walk = nullptr;
    const UAnimSequence* Run = nullptr;
    float Phase = 0.0f;
    float Moving = 0.0f;
    float Running = 0.0f;
    float LegYaw = 0.0f;
    float ShoulderPitch = 0.0f;
    float Breath = 0.0f;
};

UCLASS(Transient, NotBlueprintable)
class VALSTRIKE_API UVSFirearmBodyAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

public:
    FVSFirearmPose Pose;

protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};
