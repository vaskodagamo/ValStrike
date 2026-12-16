#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/NetSerialization.h"
#include "VSPracticeBot.generated.h"

class AVSMatchPlayerController;
class AVSCharacter;
class AVSMatchPlayerState;
struct FVSMatchRepState;

// Only sent to the owning, unattended practice seat. Normal player commands
// and server validation still implement every action.
USTRUCT()
struct FVSPracticeIntent
{
    GENERATED_BODY()

    UPROPERTY() uint64 Round = 0;
    UPROPERTY() FVector_NetQuantizeNormal Move;
    UPROPERTY() FRotator Look = FRotator::ZeroRotator;
    UPROPERTY() bool bUse = false;
    UPROPERTY() bool bFire = false;
    UPROPERTY() bool bReload = false;

    FVSPracticeIntent() : Move(FVector::ZeroVector) {}
};

UCLASS(Transient, NotPlaceable)
class AVSPracticeBot : public AActor
{
    GENERATED_BODY()

public:
    AVSPracticeBot();
    static void AttachSeat(AVSMatchPlayerController* PC, AVSMatchPlayerState* Player);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    UPROPERTY(Replicated) FVSPracticeIntent Intent;

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
    void Think(AVSCharacter& Pawn, const AVSMatchPlayerState& Self, const FVSMatchRepState& Match, double Now);
    void Drive(AVSMatchPlayerController& PC, AVSCharacter* Pawn, float DeltaSeconds);
    FVector Navigate(const FVector& Start, const FVector& Goal) const;
    void BuildPaths();
    TArray<FVector> Points;
    TArray<TArray<int32>> Links;
    TWeakObjectPtr<AVSCharacter> Focus;
    FVector Bias = FVector::ZeroVector;
    FVector LastPosition = FVector::ZeroVector;
    double NextUpdate = 0, Reaction = 0, NextBurst = 0, EndBurst = 0;
    double RoundStart = 0, LastReport = 0, SidestepUntil = 0;
    double Lane = 1;
    bool bFireHeld = false, bUseHeld = false, bReloadHeld = false;
    bool bLogged = false;
    void* TimingActivity = nullptr;
#endif
};
