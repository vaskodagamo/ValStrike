#include "VSCharacterPresentationComponent.h"

#include "../VSCharacter.h"
#include "../Combat/VSHealthComponent.h"
#include "../Combat/VSWeaponLoadoutComponent.h"
#include "VSKnifePresentationComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/PrimitiveComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "VSFirearmBodyAnimInstance.h"
#include "VSFirearmPoses.h"
#include "VSWeaponPresentationComponent.h"

const FName UVSCharacterPresentationComponent::RifleGripBone(TEXT("hand_r"));
// R02 on the accepted ART-28 hold/walk/run: fit.hand_r_offset in
// docs/assets/knife-rifle-acceptance/rifle02-fit-import-report.json (all 66 native bones
// equal the source; constant over 13 sampled frames). Applied only together with those
// clips. INT-ART-04's ART-15-hold offset was (2.3021,-15.0518,-5.7134), same rotation.
const FTransform UVSCharacterPresentationComponent::RifleGripOffset(
    FQuat(-0.772515, 0.63491, 0.009242, 0.005007).GetNormalized(), FVector(5.1772, -12.7049, -3.0491));

// P02 on ART-23's pistol hold: grips.P02_on_pistol_hold in the same report (P02 at
// (38,3,134); P01's former offset was (4.2582,-12.9002,-5.2861), same rotation).
const FTransform UVSCharacterPresentationComponent::PistolGripOffset(
    FQuat(-0.70704, 0.707095, 0.009685, 0.004084).GetNormalized(), FVector(4.2820, -12.9586, -2.2868));

namespace
{
    const TCHAR* CharacterRoot = TEXT("/Game/Art/Characters/UrbanEntry01");
}

UVSCharacterPresentationComponent::UVSCharacterPresentationComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PrePhysics;
    SetIsReplicatedByDefault(false);
    FirearmHandsAsset = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(
        TEXT("/Game/Art/Characters/FPArms03/SK_FPArms03_KnifePilot.SK_FPArms03_KnifePilot")));
    MeshAsset = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(FString::Printf(TEXT("%s/SK_VS_UrbanEntry01.SK_VS_UrbanEntry01"), CharacterRoot)));
    // ART-28 R02 shoulder/hand fit (INT-ART-05), replacing the ART-15 pilot hold/walk.
    HoldAsset = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(TEXT("%s/Animations/Rifle02/A_UE01_R02_Hold.A_UE01_R02_Hold"), CharacterRoot)));
    WalkAsset = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(TEXT("%s/Animations/Rifle02/A_UE01_R02_Walk.A_UE01_R02_Walk"), CharacterRoot)));
    RunAsset = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(TEXT("%s/Animations/Rifle02/A_UE01_R02_Run.A_UE01_R02_Run"), CharacterRoot)));
    PistolHoldAsset = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(TEXT("%s/Animations/A_UE01_Pilot_PistolHold.A_UE01_Pilot_PistolHold"), CharacterRoot)));
    auto KnifeClip = [](const TCHAR* Name)
    {
        return TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(TEXT("%s/Animations/Knife/%s.%s"), CharacterRoot, Name, Name)));
    };
    KnifeHoldAsset = KnifeClip(TEXT("A_UE01_Knife_Hold"));
    KnifeWalkAsset = KnifeClip(TEXT("A_UE01_Knife_Walk"));
    KnifeRunAsset = KnifeClip(TEXT("A_UE01_Knife_Run"));
    KnifeEquipAsset = KnifeClip(TEXT("A_UE01_Knife_Equip"));
    KnifeSlashAsset = KnifeClip(TEXT("A_UE01_Knife_Slash"));
    KnifeStabAsset = KnifeClip(TEXT("A_UE01_Knife_Stab"));
}

bool UVSCharacterPresentationComponent::ShowFirearmHands(UStaticMeshComponent* Model, bool bPistol)
{
    if (!Model || Model->GetOwner() != GetOwner()) { return false; }
    if (!FirearmHands)
    {
        if (bTriedHands) { return false; }
        bTriedHands = true;
        USkeletalMesh* Asset = FirearmHandsAsset.LoadSynchronous();
        if (!Asset || !VSFirearmPoses::Supports(*Asset)) { return false; }
        FirearmHands = NewObject<UPoseableMeshComponent>(GetOwner());
        GetOwner()->AddInstanceComponent(FirearmHands);
        FirearmHands->SetSkinnedAssetAndUpdate(Asset);
        FirearmHands->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        FirearmHands->SetGenerateOverlapEvents(false);
        FirearmHands->SetCanEverAffectNavigation(false);
        FirearmHands->SetCastShadow(false);
        FirearmHands->SetOnlyOwnerSee(true);
        FirearmHands->SetVisibility(false);
        // The poses bend the forearms behind the rest bounds. Keep their culling
        // tied to the visible model, including during the raise.
        FirearmHands->bUseAttachParentBound = true;
        FirearmHands->RegisterComponent();
        if (!FirearmHands->IsRegistered() || !FirearmHands->RequiredBones.IsValid())
        {
            GetOwner()->RemoveInstanceComponent(FirearmHands);
            FirearmHands->DestroyComponent();
            FirearmHands = nullptr;
            return false;
        }
    }
    if (FirearmHands->GetAttachParent() != Model)
    {
        if (!FirearmHands->AttachToComponent(Model, FAttachmentTransformRules::SnapToTargetIncludingScale))
        {
            FirearmHands->SetVisibility(false);
            return false;
        }
        VSFirearmPoses::Apply(*FirearmHands, bPistol);
    }
    FirearmHands->SetVisibility(true);
    return true;
}

void UVSCharacterPresentationComponent::HideFirearmHands(UStaticMeshComponent* Model)
{
    if (FirearmHands && FirearmHands->GetAttachParent() == Model)
    {
        FirearmHands->SetVisibility(false);
    }
}

void UVSCharacterPresentationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (IsValid(FirearmHands))
    {
        GetOwner()->RemoveInstanceComponent(FirearmHands);
        FirearmHands->DestroyComponent();
    }
    FirearmHands = nullptr;
    bTriedHands = false;
    Super::EndPlay(Reason);
}

bool UVSCharacterPresentationComponent::Initialize(USkeletalMeshComponent* InBody, TArrayView<UPrimitiveComponent* const> PrototypeVisuals)
{
    bActive = false;
    SetComponentTickEnabled(false);
    const AVSCharacter* Pawn = Cast<AVSCharacter>(GetOwner());
    if (!Pawn || !InBody || InBody->GetOwner() != Pawn || Pawn->GetNetMode() == NM_DedicatedServer) { return false; }
    USkeletalMesh* Mesh = MeshAsset.LoadSynchronous();
    Hold = HoldAsset.LoadSynchronous();
    Walk = WalkAsset.LoadSynchronous();
    Run = RunAsset.LoadSynchronous();
    PistolHold = PistolHoldAsset.LoadSynchronous();
    KnifeHold = KnifeHoldAsset.LoadSynchronous();
    KnifeWalk = KnifeWalkAsset.LoadSynchronous();
    KnifeRun = KnifeRunAsset.LoadSynchronous();
    KnifeEquip = KnifeEquipAsset.LoadSynchronous();
    KnifeSlash = KnifeSlashAsset.LoadSynchronous();
    KnifeStab = KnifeStabAsset.LoadSynchronous();
    // The knife body needs its actions; without them keep the existing fallback pose.
    if (!KnifeEquip || !KnifeSlash || !KnifeStab) { KnifeHold = nullptr; }
    // The hold is the minimum usable pose; without it keep the prototype rather
    // than showing an unanimated bind pose.
    if (!Mesh || !Hold) { return false; }

    Body = InBody;
    InBody->SetSkeletalMesh(Mesh);
    InBody->SetOwnerNoSee(true);
    InBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    AddTickPrerequisiteComponent(Pawn->GetCharacterMovement());
    InBody->AddTickPrerequisiteComponent(this);
    // Owner never sees its own body, so it need not pose it.
    InBody->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
    for (UPrimitiveComponent* Visual : PrototypeVisuals)
    {
        if (Visual) { Visual->SetVisibility(false); }
    }
    bActive = true;
    bShown = true;
    bKnifeMode = false;
    KnifeBody.Reset();
    UpdateFirearmBody(*Pawn, 0.0f);
    SetComponentTickEnabled(true);
    return true;
}

void UVSCharacterPresentationComponent::UpdateFirearmBody(const AVSCharacter& Pawn, float DeltaTime)
{
    USkeletalMeshComponent* Mesh = Body.Get();
    if (!Mesh) { return; }
    const EVSWeaponSlot Slot = Pawn.GetEquippedWeaponSlot();
    UAnimSequence* Ready = Slot == EVSWeaponSlot::Pistol && PistolHold ? PistolHold.Get() : Hold.Get();
    auto* Anim = Cast<UVSFirearmBodyAnimInstance>(Mesh->GetAnimInstance());
    if (!Anim)
    {
        Mesh->SetAnimInstanceClass(UVSFirearmBodyAnimInstance::StaticClass());
        Anim = Cast<UVSFirearmBodyAnimInstance>(Mesh->GetAnimInstance());
        if (!Anim) { Mesh->PlayAnimation(Ready, true); return; }
    }

    const FVector Velocity = Pawn.GetActorQuat().UnrotateVector(Pawn.GetVelocity());
    const UCharacterMovementComponent* Movement = Pawn.GetCharacterMovement();
    const float Speed = Movement && Movement->IsMovingOnGround() ? Velocity.Size2D() : 0.0f;
    const float Response = 1.0f - FMath::Exp(-16.0f * DeltaTime);
    GaitWeight = FMath::Lerp(GaitWeight, FMath::SmoothStep(4.0f, 65.0f, Speed), Response);
    const float TargetRun = Run ? (Walk ? FMath::SmoothStep(RunThreshold - 50, RunThreshold + 50, Speed) : 1.0f) : 0.0f;
    RunWeight = FMath::Lerp(RunWeight, TargetRun, Response);

    // Keep side steps stable around the forward/backward boundary. Reverse
    // playback for backpedalling so the torso never has to turn through 180 degrees.
    if (Speed > 4.0f && FMath::Abs(Velocity.X) > 0.15f * Speed) { bReverse = Velocity.X < 0; }
    const float Heading = Speed > 4.0f ? (bReverse ? -Velocity : Velocity).Rotation().Yaw : 0.0f;
    TravelYaw = FMath::Lerp(TravelYaw, FMath::Clamp(Heading, -65.0f, 65.0f) * GaitWeight, Response);
    const float WalkLength = Walk ? Walk->GetPlayLength() : 0.0f;
    const float RunLength = Run ? Run->GetPlayLength() : 0.0f;
    const float Stride = FMath::Lerp(WalkLength * WalkClipSpeed, RunLength * RunClipSpeed, RunWeight);
    const float Duration = FMath::Lerp(WalkLength, RunLength, RunWeight);
    if (Stride > 0.0f && Duration > 0.0f && Speed > 4.0f)
    {
        const float CyclesPerSecond = FMath::Min(Speed / Stride, MaxWalkPlayRate / Duration);
        GaitPhase = FMath::Frac(GaitPhase + (bReverse ? -1.0f : 1.0f) * DeltaTime * CyclesPerSecond);
    }

    FVSFirearmPose& Next = Anim->Pose;
    const UVSWeaponLoadoutComponent* Loadout = Pawn.GetLoadoutComponent();
    if (Next.Hold != Ready) { RaiseAge = 0.0f; }
    const float DurationToReady = Loadout && Loadout->IsEquipping() ? Loadout->GetEquipDuration() : 0.0f;
    const float Lowered = DurationToReady > 0.0f ? 1.0f - FMath::SmoothStep(0.0f, DurationToReady, RaiseAge) : 0.0f;
    RaiseAge += DeltaTime;
    const UVSWeaponPresentationComponent* View = Pawn.GetWeaponPresentation(Slot);
    const float Reload = View ? View->GetReloadWeight() : 0.0f;
    const float Kick = View ? View->GetKickAmount() : 0.0f;
    Breathing = FMath::Fmod(Breathing + UE_TWO_PI * DeltaTime / 3.8f, UE_TWO_PI);
    Next.Hold = Ready;
    Next.Walk = Walk;
    Next.Run = Run;
    Next.Phase = GaitPhase;
    Next.Moving = GaitWeight;
    Next.Running = RunWeight;
    Next.LegYaw = TravelYaw;
    Next.ShoulderPitch = -23.0f * Lowered - 10.0f * Reload + 2.2f * Kick;
    Next.Breath = 0.25f * FMath::Sin(Breathing) * (1.0f - GaitWeight);
}

void UVSCharacterPresentationComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    USkeletalMeshComponent* Mesh = Body.Get();
    const AVSCharacter* Pawn = Cast<AVSCharacter>(GetOwner());
    if (!bActive || !Mesh || !Pawn) { return; }

    const bool bAlive = Pawn->GetHealthComponent() && Pawn->GetHealthComponent()->IsAlive();
    if (bAlive != bShown)
    {
        Mesh->SetVisibility(bAlive);
        bShown = bAlive;
        GaitWeight = RunWeight = TravelYaw = GaitPhase = RaiseAge = 0.0f;
        bReverse = false;
    }
    if (!bAlive) { return; }

    // Same slot source as the weapon views, so pose and visible weapon agree.
    if (HasKnifePose() && Pawn->GetEquippedWeaponSlot() == EVSWeaponSlot::Knife && EnterKnifeMode())
    {
        const float Speed = Pawn->GetVelocity().Size2D();
        UAnimSequence* Base = KnifeHold;
        float Rate = 1.0f;
        if (Speed > 20.0f && Speed > KnifeRunThreshold && KnifeRun)
        {
            Base = KnifeRun;
            Rate = FMath::Clamp(Speed / KnifeRunClipSpeed, 0.75f, MaxWalkPlayRate);
        }
        else if (Speed > 20.0f && KnifeWalk)
        {
            Base = KnifeWalk;
            Rate = FMath::Clamp(Speed / KnifeWalkClipSpeed, 0.5f, MaxWalkPlayRate);
        }
        KnifeBody->SetBase(Base, Rate);
        return;
    }
    if (bKnifeMode)
    {
        bKnifeMode = false;
        KnifeBody.Reset();
    }
    UpdateFirearmBody(*Pawn, DeltaTime);
}

bool UVSCharacterPresentationComponent::EnterKnifeMode()
{
    USkeletalMeshComponent* Mesh = Body.Get();
    if (!Mesh || !HasKnifePose()) { return false; }
    if (!bKnifeMode || !KnifeBody.IsValid() || Mesh->GetAnimInstance() != KnifeBody.Get())
    {
        Mesh->SetAnimInstanceClass(UVSKnifeBodyAnimInstance::StaticClass());
        KnifeBody = Cast<UVSKnifeBodyAnimInstance>(Mesh->GetAnimInstance());
        bKnifeMode = KnifeBody.IsValid();
        if (bKnifeMode) { KnifeBody->SetBase(KnifeHold, 1.0f); }
    }
    return bKnifeMode;
}

void UVSCharacterPresentationComponent::PlayKnifeAction(EVSKnifeBodyAction Action)
{
    if (Action == EVSKnifeBodyAction::Stop)
    {
        // Never re-enters knife mode: holster/cancel only end a running action.
        if (bKnifeMode && KnifeBody.IsValid()) { KnifeBody->StopAction(); }
        return;
    }
    if (!EnterKnifeMode()) { return; }
    switch (Action)
    {
    case EVSKnifeBodyAction::Equip: KnifeBody->PlayAction(KnifeEquip); break;
    case EVSKnifeBodyAction::Slash: KnifeBody->PlayAction(KnifeSlash); break;
    case EVSKnifeBodyAction::Stab: KnifeBody->PlayAction(KnifeStab); break;
    case EVSKnifeBodyAction::Stop: break;
    }
}
