#include "VSGameMode.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerStart.h"
#include "VSCharacter.h"
#include "VSHUD.h"
#include "VSPlayerController.h"
#include "ValStrike.h"
#include "Server/VSServerSubsystem.h"
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
#include "Combat/VSHealthComponent.h"
#include "Combat/VSWeaponLoadoutComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#endif

AVSGameMode::AVSGameMode()
{
    DefaultPawnClass = AVSCharacter::StaticClass();
    HUDClass = AVSHUD::StaticClass();
    PlayerControllerClass = AVSPlayerController::StaticClass();
}

void AVSGameMode::BeginPlay()
{
    Super::BeginPlay();
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
    if (GetNetMode() == NM_Standalone && GetClass() == AVSGameMode::StaticClass()
        && GetWorld()->GetMapName().EndsWith(TEXT("VS_Graybox"))
        && FParse::Param(FCommandLine::Get(), TEXT("VSPracticeTarget")))
    {
        GetWorldTimerManager().SetTimer(PracticeTimer, this, &AVSGameMode::SpawnPracticeTarget, 0.8f, false);
    }
#endif
}

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
void AVSGameMode::SpawnPracticeTarget()
{
    if (PracticeSpawn.Equals(FTransform::Identity))
    {
        const APlayerController* PC = GetWorld()->GetFirstPlayerController();
        AVSCharacter* Player = PC ? Cast<AVSCharacter>(PC->GetPawn()) : nullptr;
        if (!Player)
        {
            GetWorldTimerManager().SetTimer(PracticeTimer, this, &AVSGameMode::SpawnPracticeTarget, 0.5f, false);
            return;
        }
        // All four graybox starts face an open lane with the floor at Z=0.
        const FRotator Facing(0.0, Player->GetActorRotation().Yaw, 0.0);
        FVector Location = Player->GetActorLocation() + Facing.Vector() * 300.0;
        Location.Z = Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0;
        PracticeSpawn = FTransform(Facing + FRotator(0.0, 180.0, 0.0), Location);
        Player->GetLoadoutComponent()->RequestEquip(EVSEquipRequest::Knife);
    }

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
    AVSCharacter* Target = GetWorld()->SpawnActor<AVSCharacter>(
        AVSCharacter::StaticClass(), PracticeSpawn, Params);
    if (!Target)
    {
        // Wait for the spot to clear if the player is standing on it.
        GetWorldTimerManager().SetTimer(PracticeTimer, this, &AVSGameMode::SpawnPracticeTarget, 1.0f, false);
        return;
    }
    UE_LOG(LogValStrike, Log, TEXT("Practice target %s ready at %s"), *Target->GetName(), *Target->GetActorLocation().ToString());
    Target->GetHealthComponent()->OnLifeStateChanged.AddWeakLambda(this, [this, Target]()
    {
        if (!Target->GetHealthComponent()->IsAlive())
        {
            Target->SetActorEnableCollision(false);
            Target->SetActorHiddenInGame(true);
            Target->SetLifeSpan(0.2f);
            GetWorldTimerManager().SetTimer(PracticeTimer, this, &AVSGameMode::SpawnPracticeTarget, 2.0f, false);
        }
    });
}
#endif

AActor* AVSGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
    const UCapsuleComponent* Capsule = GetDefault<AVSCharacter>()->GetCapsuleComponent();
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(
        Capsule->GetUnscaledCapsuleRadius(), Capsule->GetUnscaledCapsuleHalfHeight());
    FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(VSSpawnCheck), false);
    if (Player && Player->GetPawn())
    {
        QueryParams.AddIgnoredActor(Player->GetPawn());
    }

    APlayerStart* BestStart = nullptr;
    double BestDistanceSquared = -1.0;
    for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
    {
        APlayerStart* Start = *It;
        if (GetWorld()->OverlapBlockingTestByChannel(Start->GetActorLocation(),
            FQuat::Identity, ECC_Pawn, Shape, QueryParams))
        {
            continue;
        }

        double NearestPlayerSquared = TNumericLimits<double>::Max();
        for (TActorIterator<AVSCharacter> CharacterIt(GetWorld()); CharacterIt; ++CharacterIt)
        {
            if (!Player || *CharacterIt != Player->GetPawn())
            {
                NearestPlayerSquared = FMath::Min(NearestPlayerSquared,
                    FVector::DistSquared(Start->GetActorLocation(), CharacterIt->GetActorLocation()));
            }
        }
        if (NearestPlayerSquared > BestDistanceSquared)
        {
            BestStart = Start;
            BestDistanceSquared = NearestPlayerSquared;
        }
    }

    if (!BestStart)
    {
        UE_LOG(LogValStrike, Warning, TEXT("No unobstructed PlayerStart; add free starts to the graybox map."));
    }
    return BestStart;
}

void AVSGameMode::PreLogin(const FString& Options, const FString& Address,
    const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
    Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
    if (const UVSServerSubsystem* Server = UVSServerSubsystem::Get(this))
    {
        Server->CheckAdmission(Options, Address, UniqueId, ErrorMessage);
    }
}
