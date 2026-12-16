#include "VSMatchObjective.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "VSMatchGameState.h"
#include "VSMatchPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "../Rules/VSMatchRules.h"
#include "UObject/ConstructorHelpers.h"

AVSMatchObjective::AVSMatchObjective()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bAllowTickOnDedicatedServer = false;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
    bReplicates = true;
    bAlwaysRelevant = true;
    SetReplicateMovement(true);

    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ObjectiveRoot"));
    SetRootComponent(SceneRoot);
    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DeviceBody"));
    Body->SetupAttachment(SceneRoot);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetGenerateOverlapEvents(false);
    Body->SetCanEverAffectNavigation(false);
    Body->SetMobility(EComponentMobility::Movable);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    PrimitiveMesh = Cube.Object;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Relay(
        TEXT("/Game/Art/Objectives/Device01/Meshes/SM_VS_Device01.SM_VS_Device01"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> ArmedArt(
        TEXT("/Game/Art/Objectives/Device01/Materials/MI_VS_D01_StatusArmed.MI_VS_D01_StatusArmed"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> SecuredArt(
        TEXT("/Game/Art/Objectives/Device01/Materials/MI_VS_D01_StatusDefused.MI_VS_D01_StatusDefused"));
    DeviceMesh = RelayMesh = Relay.Object;
    Armed = ArmedArt.Object;
    Secured = SecuredArt.Object;
    Body->SetStaticMesh(PrimitiveMesh);
    Body->SetRelativeScale3D(FVector(0.30, 0.18, 0.10));
    Body->SetRelativeLocation(FVector(0.0, 0.0, 5.0));

    StatusLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("DeviceStatus"));
    StatusLabel->SetupAttachment(SceneRoot);
    StatusLabel->SetRelativeLocation(FVector(0.0, 0.0, 18.0));
    StatusLabel->SetWorldSize(7.0f);
    StatusLabel->SetHorizontalAlignment(EHorizTextAligment::EHTA_Center);
    StatusLabel->SetVerticalAlignment(EVerticalTextAligment::EVRTA_TextCenter);
    StatusLabel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    StatusLabel->SetGenerateOverlapEvents(false);
    StatusLabel->SetCanEverAffectNavigation(false);
    StatusLabel->SetText(FText::GetEmpty());
}

void AVSMatchObjective::BeginPlay()
{
    Super::BeginPlay();
    ConfigureMesh();
    RefreshStatus();
}

void AVSMatchObjective::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    ConfigureMesh();
    RefreshStatus();
}

void AVSMatchObjective::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AVSMatchObjective, ObjectiveState);
}

void AVSMatchObjective::ConfigureMesh()
{
    Body->SetStaticMesh(DeviceMesh ? DeviceMesh : PrimitiveMesh);
    Body->SetRelativeScale3D(DeviceMesh ? FVector::OneVector : FVector(0.30, 0.18, 0.10));
    Body->SetRelativeLocation(DeviceMesh ? FVector::ZeroVector : FVector(0.0, 0.0, 5.0));
}

void AVSMatchObjective::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (IsHidden()) { return; }
    const auto* PC = GetWorld()->GetFirstPlayerController();
    if (ObjectiveState == static_cast<uint8>(ValStrike::Rules::DeviceState::Carried))
    {
        // The replicated root can trail a runner. Follow the smoothed body
        // locally, without moving the gameplay actor or obstructing its owner.
        const auto* GS = GetWorld()->GetGameState<AVSMatchGameState>();
        const ACharacter* Carrier = nullptr;
        if (GS && GS->Match.CarrierId)
        {
            for (const APlayerState* Player : GS->PlayerArray)
            {
                const auto* PS = Cast<AVSMatchPlayerState>(Player);
                if (PS && PS->ConnectionId == GS->Match.CarrierId)
                {
                    Carrier = PS->GetPawn<ACharacter>();
                    break;
                }
            }
        }
        const bool Show = Carrier && Carrier->GetMesh() && (!PC || PC->GetViewTarget() != Carrier);
        Body->SetVisibility(Show);
        if (Show)
        {
            const FVector Up = FVector::UpVector;
            const FVector Back = -Carrier->GetActorForwardVector();
            const FVector Feet = Carrier->GetMesh()->GetComponentLocation();
            const FVector Center = Feet + Up * (Carrier->IsCrouched() ? 77 : 120) + Back * 17;
            Body->SetWorldLocationAndRotation(Center, FRotationMatrix::MakeFromXZ(Carrier->GetActorRightVector(), Back).Rotator());
        }
    }
    else if (PC && StatusLabel->IsVisible())
    {
        FVector Eye;
        FRotator Rotation;
        PC->GetPlayerViewPoint(Eye, Rotation);
        StatusLabel->SetWorldRotation((Eye - StatusLabel->GetComponentLocation()).Rotation());
    }
}

void AVSMatchObjective::SetObjectiveState(uint8 NewState)
{
    if (!HasAuthority())
    {
        return;
    }
    const uint8 ValidState = NewState <= static_cast<uint8>(ValStrike::Rules::DeviceState::Detonated) ? NewState : 0;
    if (ObjectiveState == ValidState)
    {
        return;
    }
    ObjectiveState = ValidState;
    RefreshStatus();
    ForceNetUpdate();
}

void AVSMatchObjective::OnRep_ObjectiveState()
{
    RefreshStatus();
}

void AVSMatchObjective::RefreshStatus()
{
    using DeviceState = ValStrike::Rules::DeviceState;
    FText Label;
    FColor Color(118, 204, 224);
    switch (static_cast<DeviceState>(ObjectiveState))
    {
    case DeviceState::Carried:
    case DeviceState::Dropped:
        Label = NSLOCTEXT("ValStrike", "ObjectiveDevice", "DEVICE");
        break;
    case DeviceState::Planted:
        Label = NSLOCTEXT("ValStrike", "ObjectiveArmed", "ARMED");
        Color = FColor(255, 178, 54);
        break;
    case DeviceState::Defused:
        Label = NSLOCTEXT("ValStrike", "ObjectiveDefused", "DEFUSED");
        Color = FColor(94, 224, 158);
        break;
    case DeviceState::Detonated:
        Label = NSLOCTEXT("ValStrike", "ObjectiveDetonated", "DETONATED");
        Color = FColor(245, 94, 99);
        break;
    default:
        Label = FText::GetEmpty();
        break;
    }
    const auto State = static_cast<DeviceState>(ObjectiveState);
    const bool Carried = State == DeviceState::Carried;
    if (!Carried)
    {
        Body->SetRelativeRotation(FRotator::ZeroRotator);
        Body->SetRelativeLocation(DeviceMesh ? FVector::ZeroVector : FVector(0, 0, 5));
    }
    Body->SetVisibility(!Carried);
    StatusLabel->SetVisibility(!Carried && !Label.IsEmpty());
    if (DeviceMesh && DeviceMesh == RelayMesh)
    {
        Body->SetMaterial(2, State == DeviceState::Planted ? Armed.Get() :
            State == DeviceState::Defused ? Secured.Get() : nullptr);
    }
    StatusLabel->SetText(Label);
    StatusLabel->SetTextRenderColor(Color);
}
