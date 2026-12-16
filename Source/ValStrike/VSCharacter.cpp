#include "VSCharacter.h"

#include "Camera/CameraComponent.h"
#include "Combat/VSHealthComponent.h"
#include "Combat/VSKnifeComponent.h"
#include "Combat/VSPistolComponent.h"
#include "Combat/VSRifleComponent.h"
#include "Combat/VSWeaponLoadoutComponent.h"
#include "Damage/VSHitZoneSet.h"
#include "Combat/VSCombatSmoke.h"
#include "Presentation/VSCharacterPresentationComponent.h"
#include "Presentation/VSKnifePresentationComponent.h"
#include "Presentation/VSPistolPresentationComponent.h"
#include "Presentation/VSRiflePresentationComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "EnhancedActionKeyMapping.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "VSCharacterMovementComponent.h"
#include "VSPlayerController.h"
#include "ValStrike.h"

AVSCharacter::AVSCharacter(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer.SetDefaultSubobjectClass<UVSCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
    bReplicates = true;
    SetReplicateMovement(true);

    GetCapsuleComponent()->InitCapsuleSize(34.0f, static_cast<float>(VSMovementRules::StandingHalfHeight));
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
    Health = CreateDefaultSubobject<UVSHealthComponent>(TEXT("Health"));
    Rifle = CreateDefaultSubobject<UVSRifleComponent>(TEXT("Rifle"));
    Pistol = CreateDefaultSubobject<UVSPistolComponent>(TEXT("Pistol"));
    Loadout = CreateDefaultSubobject<UVSWeaponLoadoutComponent>(TEXT("Loadout"));
    Knife = CreateDefaultSubobject<UVSKnifeComponent>(TEXT("Knife"));
    RiflePresentation = CreateDefaultSubobject<UVSRiflePresentationComponent>(TEXT("RiflePresentation"));
    PistolPresentation = CreateDefaultSubobject<UVSPistolPresentationComponent>(TEXT("PistolPresentation"));
    CharacterPresentation = CreateDefaultSubobject<UVSCharacterPresentationComponent>(TEXT("CharacterPresentation"));
    KnifePresentation = CreateDefaultSubobject<UVSKnifePresentationComponent>(TEXT("KnifePresentation"));
    // 13 query-only zones (head, torso, arms, legs, feet) block the weapons' Visibility
    // traces. They are built at BeginPlay, follow crouch and switch off on death.
    HitZones = CreateDefaultSubobject<UVSHitZoneSet>(TEXT("HitZones"));
    HitZones->SetupAttachment(GetCapsuleComponent());
    HitZones->SetTraceMode(EVSHitZoneTraceMode::Authoritative);
    bUseControllerRotationYaw = true;
    bUseControllerRotationPitch = false;
    bUseControllerRotationRoll = false;
    BaseEyeHeight = 64.0f;
    CrouchedEyeHeight = 32.0f;

    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->bOrientRotationToMovement = false;
    Movement->GetNavAgentPropertiesRef().bCanCrouch = true;
    // Unweighted (unarmed) speeds; UVSCharacterMovementComponent applies weapon
    // weight. Gravity and jump are CS2's arc scaled to 176 cm (VSMovementRules):
    // apex about 139 cm, airtime about 0.755 s.
    Movement->MaxWalkSpeed = static_cast<float>(VSMovementRules::BaseMaxWalkSpeed);
    Movement->MaxWalkSpeedCrouched = static_cast<float>(VSMovementRules::BaseMaxWalkSpeedCrouched);
    Movement->MinAnalogWalkSpeed = 0.0f;
    Movement->MaxAcceleration = static_cast<float>(VSMovementRules::GroundAcceleration);
    Movement->BrakingDecelerationWalking = static_cast<float>(VSMovementRules::GroundDeceleration);
    Movement->GroundFriction = static_cast<float>(VSMovementRules::GroundFriction);
    Movement->BrakingFrictionFactor = 1.0f;
    Movement->BrakingSubStepTime = 1.0f / 75.0f;
    Movement->GravityScale = static_cast<float>(VSMovementRules::GravityScale);
    Movement->JumpZVelocity = static_cast<float>(VSMovementRules::JumpZVelocity);
    Movement->AirControl = static_cast<float>(VSMovementRules::AirControl);
    Movement->SetCrouchedHalfHeight(static_cast<float>(VSMovementRules::CrouchedHalfHeight));

    FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
    FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
    FirstPersonCamera->SetRelativeLocation(FVector(0.0f, 0.0f, BaseEyeHeight));
    FirstPersonCamera->bUsePawnControlRotation = true;
    FirstPersonCamera->FieldOfView = 90.0f;

    // The engine moves this mesh during network smoothing. Attach the temporary
    // static visuals to it so they follow the same presentation transform.
    GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, -88.0f));
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    BodyVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyVisual"));
    BodyVisual->SetupAttachment(GetMesh());
    BodyVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BodyVisual->SetOwnerNoSee(true);

    HeadVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadVisual"));
    HeadVisual->SetupAttachment(GetMesh());
    HeadVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HeadVisual->SetOwnerNoSee(true);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (Cube.Succeeded())
    {
        BodyVisual->SetStaticMesh(Cube.Object);
    }
    if (Sphere.Succeeded())
    {
        HeadVisual->SetStaticMesh(Sphere.Object);
    }
    UpdatePrototypeVisuals();
}

FVSPlayerHUDData AVSCharacter::GetHUDData() const
{
    FVSPlayerHUDData Data;
    Data.bHasHealth = true;
    Data.Health = Health->GetHealth();
    Data.MaxHealth = Health->GetMaxHealth();
    Data.bAlive = Health->IsAlive();
    // Ammo and reload fields describe the equipped weapon (the rifle by default).
    if (const UVSWeaponComponent* Weapon = GetEquippedWeapon())
    {
        Data.bHasWeapon = true;
        Data.MagazineAmmo = Weapon->GetState().Magazine;
        Data.MagazineCapacity = Weapon->GetMagazineCapacity();
        Data.ReserveAmmo = Weapon->GetState().Reserve;
        Data.bReloading = Weapon->GetState().bReloading;
        Data.WeaponName = Weapon->GetDisplayName();
        Data.bEquipping = Loadout->IsEquipping();
    }
    else if (Loadout->IsKnifeEquipped())
    {
        // The knife has a name but no ammo or reload: bHasWeapon stays false.
        Data.WeaponName = TEXT("KNIFE");
        Data.bEquipping = Loadout->IsEquipping();
    }
    return Data;
}

UVSWeaponComponent* AVSCharacter::GetWeapon(EVSWeaponSlot Slot) const
{
    return Loadout ? Loadout->GetWeapon(Slot) : nullptr;
}

UVSWeaponComponent* AVSCharacter::GetEquippedWeapon() const
{
    return Loadout ? Loadout->GetEquippedWeapon() : nullptr;
}

EVSWeaponSlot AVSCharacter::GetEquippedWeaponSlot() const
{
    return Loadout ? Loadout->GetEquippedSlot() : EVSWeaponSlot::Rifle;
}

VSMovementRules::WeaponKind AVSCharacter::GetMovementWeaponKind() const
{
    if (!Loadout) { return VSMovementRules::WeaponKind::Unarmed; }
    switch (Loadout->GetEquippedSlot())
    {
    case EVSWeaponSlot::Rifle: return VSMovementRules::WeaponKind::Rifle;
    case EVSWeaponSlot::Pistol: return VSMovementRules::WeaponKind::Pistol;
    case EVSWeaponSlot::Knife: return VSMovementRules::WeaponKind::Knife;
    }
    return VSMovementRules::WeaponKind::Unarmed;
}

uint32 AVSCharacter::GetAcceptedShotCount(EVSWeaponSlot Slot) const
{
    const UVSWeaponComponent* Weapon = GetWeapon(Slot);
    return Weapon ? Weapon->GetState().ShotsFired : 0;
}

UVSWeaponPresentationComponent* AVSCharacter::GetWeaponPresentation(EVSWeaponSlot Slot) const
{
    switch (Slot)
    {
    case EVSWeaponSlot::Rifle: return RiflePresentation;
    case EVSWeaponSlot::Pistol: return PistolPresentation;
    }
    return nullptr;
}

void AVSCharacter::StopCombatInput()
{
    Rifle->StopFire();
    Pistol->StopFire();
}

bool AVSCharacter::CanMatchMove() const
{
    return bMatchMovementAllowed && Health && Health->IsAlive();
}

bool AVSCharacter::CanMatchCombat() const
{
    return bMatchCombatAllowed && Health && Health->IsAlive();
}

void AVSCharacter::SetMatchGates(bool bMove, bool bCombat)
{
    if (!HasAuthority()) { return; }
    const bool bChanged = bMatchMovementAllowed != bMove || bMatchCombatAllowed != bCombat;
    bMatchMovementAllowed = bMove;
    bMatchCombatAllowed = bCombat;
    OnRep_MatchGates();
    if (bChanged) { ForceNetUpdate(); }
}

void AVSCharacter::OnRep_MatchGates()
{
    if (!CanMatchCombat())
    {
        // Also cancels an authoritative reload; opening a gate never resumes
        // previously held fire or a canceled reload.
        Rifle->OwnerDied();
        Pistol->OwnerDied();
        // Server: a closed phase or death drops pending knife impacts.
        Knife->CancelActions();
    }
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    if (!CanMatchMove())
    {
        bWalkHeld = false;
        StopJumping();
        UnCrouch();
        ConsumeMovementInputVector();
        Movement->StopMovementImmediately();
        Movement->DisableMovement();
    }
    else if (Movement->MovementMode == MOVE_None)
    {
        Movement->SetMovementMode(MOVE_Walking);
    }
}

void AVSCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AVSCharacter, bMatchMovementAllowed);
    DOREPLIFETIME(AVSCharacter, bMatchCombatAllowed);
}

void AVSCharacter::BeginPlay()
{
    Super::BeginPlay();
    Health->OnLifeStateChanged.AddUObject(this, &AVSCharacter::HandleHealthChanged);
    UpdatePrototypeVisuals();
    HandleHealthChanged();
    // Weapon visuals are cosmetic; a dedicated server never creates them.
    if (GetNetMode() != NM_DedicatedServer)
    {
        // Native pilot body when its assets exist; otherwise the prototype stays.
        // The remote rifle sits in the fitted right hand; the pistol too, but only
        // together with its own pistol pose (otherwise its old world offset stays).
        UPrimitiveComponent* const Prototype[] = {BodyVisual, HeadVisual};
        if (CharacterPresentation->Initialize(GetMesh(), Prototype))
        {
            RiflePresentation->SetWorldAttachment(UVSCharacterPresentationComponent::RifleGripBone,
                UVSCharacterPresentationComponent::RifleGripOffset);
            if (CharacterPresentation->HasPistolPose())
            {
                PistolPresentation->SetWorldAttachment(UVSCharacterPresentationComponent::RifleGripBone,
                    UVSCharacterPresentationComponent::PistolGripOffset);
            }
        }
        if (!RiflePresentation->Initialize(this, FirstPersonCamera, GetMesh()))
        {
            UE_LOG(LogValStrike, Error, TEXT("Rifle presentation failed to initialize on %s; no rifle visual is shown."), *GetName());
        }
        if (!PistolPresentation->Initialize(this, FirstPersonCamera, GetMesh()))
        {
            UE_LOG(LogValStrike, Error, TEXT("Pistol presentation failed to initialize on %s; no pistol visual is shown."), *GetName());
        }
        // After the body: the remote K01 needs the native hand_r and knife pose.
        if (!KnifePresentation->Initialize(this, FirstPersonCamera, GetMesh()))
        {
            UE_LOG(LogValStrike, Error, TEXT("Knife presentation failed to initialize on %s; no knife visual is shown."), *GetName());
        }
    }
    ValStrikeTests::StartCombatSmoke();
}

void AVSCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopCombatInput();
    Health->OnLifeStateChanged.RemoveAll(this);
    if (InputSubsystem.IsValid() && MovementMapping)
    {
        InputSubsystem->RemoveMappingContext(MovementMapping);
    }
    Super::EndPlay(EndPlayReason);
}

void AVSCharacter::CreateInputMappings()
{
    if (MovementMapping)
    {
        return;
    }

    MovementMapping = NewObject<UInputMappingContext>(this, TEXT("MovementMapping"));
    const auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type)
    {
        UInputAction* Action = NewObject<UInputAction>(this, FName(Name));
        Action->ValueType = Type;
        return Action;
    };

    MoveAction = MakeAction(TEXT("Move"), EInputActionValueType::Axis2D);
    MoveAction->AccumulationBehavior = EInputActionAccumulationBehavior::Cumulative;
    LookYawAction = MakeAction(TEXT("LookYaw"), EInputActionValueType::Axis1D);
    LookPitchAction = MakeAction(TEXT("LookPitch"), EInputActionValueType::Axis1D);
    JumpAction = MakeAction(TEXT("Jump"), EInputActionValueType::Boolean);
    CrouchAction = MakeAction(TEXT("Crouch"), EInputActionValueType::Boolean);
    WalkAction = MakeAction(TEXT("Walk"), EInputActionValueType::Boolean);
    FireAction = MakeAction(TEXT("Fire"), EInputActionValueType::Boolean);
    SecondaryAction = MakeAction(TEXT("Secondary"), EInputActionValueType::Boolean);
    ReloadAction = MakeAction(TEXT("Reload"), EInputActionValueType::Boolean);
    EquipRifleAction = MakeAction(TEXT("EquipRifle"), EInputActionValueType::Boolean);
    EquipPistolAction = MakeAction(TEXT("EquipPistol"), EInputActionValueType::Boolean);
    EquipKnifeAction = MakeAction(TEXT("EquipKnife"), EInputActionValueType::Boolean);
    InspectKnifeAction = MakeAction(TEXT("InspectKnife"), EInputActionValueType::Boolean);
    EquipLastAction = MakeAction(TEXT("EquipLast"), EInputActionValueType::Boolean);

    const auto MapMovementKey = [this](FKey Key, bool bNegate, bool bUseYAxis)
    {
        FEnhancedActionKeyMapping& Mapping = MovementMapping->MapKey(MoveAction, Key);
        if (bNegate)
        {
            Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(MovementMapping));
        }
        if (bUseYAxis)
        {
            UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(MovementMapping);
            Swizzle->Order = EInputAxisSwizzle::YXZ;
            Mapping.Modifiers.Add(Swizzle);
        }
    };
    MapMovementKey(EKeys::W, false, true);
    MapMovementKey(EKeys::S, true, true);
    MapMovementKey(EKeys::A, true, false);
    MapMovementKey(EKeys::D, false, false);
    MovementMapping->MapKey(LookYawAction, EKeys::MouseX);
    MovementMapping->MapKey(LookPitchAction, EKeys::MouseY);
    MovementMapping->MapKey(JumpAction, EKeys::SpaceBar);
    MovementMapping->MapKey(CrouchAction, EKeys::LeftControl);
    MovementMapping->MapKey(WalkAction, EKeys::LeftShift);
    MovementMapping->MapKey(FireAction, EKeys::LeftMouseButton);
    MovementMapping->MapKey(SecondaryAction, EKeys::RightMouseButton);
    MovementMapping->MapKey(ReloadAction, EKeys::R);
    MovementMapping->MapKey(EquipRifleAction, EKeys::One);
    MovementMapping->MapKey(EquipPistolAction, EKeys::Two);
    MovementMapping->MapKey(EquipKnifeAction, EKeys::Three);
    MovementMapping->MapKey(InspectKnifeAction, EKeys::F);
    MovementMapping->MapKey(EquipLastAction, EKeys::Q);
}

void AVSCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);
    UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
    APlayerController* PlayerController = Cast<APlayerController>(GetController());
    if (!Input || !PlayerController || !PlayerController->GetLocalPlayer())
    {
        UE_LOG(LogValStrike, Warning, TEXT("Local movement input requires Enhanced Input and a local player."));
        return;
    }

    CreateInputMappings();
    InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer());
    if (InputSubsystem.IsValid())
    {
        InputSubsystem->RemoveMappingContext(MovementMapping);
        InputSubsystem->AddMappingContext(MovementMapping, 0);
    }

    Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AVSCharacter::Move);
    Input->BindAction(LookYawAction, ETriggerEvent::Triggered, this, &AVSCharacter::LookYaw);
    Input->BindAction(LookPitchAction, ETriggerEvent::Triggered, this, &AVSCharacter::LookPitch);
    Input->BindAction(JumpAction, ETriggerEvent::Started, this, &AVSCharacter::BeginJump);
    Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
    Input->BindAction(JumpAction, ETriggerEvent::Canceled, this, &ACharacter::StopJumping);
    Input->BindAction(CrouchAction, ETriggerEvent::Started, this, &AVSCharacter::BeginCrouch);
    Input->BindAction(CrouchAction, ETriggerEvent::Completed, this, &AVSCharacter::EndCrouch);
    Input->BindAction(CrouchAction, ETriggerEvent::Canceled, this, &AVSCharacter::EndCrouch);
    Input->BindAction(WalkAction, ETriggerEvent::Started, this, &AVSCharacter::BeginWalk);
    Input->BindAction(WalkAction, ETriggerEvent::Completed, this, &AVSCharacter::EndWalk);
    Input->BindAction(WalkAction, ETriggerEvent::Canceled, this, &AVSCharacter::EndWalk);

    Input->BindAction(FireAction, ETriggerEvent::Started, this, &AVSCharacter::BeginFire);
    Input->BindAction(FireAction, ETriggerEvent::Completed, this, &AVSCharacter::StopCombatInput);
    Input->BindAction(FireAction, ETriggerEvent::Canceled, this, &AVSCharacter::StopCombatInput);
    Input->BindAction(SecondaryAction, ETriggerEvent::Started, this, &AVSCharacter::BeginSecondary);
    Input->BindAction(ReloadAction, ETriggerEvent::Started, this, &AVSCharacter::BeginReload);
    Input->BindAction(EquipRifleAction, ETriggerEvent::Started, this, &AVSCharacter::EquipRifle);
    Input->BindAction(EquipPistolAction, ETriggerEvent::Started, this, &AVSCharacter::EquipPistol);
    Input->BindAction(EquipKnifeAction, ETriggerEvent::Started, this, &AVSCharacter::EquipKnife);
    Input->BindAction(InspectKnifeAction, ETriggerEvent::Started, KnifePresentation.Get(), &UVSKnifePresentationComponent::Inspect);
    Input->BindAction(EquipLastAction, ETriggerEvent::Started, this, &AVSCharacter::EquipLast);

    PlayerController->SetInputMode(FInputModeGameOnly());
    PlayerController->bShowMouseCursor = false;
}

void AVSCharacter::Move(const FInputActionValue& Value)
{
    if (!Controller || !CanMatchMove())
    {
        return;
    }

    const FVector2D Axis = Value.Get<FVector2D>();
    const FVector LocalDirection = FVector(Axis.Y, Axis.X, 0.0f).GetClampedToMaxSize(1.0f);
    const FRotator YawRotation(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
    // Analog magnitude is part of the engine's saved acceleration. This keeps
    // walking on the normal prediction path, including its lower acceleration.
    AddMovementInput(YawRotation.RotateVector(LocalDirection), bWalkHeld ? WalkInputScale : 1.0f);
}

void AVSCharacter::LookYaw(const FInputActionValue& Value)
{
    // The local player's saved setting; MouseSensitivity covers other controllers.
    const AVSPlayerController* PC = Cast<AVSPlayerController>(Controller);
    AddControllerYawInput(Value.Get<float>() * (PC ? PC->GetMouseSensitivity() : MouseSensitivity));
}

void AVSCharacter::LookPitch(const FInputActionValue& Value)
{
    const AVSPlayerController* PC = Cast<AVSPlayerController>(Controller);
    AddControllerPitchInput(Value.Get<float>() * (PC ? PC->GetMouseSensitivity() : MouseSensitivity));
}

void AVSCharacter::BeginFire()
{
    // With the knife out the primary button slashes; no firearm is equipped then
    // (GetEquippedWeapon() is null), so nothing falls back to the rifle.
    if (Loadout->IsKnifeEquipped())
    {
        if (CanMatchCombat()) { Knife->RequestAttack(EVSKnifeAttack::Slash); }
        return;
    }
    if (UVSWeaponComponent* Weapon = GetEquippedWeapon(); Weapon && CanMatchCombat()) { Weapon->StartFire(); }
}
void AVSCharacter::BeginSecondary()
{
    // Firearms have no secondary action yet; the knife stabs.
    if (Loadout->IsKnifeEquipped() && CanMatchCombat()) { Knife->RequestAttack(EVSKnifeAttack::Stab); }
}
void AVSCharacter::BeginReload()
{
    if (UVSWeaponComponent* Weapon = GetEquippedWeapon(); Weapon && CanMatchCombat()) { Weapon->Reload(); }
}
void AVSCharacter::EquipRifle() { Loadout->RequestEquip(EVSEquipRequest::Rifle); }
void AVSCharacter::EquipPistol() { Loadout->RequestEquip(EVSEquipRequest::Pistol); }
// Request byte 3 (VSWeaponLoadoutRules::EncodeRequest(Slot::Knife)), never slot value 2.
void AVSCharacter::EquipKnife() { Loadout->RequestEquip(EVSEquipRequest::Knife); }
void AVSCharacter::EquipLast() { Loadout->RequestEquip(EVSEquipRequest::Last); }
void AVSCharacter::BeginJump() { if (CanMatchMove()) { Jump(); } }
void AVSCharacter::BeginCrouch() { if (CanMatchMove()) { Crouch(); } }
void AVSCharacter::EndCrouch() { if (CanMatchMove()) { UnCrouch(); } }
void AVSCharacter::BeginWalk() { bWalkHeld = CanMatchMove(); }
void AVSCharacter::EndWalk() { bWalkHeld = false; }

bool AVSCharacter::CanJumpInternal_Implementation() const
{
    // The engine adds !IsCrouched(); the jump count and movement-state checks stay.
    return JumpIsAllowedInternal();
}

void AVSCharacter::CheckJumpInput(float DeltaTime)
{
    // A jump from a ground crouch launches from standing height, then the held
    // crouch tucks in the air during this same move, so Ctrl+Space reaches as
    // high as Space then Ctrl. Runs in every predicted, replayed and server move.
    // Under a low ceiling UnCrouch fails and the jump starts crouched with no gain.
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    if (bPressedJump && JumpCurrentCount == 0 && IsCrouched() && Movement && Movement->IsMovingOnGround() && CanJump())
    {
        Movement->UnCrouch(false);
    }
    Super::CheckJumpInput(DeltaTime);
}

void AVSCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
    Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
    UpdatePrototypeVisuals();
}

void AVSCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
    Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
    UpdatePrototypeVisuals();
}

void AVSCharacter::UpdatePrototypeVisuals()
{
    const float Height = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() * 2.0f;
    const float BodyHeight = Height - 32.0f;
    BodyVisual->SetRelativeLocation(FVector(0.0f, 0.0f, BodyHeight * 0.5f));
    BodyVisual->SetRelativeScale3D(FVector(0.5f, 0.4f, BodyHeight / 100.0f));
    HeadVisual->SetRelativeLocation(FVector(0.0f, 0.0f, Height - 16.0f));
    HeadVisual->SetRelativeScale3D(FVector(0.32f));
    FirstPersonCamera->SetRelativeLocation(FVector(0.0f, 0.0f, Height * 0.5f - 24.0f));
    // Same frame as the capsule change, so a shot right after a crouch sees the new zones.
    HitZones->RefreshLayout();
}

bool AVSCharacter::IsHeadHit(const UPrimitiveComponent* Component) const
{
    return HitZones->ResolveZone(Component) == ValStrike::Damage::HitZone::Head;
}

FVector AVSCharacter::GetPawnViewLocation() const
{
    // Independent of the rendered camera and mesh smoothing on the server.
    return GetActorLocation() + FVector(0.0f, 0.0f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 24.0f);
}

void AVSCharacter::HandleHealthChanged()
{
    // The hit zones observe the same health delegate and disable themselves on death.
    OnRep_MatchGates();
}
