#include "VSCharacterMovementComponent.h"

#include "Components/CapsuleComponent.h"
#include "Engine/ScopedMovementUpdate.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "VSCharacter.h"
#include "VSMovementRules.h"
#include "Combat/VSWeaponLoadoutComponent.h"
#include "Combat/VSHealthComponent.h"

UVSCharacterMovementComponent::UVSCharacterMovementComponent()
{
    SetMoveResponseDataContainer(StanceResponse);
}

bool FVSStanceResponse::Serialize(UCharacterMovementComponent& Movement, FArchive& Ar, UPackageMap* PackageMap)
{
    if (!FCharacterMoveResponseDataContainer::Serialize(Movement, Ar, PackageMap)) { return false; }
    if (IsCorrection())
    {
        Ar.SerializeBits(&Crouched, 1);
        if (Crouched) { Ar << TuckDistance; }
        else { TuckDistance = 0; }
    }
    return !Ar.IsError();
}

float UVSCharacterMovementComponent::GetWeaponSpeedMultiplier() const
{
    const AVSCharacter* Character = Cast<AVSCharacter>(CharacterOwner);
    VSMovementRules::WeaponKind Kind = Character ? Character->GetMovementWeaponKind() : VSMovementRules::WeaponKind::Unarmed;
    // The knife slot is the unweighted base speed, never a firearm fallback.
    if (Character && Character->GetEquippedWeaponSlot() == EVSWeaponSlot::Knife) { Kind = VSMovementRules::WeaponKind::Knife; }
    return static_cast<float>(VSMovementRules::SpeedMultiplier(Kind));
}

float UVSCharacterMovementComponent::GetMaxSpeed() const
{
    const float Base = Super::GetMaxSpeed();
    switch (MovementMode)
    {
    case MOVE_Walking:
    case MOVE_NavWalking:
    case MOVE_Falling:
        return Base * GetWeaponSpeedMultiplier();
    default:
        return Base;
    }
}

bool UVSCharacterMovementComponent::CanAttemptJump() const
{
    // The engine refuses a jump while crouch is held; CS2 allows it (Ctrl+Space).
    return IsJumpAllowed() && (IsMovingOnGround() || IsFalling());
}

void UVSCharacterMovementComponent::Crouch(bool bClientSimulation)
{
    // Simulated proxies follow replicated location; only predicted moves tuck.
    const bool bAirTuck = !bClientSimulation && IsFalling() && HasValidData();
    const float OldHalfHeight = bAirTuck ? CharacterOwner->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 0.0f;
    Super::Crouch(bClientSimulation);
    if (!bAirTuck || !CharacterOwner->bIsCrouched)
    {
        return;
    }
    const float Shrink = OldHalfHeight - CharacterOwner->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
    const float Drop = static_cast<float>(VSMovementRules::AirTuckDrop(Shrink, VSMovementRules::CrouchJumpGainTarget))
        * CharacterOwner->GetCapsuleComponent()->GetShapeScale();
    if (Drop > 0.0f)
    {
        // Swept, so a tuck just above a floor or ledge stops on it.
        const FVector Before = UpdatedComponent->GetComponentLocation();
        FHitResult Hit;
        SafeMoveUpdatedComponent(Drop * GetGravityDirection(), UpdatedComponent->GetComponentQuat(), true, Hit);
        const FVector Travel = UpdatedComponent->GetComponentLocation() - Before;
        TuckDistance = FMath::Clamp(static_cast<float>(Travel.Dot(GetGravityDirection())), 0.f, Drop);
    }
}

void UVSCharacterMovementComponent::UnCrouch(bool bClientSimulation)
{
    if (bClientSimulation || !IsFalling() || !HasValidData() || !CharacterOwner->IsCrouched() || TuckDistance <= 0)
    {
        Super::UnCrouch(bClientSimulation);
        return;
    }

    // Expand at the original falling center. Never move a pawn up simply
    // because it walked off a ledge already crouched. Retry under a ceiling.
    const FVector Return = -GetGravityDirection() * TuckDistance;
    const auto* Capsule = CharacterOwner->GetCapsuleComponent();
    const auto* DefaultPawn = CharacterOwner->GetClass()->GetDefaultObject<ACharacter>();
    const float Growth = (DefaultPawn->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() -
        Capsule->GetUnscaledCapsuleHalfHeight()) * Capsule->GetShapeScale();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(VSTuckClearance), false, CharacterOwner);
    FCollisionResponseParams Response;
    InitCollisionParams(Params, Response);
    const FVector Destination = UpdatedComponent->GetComponentLocation() + Return;
    if (GetWorld()->OverlapBlockingTestByChannel(Destination, GetWorldToGravityTransform(),
        UpdatedComponent->GetCollisionObjectType(), GetPawnCapsuleCollisionShape(SHRINK_HeightCustom,
            -Growth - UE_KINDA_SMALL_NUMBER * 10.f), Params, Response)) { return; }

    FScopedMovementUpdate Scope(UpdatedComponent);
    FHitResult Hit;
    MoveUpdatedComponent(Return, UpdatedComponent->GetComponentQuat(), true, &Hit);
    if (Hit.bBlockingHit || !UpdatedComponent->GetComponentLocation().Equals(Destination, .001))
    {
        Scope.RevertMove();
        return;
    }
    Super::UnCrouch(false);
    if (CharacterOwner->IsCrouched()) { Scope.RevertMove(); }
    else { TuckDistance = 0; }
}

void UVSCharacterMovementComponent::OnMovementModeChanged(EMovementMode PreviousMode, uint8 PreviousCustomMode)
{
    if (!IsFalling()) { TuckDistance = 0; }
    Super::OnMovementModeChanged(PreviousMode, PreviousCustomMode);
}

void UVSCharacterMovementComponent::ReplicateMoveToServer(float DeltaTime, const FVector& NewAcceleration)
{
    // Match deaths retain the old possession for spectating. The server
    // refuses movement for that life, so no outstanding move could be acked.
    const auto* Pawn = Cast<AVSCharacter>(CharacterOwner);
    if (MovementMode == MOVE_None && Pawn && Pawn->GetHealthComponent() && !Pawn->GetHealthComponent()->IsAlive()) { return; }
    Super::ReplicateMoveToServer(DeltaTime, NewAcceleration);
}

void UVSCharacterMovementComponent::OnTeleported()
{
    TuckDistance = 0;
    Super::OnTeleported();
}

void UVSCharacterMovementComponent::ServerMoveHandleClientError(float Stamp, float DeltaTime, const FVector& Accel,
    const FVector& Location, FMovementBaseInterfaceData* Base, FName Bone, uint8 Mode)
{
    Super::ServerMoveHandleClientError(Stamp, DeltaTime, Accel, Location, Base, Bone, Mode);
    // Save with the pending adjustment, before later moves can change stance.
    const auto& Pending = GetPredictionData_Server_Character()->PendingAdjustment;
    if (!Pending.bAckGoodMove && Pending.TimeStamp == Stamp && CharacterOwner)
    {
        StanceResponse.Crouched = CharacterOwner->IsCrouched();
        StanceResponse.TuckDistance = TuckDistance;
    }
}

void UVSCharacterMovementComponent::OnClientCorrectionReceived(FNetworkPredictionData_Client_Character& ClientData,
    float Stamp, FVector Location, FVector NewVelocity, FMovementBaseInterfaceData* Base, FName Bone, bool bHasBase,
    bool bRelative, uint8 Mode, FVector Gravity)
{
    Super::OnClientCorrectionReceived(ClientData, Stamp, Location, NewVelocity, Base, Bone, bHasBase, bRelative, Mode, Gravity);
    if (!CharacterOwner || StanceResponse.ClientAdjustment.TimeStamp != Stamp || !StanceResponse.IsCorrection()) { return; }
    // UE installs the authoritative location next, then replays saved movement
    // flags. Resize only here, without applying the tuck a second time.
    const bool bLow = StanceResponse.Crouched != 0;
    if (CharacterOwner->IsCrouched() != bLow)
    {
        CharacterOwner->SetIsCrouched(bLow);
        if (bLow) { Super::Crouch(true); }
        else { Super::UnCrouch(true); }
    }
    TuckDistance = bLow ? StanceResponse.TuckDistance : 0;
}
