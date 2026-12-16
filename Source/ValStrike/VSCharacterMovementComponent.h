#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "VSCharacterMovementComponent.generated.h"

// Correction-only extension. Good-move acknowledgements keep their existing payload.
struct FVSStanceResponse final : FCharacterMoveResponseDataContainer
{
    bool Serialize(UCharacterMovementComponent& Movement, FArchive& Ar, UPackageMap* PackageMap) override;
    uint8 Crouched = 0;
    float TuckDistance = 0;
};

/**
 * CharacterMovement with ValStrike movement feel (VSMovementRules):
 * - Weapon weight: walking and falling max speed scale with the equipped weapon.
 *   The server reads its loadout state and the owning client its predicted slot,
 *   so steady movement on one weapon never disagrees.
 * - Crouch is allowed when a jump starts; a jump from a ground crouch launches
 *   standing (AVSCharacter::CheckJumpInput) and tucks again in the air.
 * - In-air crouch keeps the engine's center tuck minus AirTuckDrop, so the feet
 *   clear CS2's scaled crouch-jump gain without any added velocity.
 * Everything runs inside the predicted move on client and server alike.
 */
UCLASS()
class VALSTRIKE_API UVSCharacterMovementComponent : public UCharacterMovementComponent
{
    GENERATED_BODY()

public:
    UVSCharacterMovementComponent();
    virtual float GetMaxSpeed() const override;
    virtual bool CanAttemptJump() const override;
    virtual void Crouch(bool bClientSimulation = false) override;

    virtual void UnCrouch(bool bClientSimulation = false) override;
    virtual void OnTeleported() override;
    virtual void ReplicateMoveToServer(float DeltaTime, const FVector& NewAcceleration) override;
    float GetWeaponSpeedMultiplier() const;

protected:
    virtual void OnMovementModeChanged(EMovementMode PreviousMode, uint8 PreviousCustomMode) override;
    using Super::ServerMoveHandleClientError;
    virtual void ServerMoveHandleClientError(float Stamp, float DeltaTime, const FVector& Accel,
        const FVector& Location, FMovementBaseInterfaceData* Base, FName Bone, uint8 Mode) override;
    using Super::OnClientCorrectionReceived;
    virtual void OnClientCorrectionReceived(FNetworkPredictionData_Client_Character& ClientData, float Stamp,
        FVector Location, FVector NewVelocity, FMovementBaseInterfaceData* Base, FName Bone, bool bHasBase,
        bool bRelative, uint8 Mode, FVector Gravity) override;

private:
    FVSStanceResponse StanceResponse;
    float TuckDistance = 0;
};
