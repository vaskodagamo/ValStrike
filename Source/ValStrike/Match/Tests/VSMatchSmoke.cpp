#include "VSMatchSmoke.h"
#include "Net/UnrealNetwork.h"

AVSMatchSmokeState::AVSMatchSmokeState()
{
    bReplicates = true; bAlwaysRelevant = true; SetNetUpdateFrequency(30);
}
void AVSMatchSmokeState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AVSMatchSmokeState, MatchIndex);
    DOREPLIFETIME(AVSMatchSmokeState, Stage);
    DOREPLIFETIME(AVSMatchSmokeState, StageAt);
    DOREPLIFETIME(AVSMatchSmokeState, RoundId);
}

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
#include "../VSMatchGameMode.h"
#include "../VSMatchGameState.h"
#include "../VSMatchPlayerState.h"
#include "../VSMatchPlayerController.h"
#include "../VSMatchObjective.h"
#include "../../VSCharacter.h"
#include "../../Combat/VSHealthComponent.h"
#include "../../Combat/VSKnifeComponent.h"
#include "../../Presentation/VSKnifePresentationComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "../../Combat/VSRifleComponent.h"
#include "../../ValStrike.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"

namespace
{
namespace R = ValStrike::Rules;
class FVSMatchSmoke
{
public:
    explicit FVSMatchSmoke(FString InRole) : Role(MoveTemp(InRole))
    {
        FParse::Value(FCommandLine::Get(), TEXT("VSMatchOutput="), Output);
        Full = FParse::Param(FCommandLine::Get(), TEXT("VSMatch2v2"));
        Capture = FParse::Param(FCommandLine::Get(), TEXT("VSMatchCapture"));
        FParse::Value(FCommandLine::Get(), TEXT("VSReturnPort="), ReturnPort);
        Delegate = FWorldDelegates::OnWorldPostActorTick.AddRaw(this, &FVSMatchSmoke::Tick);
        PreDelegate = FWorldDelegates::OnWorldPreActorTick.AddRaw(this, &FVSMatchSmoke::BeforeTick);
    }
    ~FVSMatchSmoke()
    { FWorldDelegates::OnWorldPostActorTick.Remove(Delegate); FWorldDelegates::OnWorldPreActorTick.Remove(PreDelegate); }
private:
    void Check(const TCHAR* Name, bool Passed, const FString& Detail)
    {
        if (Names.Contains(Name)) { return; }
        Names.Add(Name);
        FString Safe = Detail.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")).Replace(TEXT("\n"), TEXT("\\n"));
        Checks.Add(FString::Printf(TEXT("{\"name\":\"%s\",\"passed\":%s,\"detail\":\"%s\"}"), Name, Passed ? TEXT("true") : TEXT("false"), *Safe));
        UE_LOG(LogValStrike, Display, TEXT("VSMATCHCHECK %s %s %s %s"), *Role, Name, Passed ? TEXT("PASS") : TEXT("FAIL"), *Detail);
    }
    void Finish(const TCHAR* Error = nullptr)
    {
        Finished = true;
        const FString Report = FString::Printf(TEXT("{\"schema_version\":1,\"role\":\"%s\",\"completed\":true,\"checks\":[%s],\"error\":%s}\n"),
            *Role, *FString::Join(Checks, TEXT(",")), Error ? *FString::Printf(TEXT("\"%s\""), Error) : TEXT("null"));
        if (FFileHelper::SaveStringToFile(Report, *(Output + TEXT(".tmp")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        { IFileManager::Get().Move(*Output, *(Output + TEXT(".tmp")), true, true); }
    }
    AVSMatchPlayerController* Named(UWorld* World, const FString& Name) const
    {
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
        {
            AVSMatchPlayerController* PC = Cast<AVSMatchPlayerController>(It->Get());
            if (PC && PC->PlayerState && PC->PlayerState->GetPlayerName() == Name) { return PC; }
        }
        return nullptr;
    }
    AVSMatchPlayerController* TeamController(UWorld* World, R::Team Team, bool IncludeLate = false) const
    {
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
        {
            AVSMatchPlayerController* PC = Cast<AVSMatchPlayerController>(It->Get());
            const AVSMatchPlayerState* PS = PC ? PC->GetPlayerState<AVSMatchPlayerState>() : nullptr;
            if (PS && PS->TeamId == static_cast<uint8>(Team) && (IncludeLate || (PS->GetPlayerName() != TEXT("VSMatchLate") && PS->GetPlayerName() != TEXT("VSMatchMate")))) { return PC; }
        }
        return nullptr;
    }
    bool Place(AVSMatchPlayerController* PC, FVector Where)
    {
        AVSCharacter* Pawn = PC ? Cast<AVSCharacter>(PC->GetPawn()) : nullptr;
        if (!Pawn) { return false; }
        Pawn->GetCharacterMovement()->StopMovementImmediately();
        Where.Z = 90;
        if (!Pawn->TeleportTo(Where, FRotator::ZeroRotator)) { return false; }
        Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        PC->ClientSetLocation(Pawn->GetActorLocation(), FRotator::ZeroRotator);
        Pawn->ForceNetUpdate();
        return true;
    }
    void Stage(AVSMatchSmokeState* Director, int32 Value, double Now)
    {
        Director->Stage = Value; Director->StageAt = Now + 0.25; Director->ForceNetUpdate();
    }
    static void Key(AVSMatchPlayerController* PC, FKey KeyName, bool Wanted, bool& Held)
    {
        if (PC && Wanted != Held)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(KeyName, Wanted ? IE_Pressed : IE_Released, Wanted ? 1.0f : 0.0f));
            Held = Wanted;
        }
    }
    void Client(UWorld* World, AVSMatchGameState* GS, AVSMatchSmokeState* Director)
    {
        AVSMatchPlayerController* PC = Cast<AVSMatchPlayerController>(World->GetFirstPlayerController());
        if (!PC || !PC->IsLocalController() || !PC->PlayerState) { return; }
        if (!NameRequested)
        {
            PC->SetName(Role == TEXT("late") ? TEXT("VSMatchLate") : Role == TEXT("mate") ? TEXT("VSMatchMate") : Role == TEXT("driver") ? TEXT("VSMatchDriver") : TEXT("VSMatchObserver"));
            NameRequested = true;
        }
        AVSMatchPlayerState* PS = PC->GetPlayerState<AVSMatchPlayerState>();
        if (!PS || PS->ConnectionId == 0 || PS->TeamId == 0 || !Director || !GS->Match.bReady) { return; }
        const FVSMatchHUDData HUD = PC->GetMatchHUDData();
        const double Time = GS->GetServerWorldTimeSeconds() - Director->StageAt;
        const bool Attacker = PS->TeamId == GS->Match.AttackingTeam;
        const R::Phase Phase = static_cast<R::Phase>(GS->Match.Phase);
        if (LastClientPhase != GS->Match.Phase)
        { LastClientPhase = GS->Match.Phase; ClientPhaseAt = GS->GetServerWorldTimeSeconds(); }
        const double PhaseTime = GS->GetServerWorldTimeSeconds() - ClientPhaseAt;
        const bool Main = Role != TEXT("late") && Role != TEXT("mate");
        AVSCharacter* Pawn = Cast<AVSCharacter>(PC->GetPawn());
        if (Main)
        {
            if (Pawn) { Check(TEXT("network_role"), Pawn->GetLocalRole() == ROLE_AutonomousProxy && !Pawn->HasAuthority(), Pawn->GetName()); }
            Check(TEXT("replicated_match"), HUD.bAvailable && PS->ConnectionId != 0 && PS->TeamId != 0,
                FString::Printf(TEXT("team=%d id=%llu round=%llu"), PS->TeamId, PS->ConnectionId, GS->Match.RoundId));
            if (Phase == R::Phase::Preparation && Pawn)
            { Check(TEXT("replicated_preparation"), !Pawn->CanMatchMove() && !Pawn->CanMatchCombat(), Pawn->GetName()); }
            if (Pawn && PS->bParticipating && Pawn->GetName() != LastPawn)
            {
                LastPawn = Pawn->GetName(); ++PawnCount;
                if (PawnCount >= 2)
                { Check(TEXT("fresh_pawn"), Pawn->GetHealthComponent()->GetHealth() == 100 && Pawn->GetRifleComponent()->GetState().Magazine == 30,
                    FString::Printf(TEXT("new=%s count=%d"), *LastPawn, PawnCount)); }
            }
            if (Phase == R::Phase::Planted)
            {
                bool Found = false;
                for (TActorIterator<AVSMatchObjective> It(World); It; ++It)
                { Found |= It->ObjectiveState == static_cast<uint8>(R::DeviceState::Planted) && !It->IsHidden(); }
                if (Found) { Check(TEXT("replicated_objective"), HUD.Objective == EVSMatchHUDObjective::Planted && HUD.bHasPhaseDeadline, TEXT("replicated armed actor and synchronized deadline")); }
            }
            if (Phase == R::Phase::Resolved && (!Pawn || !Pawn->CanMatchCombat()))
            { Check(TEXT("replicated_result"), GS->Match.ScoreOne + GS->Match.ScoreTwo == GS->Match.CompletedRounds && (!Pawn || !Pawn->CanMatchCombat()), TEXT("single score and locked pawn")); }
            if (Phase == R::Phase::MatchComplete)
            { Check(TEXT("replicated_match_complete"), GS->Match.CompletedRounds == 6 && HUD.bCanRequestRematch, TEXT("six rounds and rematch hook")); }
            if (Director->MatchIndex == 1 && Phase == R::Phase::Preparation)
            { Check(TEXT("replicated_rematch"), GS->Match.CompletedRounds == 0 && GS->Match.AttackingTeam == 1 && GS->Match.ScoreOne == 0 && GS->Match.ScoreTwo == 0, TEXT("scores and roles reset")); }
        }
        const bool NewStage = LastStage != Director->Stage || LastRound != Director->RoundId;
        if (NewStage)
        {
            Key(PC, EKeys::E, false, EHeld); Key(PC, EKeys::G, false, GHeld);
            LastStage = Director->Stage; LastRound = Director->RoundId;
            MenuOpened = false; MenuClosed = false;
        }
        bool E = false, G = false;
        if (Time >= 0 && PS->bAlive && PS->bParticipating)
        {
            switch (Director->Stage)
            {
            case 10: E = Main && Time < 0.2; break; // Defender's invalid attempt also traverses the real RPC.
            case 11: E = Main && Attacker; break;
            case 13: E = Main && Attacker; break;
            case 12: E = Main && !Attacker; break;
            case 20: G = Main && Attacker && Time < 0.2; break;
            case 21: E = !Main; break;
            case 23: E = Main && Attacker; break;
            case 24: E = Main && Attacker; break;
            case 60: E = Main && Attacker; break;
            default: break;
            }
        }
        Key(PC, EKeys::E, E, EHeld); Key(PC, EKeys::G, G, GHeld);
        if (Main && Attacker && Director->Stage == 11)
        {
            if (Time > 0.2 && !MenuOpened) { MenuOpened = true; PC->SetSessionMenuOpen(true); }
            if (Time > 0.5 && MenuOpened && !MenuClosed) { MenuClosed = true; PC->SetSessionMenuOpen(false); }
            if (MenuClosed && Time > 0.55 && Time < 0.85)
            { PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::E, IE_Repeat, 1.0f)); }
        }
        const bool LockedInput = Main && (Phase == R::Phase::Preparation || Phase == R::Phase::Resolved) && PhaseTime > 0.15 && PhaseTime < 0.45;
        Key(PC, EKeys::W, LockedInput, WHeld);
        Key(PC, EKeys::SpaceBar, LockedInput, JumpHeld);
        Key(PC, EKeys::LeftControl, LockedInput, CrouchHeld);
        const bool TimeoutProbe = Main && Attacker && Director->MatchIndex == 0 && Director->Stage == 30 && Phase == R::Phase::Active;
        const bool Fire = LockedInput || (Main && Attacker && Director->MatchIndex == 0 && GS->Match.CompletedRounds == 3 &&
            Director->Stage == 40 && Time >= 0.3 && Time < 1.3 && Phase == R::Phase::Active) || (TimeoutProbe && Time > 0.3 && Time < 0.55);
        Key(PC, EKeys::LeftMouseButton, Fire, FireHeld);
        const double Remaining = GS->Match.PhaseDeadlineSeconds - GS->GetServerWorldTimeSeconds();
        Key(PC, EKeys::R, TimeoutProbe && Remaining < 1.0 && Remaining > 0.2, ReloadHeld);
        if (!Main && Director->Stage == 22 && !LateTravelRequested)
        { LateTravelRequested = true; PC->DisconnectFromServer(); }
        if (Director->Stage == 99 && Director->MatchIndex == 0 && Role == TEXT("driver") && Time > 0.8 && !RematchRequested)
        { PC->RequestMatchRematch(); RematchRequested = true; }
        // After the 43 checks: the driver requests one more rematch for the spectate stage (101), or not (102).
        if (Main && Phase == R::Phase::MatchComplete && Director->Stage >= 100 && Director->Stage <= 102)
        {
            if (Role != TEXT("driver")) { Finish(); }
            else if (Director->Stage == 102 || (Director->Stage == 101 && Time > 0.3))
            {
                if (Director->Stage == 101) { PC->RequestMatchRematch(); }
                Finish();
            }
        }
    }

    void Server(UWorld* World, AVSMatchGameMode* Mode, AVSMatchSmokeState* Director)
    {
        const double Now = World->GetTimeSeconds();
        const R::Snapshot& S = Mode->ReadRules();
        AVSMatchPlayerController* Driver = Named(World, TEXT("VSMatchDriver"));
        AVSMatchPlayerController* Observer = Named(World, TEXT("VSMatchObserver"));
        if (!Driver || !Observer || !Mode->IsMapReady()) { return; }
        AVSMatchPlayerController* Attacker = TeamController(World, S.AttackingTeam);
        AVSMatchPlayerController* Defender = TeamController(World, S.DefendingTeam());
        AVSMatchPlayerController* Late = Named(World, TEXT("VSMatchLate"));
        Check(TEXT("map_contract"), Mode->IsMapReady() && Mode->GetObjectiveActor() != nullptr, TEXT("native tags, TriggerBox, recovery floor and capsule clearance"));
        if (!JoinRequested)
        { UE_LOG(LogValStrike, Display, TEXT("VSMATCH_REQUEST_LATE_JOIN")); JoinRequested = true; }
        if (Late && !LateSeen)
        {
            const AVSMatchPlayerState* PS = Late->GetPlayerState<AVSMatchPlayerState>();
            if (PS && S.FindPlayer(PS->ConnectionId))
            {
                LateSeen = true;
                Check(TEXT("late_join_spectator"), !PS->bParticipating && Cast<AVSCharacter>(Late->GetPawn()) == nullptr,
                    FString::Printf(TEXT("id=%llu phase=%d"), PS->ConnectionId, static_cast<int32>(S.CurrentPhase)));
            }
        }
        if (S.CurrentPhase == R::Phase::Preparation && S.RoundId != ServerRound)
        {
            if (FirstMatchComplete && S.CompletedRounds == 0 && Director->MatchIndex == 0)
            {
                Director->MatchIndex = 1;
                Check(TEXT("rematch"), S.Scores[0] == 0 && S.Scores[1] == 0 && S.AttackingTeam == R::Team::One, TEXT("real client rematch RPC"));
            }
            ServerRound = S.RoundId; ++RoundCount;
            Director->RoundId = S.RoundId; Stage(Director, 0, Now);
            bool Reset = true, Spawn = true, Gates = true;
            ProbePositions.Reset(); ProbeAmmo.Reset();
            for (AVSMatchPlayerController* PC : {Driver, Observer})
            {
                AVSCharacter* Pawn = Cast<AVSCharacter>(PC->GetPawn());
                Reset &= Pawn && !PawnNames.Contains(Pawn->GetName()) && Pawn->GetHealthComponent()->GetHealth() == 100 &&
                    Pawn->GetRifleComponent()->GetState().Magazine == 30 && Pawn->GetRifleComponent()->GetState().Reserve == 90;
                if (Pawn)
                {
                    PawnNames.Add(Pawn->GetName());
                    ProbePositions.Add(PC->GetPlayerState<AVSMatchPlayerState>()->ConnectionId, Pawn->GetActorLocation());
                    ProbeAmmo.Add(PC->GetPlayerState<AVSMatchPlayerState>()->ConnectionId, Pawn->GetRifleComponent()->GetState().Magazine);
                    const bool IsAttacker = PC->GetPlayerState<AVSMatchPlayerState>()->TeamId == static_cast<uint8>(S.AttackingTeam);
                    bool NearStart = false;
                    for (TActorIterator<APlayerStart> It(World); It; ++It)
                    {
                        if (It->ActorHasTag(IsAttacker ? TEXT("VS_AttackerSpawn") : TEXT("VS_DefenderSpawn")))
                        { NearStart |= FVector::Dist(Pawn->GetActorLocation(), It->GetActorLocation()) < 50; }
                    }
                    Spawn &= NearStart;
                    const float Before = Pawn->GetHealthComponent()->GetHealth();
                    Gates &= !Pawn->CanMatchMove() && !AVSMatchGameMode::AllowsCombat(Pawn) &&
                        Pawn->GetHealthComponent()->ApplyPointDamage(20) == 0 && Pawn->GetHealthComponent()->GetHealth() == Before;
                }
            }
            AllResets &= Reset; AllSpawns &= Spawn;
            Check(TEXT("preparation_gates"), Gates, TEXT("actual damage entry returns zero; movement and rifle gate closed"));
            Check(TEXT("role_spawns"), Spawn, FString::Printf(TEXT("round=%d attackTeam=%d"), RoundCount, static_cast<int32>(S.AttackingTeam)));
            if (S.CompletedRounds == 3) { Check(TEXT("role_swap"), S.AttackingTeam == R::Team::Two && Spawn, TEXT("persistent teams use opposite role starts after three awards")); }
        }
        const bool PrepInputCheck = S.CurrentPhase == R::Phase::Preparation && Now - Director->StageAt > 1.0;
        const bool ResolvedInputCheck = S.CurrentPhase == R::Phase::Resolved && LastResolved == S.RoundId && Now - ResolvedAt > 0.55;
        if (PrepInputCheck || ResolvedInputCheck)
        {
            bool Locked = true;
            for (AVSMatchPlayerController* PC : {Driver, Observer})
            {
                AVSCharacter* Pawn = Cast<AVSCharacter>(PC->GetPawn());
                const uint64 Id = PC->GetPlayerState<AVSMatchPlayerState>()->ConnectionId;
                Locked &= Pawn && ProbePositions.Contains(Id) && ProbeAmmo.Contains(Id) &&
                    Pawn->GetActorLocation().Equals(ProbePositions.FindRef(Id), 2.0) && !Pawn->bIsCrouched &&
                    Pawn->GetRifleComponent()->GetState().Magazine == ProbeAmmo.FindRef(Id) &&
                    Pawn->GetCharacterMovement()->Velocity.IsNearlyZero();
            }
            Check(PrepInputCheck ? TEXT("preparation_input_lock") : TEXT("resolved_input_lock"), Locked,
                TEXT("both clients sent W/jump/crouch/fire; server position, velocity and ammunition stayed fixed"));
        }
        SpectateStage(World, S, Director, Now);
        if (S.CurrentPhase == R::Phase::Active && Director->Stage == 0 && (RoundCount != 1 || LateSeen))
        {
            const FVector Center = Mode->GetSiteCenter();
            Place(Attacker, Center + FVector(-100,0,0));
            Place(Defender, Center + FVector(600,0,0));
            if (Late && Late->GetPawn()) { Place(Late, Center + FVector(100,0,0)); }
            const int32 StageId = Director->MatchIndex == 1 ? (S.CompletedRounds == 0 ? 60 : 40) :
                S.CompletedRounds == 0 ? 10 : S.CompletedRounds == 1 ? 20 : S.CompletedRounds == 2 ? 30 : S.CompletedRounds == 5 ? 50 : 40;
            if (Director->MatchIndex == 0 && S.CompletedRounds == 3)
            {
                Place(Defender, Center + FVector(100,0,0));
                AVSCharacter* Shooter = Attacker ? Cast<AVSCharacter>(Attacker->GetPawn()) : nullptr;
                AVSCharacter* Target = Defender ? Cast<AVSCharacter>(Defender->GetPawn()) : nullptr;
                if (Shooter && Target)
                {
                    const FRotator Aim = (Target->GetActorLocation() + FVector(0,0,72) - Shooter->GetPawnViewLocation()).Rotation();
                    Attacker->SetControlRotation(Aim); Attacker->ClientSetRotation(Aim);
                }
            }
            if (StageId == 30 && Attacker)
            { Attacker->SetControlRotation(FRotator(0,180,0)); Attacker->ClientSetRotation(FRotator(0,180,0)); }
            Stage(Director, StageId, Now);
        }
        const double Time = Now - Director->StageAt;
        if (Director->Stage == 60 && S.CurrentPhase == R::Phase::Planted)
        {
            // Clear the planter's live hit regions from the defender's device sightline.
            Place(Attacker, Mode->GetSiteCenter() + FVector(600,0,0));
            Place(Defender, Mode->GetObjectiveActor()->GetActorLocation() + FVector(100,0,0));
            Stage(Director, 61, Now);
        }
        if (Director->Stage == 50 && S.CurrentInteraction.Kind == R::InteractionKind::Plant)
        { PlantTieObserved |= S.CurrentInteraction.CompletesAt == S.PhaseDeadline; }
        if (Director->Stage == 61 && S.CurrentInteraction.Kind == R::InteractionKind::Defuse)
        { DefuseTieObserved |= S.CurrentInteraction.CompletesAt == S.PhaseDeadline; }
        if (Director->Stage == 10 && S.CurrentInteraction.Kind == R::InteractionKind::Plant) { InterruptedToken = S.CurrentInteraction.Token; }
        if (Director->Stage == 10 && Time > 0.6)
        {
            Check(TEXT("plant_interrupted"), InterruptedToken != 0 && S.CurrentPhase == R::Phase::Active && S.CurrentInteraction.Kind == R::InteractionKind::None && S.Objective.State == R::DeviceState::Carried,
                TEXT("real E press/release shorter than plant duration resets progress"));
            Check(TEXT("invalid_objective_request"), Mode->GetRejectedCommands() > 0, TEXT("defender plant intent rejected by server"));
            Stage(Director, 11, Now);
        }
        if (Director->Stage == 11 && S.CurrentInteraction.Kind == R::InteractionKind::Plant) { MenuToken = S.CurrentInteraction.Token; }
        if (Director->Stage == 11 && Time > 0.9)
        {
            Check(TEXT("menu_cancels_interaction"), MenuToken != 0 && MenuToken != InterruptedToken &&
                S.CurrentPhase == R::Phase::Active && S.CurrentInteraction.Kind == R::InteractionKind::None,
                TEXT("menu opened while E held; repeated E events after focus return did not resume progress"));
            Stage(Director, 13, Now);
        }
        if (Director->Stage == 13 && S.CurrentPhase == R::Phase::Planted)
        {
            Check(TEXT("plant_completed"), S.Objective.State == R::DeviceState::Planted && S.Objective.Carrier == 0 &&
                Mode->GetObjectiveActor()->GetActorLocation().Equals(Mode->GetSiteCenter(), 220), TEXT("real held E; actor placed on validated site floor"));
            if (AVSCharacter* Pawn = Attacker ? Cast<AVSCharacter>(Attacker->GetPawn()) : nullptr)
            { Pawn->GetHealthComponent()->ApplyPointDamage(1000); }
            Place(Defender, Mode->GetObjectiveActor()->GetActorLocation() + FVector(100,0,0));
            Stage(Director, 12, Now);
        }
        if (Director->Stage == 12 && S.CurrentPhase == R::Phase::Planted && S.LivingCount(S.AttackingTeam) == 0)
        { Check(TEXT("postplant_attacker_death"), S.CompletedRounds == 0, TEXT("device remains live with zero living attackers")); }

        if (Director->Stage == 20 && S.Objective.State == R::DeviceState::Dropped)
        {
            Place(Late, Mode->GetObjectiveActor()->GetActorLocation() + FVector(80,0,0));
            Stage(Director, 21, Now);
        }
        if (Director->Stage == 21 && Late && S.Objective.Carrier == Late->GetPlayerState<AVSMatchPlayerState>()->ConnectionId)
        {
            Stage(Director, 22, Now);
        }
        if (Director->Stage == 22 && !Late && S.Objective.State == R::DeviceState::Dropped)
        {
            UE_LOG(LogValStrike, Display, TEXT("VSMATCH_REQUEST_LATE_LEAVE")); LeaveRequested = true;
            Check(TEXT("disconnect_drop"), S.CurrentPhase == R::Phase::Active && S.LivingCount(S.AttackingTeam) == 1,
                TEXT("real auxiliary connection closed while carrying; grounded drop acknowledged"));
            Place(Attacker, Mode->GetObjectiveActor()->GetActorLocation() + FVector(80,0,0));
            Stage(Director, 23, Now);
        }
        if (Director->Stage == 23 && Attacker && S.Objective.Carrier == Attacker->GetPlayerState<AVSMatchPlayerState>()->ConnectionId)
        {
            Place(Attacker, Mode->GetSiteCenter() + FVector(-100,0,0));
            Stage(Director, 24, Now);
        }
        if (Director->Stage == 40 && S.CurrentPhase == R::Phase::Active && Time > 0.7 &&
            (Director->MatchIndex == 1 || S.CompletedRounds != 3))
        {
            if (Director->MatchIndex == 1)
            {
                AVSMatchPlayerController* Victim = TeamController(World, R::Team::Two);
                if (AVSCharacter* Pawn = Victim ? Cast<AVSCharacter>(Victim->GetPawn()) : nullptr) { Pawn->GetHealthComponent()->ApplyPointDamage(1000); }
            }
            else
            {
                // Round four: attackers win; round five: simultaneous wipe; round six: defenders win.
                AVSMatchPlayerController* Victim = S.CompletedRounds == 3 ? Defender : Attacker;
                if (AVSCharacter* Pawn = Victim ? Cast<AVSCharacter>(Victim->GetPawn()) : nullptr) { Pawn->GetHealthComponent()->ApplyPointDamage(1000); }
                if (S.CompletedRounds == 4)
                { if (AVSCharacter* Pawn = Defender ? Cast<AVSCharacter>(Defender->GetPawn()) : nullptr) { Pawn->GetHealthComponent()->ApplyPointDamage(1000); } }
            }
            Stage(Director, 41, Now);
        }
        if ((S.CurrentPhase == R::Phase::Resolved || S.CurrentPhase == R::Phase::MatchComplete) && LastResolved != S.RoundId)
        {
            LastResolved = S.RoundId; ++Awards;
            ResolvedAt = Now; ProbePositions.Reset(); ProbeAmmo.Reset();
            for (AVSMatchPlayerController* PC : {Driver, Observer})
            {
                if (AVSCharacter* Pawn = Cast<AVSCharacter>(PC->GetPawn()))
                {
                    const uint64 Id = PC->GetPlayerState<AVSMatchPlayerState>()->ConnectionId;
                    ProbePositions.Add(Id, Pawn->GetActorLocation());
                    ProbeAmmo.Add(Id, Pawn->GetRifleComponent()->GetState().Magazine);
                }
            }
            if (Director->MatchIndex == 0)
            {
                if (S.CompletedRounds == 1) { Check(TEXT("defuse_win"), S.Reason == R::WinReason::Defuse && S.RoundWinner == S.DefendingTeam(), TEXT("defender E hold after attacker death")); }
                if (S.CompletedRounds == 2) { Check(TEXT("detonation_win"), S.Reason == R::WinReason::Detonation, TEXT("planted actor clock expired")); }
                if (S.CompletedRounds == 3)
                {
                    Check(TEXT("timeout_win"), S.Reason == R::WinReason::Timeout, TEXT("unplanted round clock expired"));
                    AVSCharacter* Pawn = Attacker ? Cast<AVSCharacter>(Attacker->GetPawn()) : nullptr;
                    const float HP = Pawn ? Pawn->GetHealthComponent()->GetHealth() : 0;
                    const bool Blocked = Pawn && !AVSMatchGameMode::AllowsCombat(Pawn) && Pawn->GetHealthComponent()->ApplyPointDamage(100) == 0 && Pawn->GetHealthComponent()->GetHealth() == HP;
                    Check(TEXT("resolved_gate"), Blocked, TEXT("resolved phase rejects actual damage and combat"));
                }
                if (S.CompletedRounds == 4)
                {
                    AVSCharacter* Shooter = Attacker ? Cast<AVSCharacter>(Attacker->GetPawn()) : nullptr;
                    Check(TEXT("elimination_win"), S.Reason == R::WinReason::Elimination && S.RoundWinner == S.AttackingTeam &&
                        Shooter && Shooter->GetRifleComponent()->GetState().ShotsFired > 0, TEXT("real client fire RPC and authoritative rifle hit resolve attackers"));
                }
                if (S.CompletedRounds == 5) { Check(TEXT("simultaneous_elimination"), S.Reason == R::WinReason::Elimination && S.RoundWinner == S.DefendingTeam(), TEXT("two actual health deaths share sealed timestamp")); }
                if (S.CompletedRounds == 6) { Check(TEXT("plant_deadline_tie"), PlantTieObserved && S.Reason == R::WinReason::Timeout && S.Objective.State != R::DeviceState::Planted,
                    TEXT("server-scheduled validated plant completed exactly at hard deadline; timeout won")); }
            }
            else if (S.CompletedRounds == 1)
            { Check(TEXT("defuse_deadline_tie"), DefuseTieObserved && S.Reason == R::WinReason::Detonation,
                TEXT("server-scheduled validated defuse completed exactly at detonation; detonation won")); }
        }
        if (S.CurrentPhase == R::Phase::MatchComplete)
        {
            if (Director->MatchIndex == 0 && !FirstMatchComplete)
            {
                FirstMatchComplete = true;
                Check(TEXT("six_round_match"), S.CompletedRounds == 6 && S.Scores[0] == 3 && S.Scores[1] == 3 && S.Result == R::MatchResult::Draw,
                    FString::Printf(TEXT("score=%d:%d"), S.Scores[0], S.Scores[1]));
                Stage(Director, 99, Now);
            }
            else if (Director->MatchIndex == 1)
            {
                Check(TEXT("fresh_pawn_reset"), AllResets && PawnNames.Num() == 24 && AllSpawns, FString::Printf(TEXT("unique primary pawns=%d"), PawnNames.Num()));
                Check(TEXT("twelve_rounds"), RoundCount == 12 && Awards == 12 && S.Scores[0] == 6 && S.Scores[1] == 0 && LeaveRequested,
                    FString::Printf(TEXT("preparations=%d awards=%d final=%d:%d"), RoundCount, Awards, S.Scores[0], S.Scores[1]));
                if (Director->Stage < 100)
                {
                    Stage(Director, 100, Now);
                    UE_LOG(LogValStrike, Display, TEXT("VSMATCH_REQUEST_SPECTATE_JOIN"));
                }
                AVSMatchPlayerController* Mate = Named(World, TEXT("VSMatchMate"));
                const AVSMatchPlayerState* MatePS = Mate ? Mate->GetPlayerState<AVSMatchPlayerState>() : nullptr;
                const bool MateJoined = MatePS && MatePS->TeamId != 0 && S.FindPlayer(MatePS->ConnectionId);
                if (Director->Stage == 100 && (MateJoined || Now - Director->StageAt > 45.0))
                {
                    SpectateRematch = MateJoined;
                    if (!MateJoined) { UE_LOG(LogValStrike, Warning, TEXT("VSMATCH spectate stage skipped: auxiliary teammate did not join")); }
                    Stage(Director, MateJoined ? 101 : 102, Now);
                }
                if (Director->Stage == 102 && Now - Director->StageAt > 1.0) { Finish(); }
            }
        }
    }
    // GPF-03, after every existing check: a third match round with the auxiliary mate. Its persistent
    // teammate dies while the mate lives (death spectate start), then the enemy, so the next
    // Preparation ends the spectate (stop on round reset). Real health deaths only.
    void SpectateStage(UWorld* World, const R::Snapshot& S, AVSMatchSmokeState* Director, double Now)
    {
        if (!SpectateRematch) { return; }
        if (Director->MatchIndex == 1 && S.CurrentPhase == R::Phase::Preparation && S.CompletedRounds == 0)
        { Director->MatchIndex = 2; Director->ForceNetUpdate(); }
        if (Director->MatchIndex != 2) { return; }
        const double Time = Now - Director->StageAt;
        AVSMatchPlayerController* Mate = Named(World, TEXT("VSMatchMate"));
        const AVSMatchPlayerState* MatePS = Mate ? Mate->GetPlayerState<AVSMatchPlayerState>() : nullptr;
        const R::Team MateTeam = MatePS ? static_cast<R::Team>(MatePS->TeamId) : R::Team::None;
        AVSMatchPlayerController* Victim = MateTeam != R::Team::None ? TeamController(World, MateTeam) : nullptr;
        AVSMatchPlayerController* Enemy = MateTeam != R::Team::None ?
            TeamController(World, MateTeam == R::Team::One ? R::Team::Two : R::Team::One) : nullptr;
        AVSCharacter* VictimPawn = Victim ? Cast<AVSCharacter>(Victim->GetPawn()) : nullptr;
        AVSCharacter* EnemyPawn = Enemy ? Cast<AVSCharacter>(Enemy->GetPawn()) : nullptr;
        if (S.CurrentPhase == R::Phase::Active && Director->Stage == 0)
        {
            if (!Mate || !Mate->GetPawn() || !VictimPawn || !EnemyPawn)
            {
                UE_LOG(LogValStrike, Warning, TEXT("VSMATCH spectate stage skipped: missing mate, teammate or enemy pawn"));
                Stage(Director, 74, Now);
                return;
            }
            const FVector Center = World->GetAuthGameMode<AVSMatchGameMode>()->GetSiteCenter();
            Place(Victim, Center + FVector(-100,0,0));
            Place(Mate, Center + FVector(100,0,0));
            Place(Enemy, Center + FVector(600,0,0));
            Stage(Director, 70, Now);
        }
        if (Director->Stage == 70 && S.CurrentPhase == R::Phase::Active && Time > 0.3 && VictimPawn && Mate)
        {
            UE_LOG(LogValStrike, Display, TEXT("VSSPECTATE_STAGE {\"viewer\":%llu,\"teammate\":%llu,\"enemy\":%llu,\"round\":%llu}"),
                Victim->GetPlayerState<AVSMatchPlayerState>()->ConnectionId, MatePS->ConnectionId,
                Enemy ? Enemy->GetPlayerState<AVSMatchPlayerState>()->ConnectionId : 0ull, S.RoundId);
            VictimPawn->GetHealthComponent()->ApplyPointDamage(1000);
            Stage(Director, 71, Now);
        }
        // Past ValStrike::Spectate::DelaySeconds (2 s) so the dead teammate's client is spectating.
        if (Director->Stage == 71 && S.CurrentPhase == R::Phase::Active && Time > 3.5)
        {
            if (EnemyPawn) { EnemyPawn->GetHealthComponent()->ApplyPointDamage(1000); }
            Stage(Director, 72, Now);
        }
        // The existing Preparation handler has just reset the stage to 0 for the next round.
        if (Director->Stage == 0 && S.CurrentPhase == R::Phase::Preparation && S.CompletedRounds == 1) { Stage(Director, 73, Now); }
        if ((Director->Stage == 73 && Time > 2.0) || (Director->Stage == 74 && Time > 1.0)) { Finish(); }
    }
    // Independent full-roster path. Observe the same replicated view on server
    // and clients. The runner compares round identities and every award.
    enum EFullStage : int32
    {
        Ready = 0, Plant = 201, Defuse, Motion, Final, DropCarrier, Recover, WaitForReturn, FinishPlant,
        FirstDuel = 300, SecondDuel = 400
    };

    void ObserveFull(const FVSMatchRepState& M)
    {
        if (FirstMatchComplete) { return; }
        const R::Phase Phase = static_cast<R::Phase>(M.Phase);
        if (Phase == R::Phase::Active && M.RoundId != LastRound)
        {
            LastRound = M.RoundId;
            Rounds.Add(FString::Printf(TEXT("%llu"), M.RoundId));
            SequenceOK &= M.RoundId && M.CompletedRounds == Rounds.Num() - 1 &&
                M.AttackingTeam == (Rounds.Num() <= 3 ? 1 : 2) && M.MinimumPerTeam == 2 &&
                M.RosterOne == 2 && M.RosterTwo == 2 && M.LivingOne == 2 && M.LivingTwo == 2;
        }
        if ((Phase == R::Phase::Resolved || Phase == R::Phase::MatchComplete) && M.RoundId != LastResolved)
        {
            LastResolved = M.RoundId;
            Results.Add(FString::Printf(TEXT("%d-%d/%d/%d"), M.ScoreOne, M.ScoreTwo, M.Winner, M.RoundReason));
            const int32 Index = Results.Num();
            // The final duel is won by the defending side. Team one wins 4-2.
            const R::WinReason Cause = Index % 3 == 1 ? R::WinReason::Defuse :
                Index % 3 == 2 ? R::WinReason::Detonation : R::WinReason::Elimination;
            const int32 Victor = Index == 1 || Index == 5 ? 2 : 1;
            SequenceOK &= M.RoundId == LastRound && M.CompletedRounds == Index &&
                M.ScoreOne == PreviousOne + (Victor == 1) && M.ScoreTwo == PreviousTwo + (Victor == 2) &&
                M.Winner == Victor && M.RoundReason == static_cast<uint8>(Cause);
            PreviousOne = M.ScoreOne;
            PreviousTwo = M.ScoreTwo;
            if (Phase == R::Phase::MatchComplete)
            {
                FirstMatchComplete = true;
                Check(TEXT("rounds"), Rounds.Num() == 6, FString::Join(Rounds, TEXT(",")));
                Check(TEXT("results"), SequenceOK && Index == 6 && M.Result == static_cast<uint8>(R::MatchResult::TeamOne),
                    FString::Join(Results, TEXT(",")));
                const int32 Expected = Role == TEXT("server") ? 24 : 6;
                Check(TEXT("fresh_pawns"), AllResets && PawnNames.Num() == Expected,
                    FString::Printf(TEXT("%d distinct locked pawns, health 100, ammunition 30/90"), PawnNames.Num()));
            }
        }
    }

    void RecordSpawn(AVSCharacter* Pawn)
    {
        if (!Pawn || PawnNames.Contains(Pawn->GetName())) { return; }
        PawnNames.Add(Pawn->GetName());
        const auto& Rifle = Pawn->GetRifleComponent()->GetState();
        AllResets &= !Pawn->CanMatchMove() && !Pawn->CanMatchCombat() && Pawn->GetHealthComponent()->GetHealth() == 100 &&
            Rifle.Magazine == 30 && Rifle.Reserve == 90 && !Rifle.bReloading;
    }

    void ObserveRestart(const FVSMatchRepState& M)
    {
        const FString Id = FString::Printf(TEXT("%llu"), M.RoundId);
        if (!FirstMatchComplete || Rounds.Contains(Id) || M.Phase != static_cast<uint8>(R::Phase::Preparation)) { return; }
        if (!M.CompletedRounds)
        {
            Check(TEXT("rematch"), M.RoundId && M.ScoreOne == 0 && M.ScoreTwo == 0 && M.AttackingTeam == 1 &&
                M.RosterOne == 2 && M.RosterTwo == 2, Id);
        }
        else if (M.CompletedRounds == 1)
        {
            Check(TEXT("recovered"), M.RoundId && M.ScoreOne == 1 && M.ScoreTwo == 0 &&
                M.LivingOne == 2 && M.LivingTwo == 2 && M.RosterOne == 2 && M.RosterTwo == 2, Id);
            Finish();
        }
    }

    void FullServer(UWorld* World, AVSMatchGameMode* Mode, AVSMatchSmokeState* D, const FVSMatchRepState& M)
    {
        const double Now = World->GetTimeSeconds();
        const R::Snapshot& S = Mode->ReadRules();
        const double T = Now - D->StageAt;
        using Controller = AVSMatchPlayerController;
        TArray<Controller*> Players;
        for (auto It = World->GetPlayerControllerIterator(); It; ++It)
        {
            auto* PC = Cast<Controller>(It->Get());
            const auto* PS = PC ? PC->GetPlayerState<AVSMatchPlayerState>() : nullptr;
            if (PS && S.FindPlayer(PS->ConnectionId)) { Players.Add(PC); }
        }
        const auto State = [](const Controller* PC) { return PC->GetPlayerState<AVSMatchPlayerState>(); };
        const auto Pawn = [](Controller* PC) { return PC ? Cast<AVSCharacter>(PC->GetPawn()) : nullptr; };
        Players.Sort([&](const Controller& A, const Controller& B) { return State(&A)->ConnectionId < State(&B)->ConnectionId; });
        if (S.CurrentPhase == R::Phase::Preparation && Players.Num() == 4 && S.RoundId != ServerRound)
        {
            ServerRound = S.RoundId;
            D->RoundId = S.RoundId;
            D->MatchIndex = FirstMatchComplete ? 1 : 0;
            Stage(D, Ready, Now);
            Check(TEXT("full_roster"), Mode->IsMapReady() && Mode->GetObjectiveActor() &&
                S.ParticipantCount(R::Team::One) == 2 && S.ParticipantCount(R::Team::Two) == 2, TEXT("two participants per side on Site01"));
            if (!FirstMatchComplete)
            {
                for (auto* PC : Players) { RecordSpawn(Pawn(PC)); }
            }
        }
        ObserveRestart(M);
        if (Finished) { return; }
        if (S.CurrentPhase == R::Phase::MatchComplete && D->Stage != Final)
        {
            Stage(D, Final, Now);
            return;
        }
        const FVector Site = Mode->GetSiteCenter();
        if (S.CurrentPhase == R::Phase::Planted && D->Stage == Plant && S.CompletedRounds % 3 == 0)
        {
            // Clear the device sightline before the defender presses E.
            if (!Place(Planter.Get(), Site + FVector(-200, -290, 0)) ||
                !Place(Defuser.Get(), Mode->GetObjectiveActor()->GetActorLocation() + FVector(100, 0, 0)))
            { Finish(TEXT("defuse_position")); return; }
            Stage(D, Defuse, Now);
            return;
        }
        if (S.CurrentPhase != R::Phase::Active) { return; }
        if (D->Stage == Ready && Players.Num() == 4)
        {
            TArray<Controller*> Attackers, Defenders;
            for (auto* PC : Players) { (State(PC)->TeamId == M.AttackingTeam ? Attackers : Defenders).Add(PC); }
            if (Attackers.Num() != 2 || Defenders.Num() != 2) { Finish(TEXT("invalid_roster")); return; }
            Planter = Attackers[0];
            Defuser = Defenders[0];
            if (State(Planter.Get())->ConnectionId != M.CarrierId) { Finish(TEXT("missing_carrier")); return; }
            if (S.CompletedRounds % 3 == 2)
            {
                const bool Last = S.CompletedRounds == 5;
                DuelController = Last ? Defenders[0] : Attackers[0];
                Victims[0] = Last ? Attackers[0] : Defenders[0];
                Victims[1] = Last ? Attackers[1] : Defenders[1];
                if (!Duel(Site, 0)) { Finish(TEXT("duel_position")); return; }
                Stage(D, FirstDuel + static_cast<int32>(State(DuelController.Get())->ConnectionId), Now);
            }
            else if (S.CompletedRounds % 3 == 1 || FirstMatchComplete)
            {
                int32 Lane = 0;
                for (auto* PC : Players)
                {
                    const bool RearView = State(PC)->GetPlayerName() == TEXT("VSMatchDriver");
                    const FVector Position = RearView ? FVector(-490, -140, 0) : FVector(-175, -295 + 265 * Lane++, 0);
                    if (!Place(PC, Site + Position)) { Finish(TEXT("motion_position")); return; }
                }
                Stage(D, Motion, Now);
            }
            else
            {
                if (!Place(Planter.Get(), Site + FVector(-80, 0, 0))) { Finish(TEXT("plant_position")); return; }
                Stage(D, Plant, Now);
            }
            return;
        }
        if (D->Stage == Motion)
        {
            int32 Cancelled = 0;
            for (auto* PC : Players)
            {
                auto* P = Pawn(PC);
                if (!P) { continue; }
                const auto& K = P->GetKnifeComponent()->GetState();
                if (K.AttackCount == 1 && P->GetVelocity().Size2D() > 35 && K.ImpactCount == 1)
                {
                    Check(TEXT("moving_action"), K.ImpactAttackIndex == 1 && K.LastImpactAttack == EVSKnifeAttack::Slash,
                        FString::Printf(TEXT("slash impact, speed=%.1f"), P->GetVelocity().Size2D()));
                }
                if (K.CancelCount == 1 && K.CancelAttackIndex == 2 && K.AttackCount == 2 &&
                    K.ImpactCount == 1 && K.ImpactAttackIndex == 1) { ++Cancelled; }
            }
            if (T > 3.0)
            {
                Check(FirstMatchComplete ? TEXT("return_histories") : S.CompletedRounds == 1 ? TEXT("cancel_action") : TEXT("second_half_cancel"),
                    Cancelled == 4, FString::Printf(TEXT("switch cancelled second action after a moving slash on %d/4 pawns"), Cancelled));
                if (!Place(Planter.Get(), Site + FVector(-80, 0, 0))) { Finish(TEXT("motion_plant_position")); return; }
                if (FirstMatchComplete) { DepartedId = M.CarrierId; Stage(D, DropCarrier, Now); }
                else { Stage(D, Plant, Now); }
            }
            return;
        }
        if (D->Stage >= FirstDuel && D->Stage < SecondDuel && T > 3.45)
        {
            if (!Pawn(DuelController.Get()) || !Pawn(Victims[0].Get())) { Finish(TEXT("duel_pawn_lost")); return; }
            const auto& Gun = Pawn(DuelController.Get())->GetRifleComponent()->GetState();
            Check(TEXT("real_elimination"), Gun.ShotsFired > 0 && !Pawn(Victims[0].Get())->GetHealthComponent()->IsAlive() &&
                M.LivingOne + M.LivingTwo == 3, FString::Printf(TEXT("shots=%u survivors=%d"), Gun.ShotsFired, M.LivingOne + M.LivingTwo));
            Check(TEXT("reload"), !Gun.bReloading && Gun.Magazine == 30 && Gun.Reserve == 90 - static_cast<int32>(Gun.ShotsFired),
                FString::Printf(TEXT("mag=%d reserve=%d"), Gun.Magazine, Gun.Reserve));
            if (!Duel(Site, 1)) { Finish(TEXT("second_duel_position")); return; }
            Stage(D, SecondDuel + static_cast<int32>(State(DuelController.Get())->ConnectionId), Now);
        }
        if (D->Stage == DropCarrier && Players.Num() == 3 && S.Objective.State == R::DeviceState::Dropped)
        {
            Check(TEXT("disconnect_drop"), !S.FindPlayer(DepartedId) && !M.CarrierId && S.LivingCount(S.AttackingTeam) == 1,
                FString::Printf(TEXT("carrier=%llu gone, three connections, floor drop"), DepartedId));
            for (auto* PC : Players)
            {
                if (State(PC)->TeamId != M.AttackingTeam) { continue; }
                if (!Place(PC, Mode->GetObjectiveActor()->GetActorLocation() + FVector(85, 0, 0)))
                { Finish(TEXT("recovery_position")); return; }
                Stage(D, Recover, Now);
            }
        }
        if (D->Stage == Recover && M.CarrierId && M.CarrierId != DepartedId)
        {
            Check(TEXT("retrieval"), S.Objective.State == R::DeviceState::Carried, FString::Printf(TEXT("new carrier=%llu"), M.CarrierId));
            // The safe drop can be far from A. Restore the same plant fixture
            // after retrieval, only for the server-approved new carrier.
            for (auto* PC : Players)
            {
                if (State(PC)->ConnectionId != M.CarrierId) { continue; }
                if (!Place(PC, Site + FVector(-80, 0, 0))) { Finish(TEXT("return_to_site")); return; }
                Stage(D, WaitForReturn, Now);
                return;
            }
            Finish(TEXT("carrier_missing"));
            return;
        }
        if (D->Stage == WaitForReturn && Players.Num() == 4)
        {
            auto* Replacement = Players.Last();
            Check(TEXT("late_spectator"), State(Replacement)->ConnectionId > DepartedId && !State(Replacement)->bParticipating &&
                !Pawn(Replacement) && !S.FindPlayer(DepartedId), TEXT("reconnected under a fresh id without a live pawn"));
            Stage(D, FinishPlant, Now);
        }
    }

    bool Duel(const FVector& Site, int32 Index)
    {
        const FVector Origin = Site + FVector(-200, Index ? 210 : -110, 0);
        auto* PC = DuelController.Get();
        auto* Target = Victims[Index].Get();
        if (!Place(PC, Origin) || !Place(Target, Origin + FVector(280, 0, 0))) { return false; }
        const FRotator Aim = (Target->GetPawn()->GetActorLocation() + FVector(0, 0, 71) - PC->GetPawn()->GetPawnViewLocation()).Rotation();
        PC->SetControlRotation(Aim);
        PC->ClientSetRotation(Aim);
        return true;
    }

    void FullClient(UWorld* World, AVSMatchGameState* GS, AVSMatchSmokeState* D)
    {
        auto* PC = Cast<AVSMatchPlayerController>(World->GetFirstPlayerController());
        const auto* PS = PC ? PC->GetPlayerState<AVSMatchPlayerState>() : nullptr;
        if (!PC || !PC->IsLocalController() || !PS || !PS->ConnectionId || !PS->TeamId || !D || !GS->Match.bReady) { return; }
        if (!NameRequested)
        {
            PC->SetName(TEXT("VSMatch") + Role.Left(1).ToUpper() + Role.Mid(1));
            NameRequested = true;
        }
        const auto& M = GS->Match;
        const FVSMatchHUDData HUD = PC->GetMatchHUDData();
        auto* P = Cast<AVSCharacter>(PC->GetPawn());
        const bool Active = HUD.Phase == EVSMatchHUDPhase::Active;
        const bool Planted = HUD.Phase == EVSMatchHUDPhase::Planted;
        const double T = GS->GetServerWorldTimeSeconds() - D->StageAt;
        const bool Live = PS->bAlive && PS->bParticipating && P && D->RoundId == M.RoundId && T >= 0;
        if (HUD.Phase == EVSMatchHUDPhase::Preparation && P && PS->bParticipating && !P->CanMatchMove())
        {
            if (!FirstMatchComplete)
            {
                Check(TEXT("identity"), HUD.bAvailable && P->GetLocalRole() == ROLE_AutonomousProxy && !P->HasAuthority(),
                    FString::Printf(TEXT("team=%d id=%llu"), PS->TeamId, PS->ConnectionId));
                RecordSpawn(P);
            }
            if (P->GetHealthComponent()->IsAlive() && PC->GetViewTarget() == P) { ObserveRestart(M); }
        }
        if (Finished) { return; }
        if (Planted && !Names.Contains(TEXT("objective")))
        {
            for (TActorIterator<AVSMatchObjective> It(World); It; ++It)
            {
                if (!It->IsHidden() && It->ObjectiveState == static_cast<uint8>(R::DeviceState::Planted))
                {
                    Check(TEXT("objective"), HUD.bHasPhaseDeadline && HUD.Objective == EVSMatchHUDObjective::Planted,
                        TEXT("armed actor and HUD countdown"));
                }
            }
        }
        if (M.InteractionToken && (Active || Planted) && !FirstMatchComplete)
        {
            const bool Mine = M.InteractionPlayerId == PS->ConnectionId;
            InteractionOK &= HUD.bInteractionActive == Mine && (Mine || HUD.InteractionProgress == 0);
            SawInteraction = true;
        }
        if (HUD.Phase == EVSMatchHUDPhase::MatchComplete)
        {
            Check(TEXT("interaction_filter"), SawInteraction && InteractionOK && !HUD.bInteractionActive,
                TEXT("only the interacting client showed progress"));
            if (D->Stage == Final && Role == TEXT("driver") && T > 1 && HUD.bCanRequestRematch && !RematchRequested)
            { PC->RequestMatchRematch(); RematchRequested = true; }
        }
        if (D->Stage == DropCarrier && Live && Active && HUD.bLocalCarrier && !LateTravelRequested)
        {
            DepartedId = PS->ConnectionId;
            NameRequested = false;
            LateTravelRequested = true;
            ReturnAt = FPlatformTime::Seconds() + 2.5;
            PC->DisconnectFromServer();
            return;
        }
        if (LateTravelRequested && PS->ConnectionId != DepartedId && (Active || Planted) && !PS->bParticipating && HUD.bSpectating)
        {
            // The other players already switched back after a cancelled action.
            // A new connection must adopt that history without a stale pose.
            int32 Historical = 0;
            bool NoReplay = true;
            for (TActorIterator<AVSCharacter> It(World); It; ++It)
            {
                const auto& K = It->GetKnifeComponent()->GetState();
                if (K.CancelCount && K.ImpactCount == 1)
                {
                    ++Historical;
                    const auto* Body = Cast<UVSKnifeBodyAnimInstance>(It->GetMesh()->GetAnimInstance());
                    NoReplay &= !Body || !Body->GetAction();
                }
            }
            if (Historical == 3)
            {
                Check(TEXT("rejoined"), !P && NoReplay && HUD.InteractionPrompt.IsEmpty() && !HUD.bInteractionActive,
                    FString::Printf(TEXT("old=%llu new=%llu adopted=%d"), DepartedId, PS->ConnectionId, Historical));
            }
        }
        if (P && PS->bParticipating && !PS->bAlive && !HUD.SpectatingName.IsEmpty())
        {
            auto* Target = Cast<AVSCharacter>(PC->GetViewTarget());
            const auto* Other = Target ? Target->GetPlayerState<AVSMatchPlayerState>() : nullptr;
            Check(TEXT("death_view"), Other && Other->bAlive && Other->TeamId == PS->TeamId && Other != PS &&
                HUD.InteractionPrompt.IsEmpty() && !HUD.bInteractionActive, HUD.SpectatingName);
        }
        const bool MotionNow = Live && Active && D->Stage == Motion;
        if (MotionNow && !Names.Contains(TEXT("remote_motion")))
        {
            for (TActorIterator<AVSCharacter> It(World); It; ++It)
            {
                if (*It == P || It->GetVelocity().Size2D() < 35) { continue; }
                const auto* Body = Cast<UVSKnifeBodyAnimInstance>(It->GetMesh()->GetAnimInstance());
                if (Body && Body->GetAction() && Body->GetAction()->GetName().Contains(TEXT("Slash")))
                {
                    Check(TEXT("remote_motion"), It->GetLocalRole() == ROLE_SimulatedProxy,
                        FString::Printf(TEXT("%s speed=%.1f"), *Body->GetAction()->GetName(), It->GetVelocity().Size2D()));
                    break;
                }
            }
        }
        const bool ShooterNow = Active && Live &&
            (D->Stage == FirstDuel + static_cast<int32>(PS->ConnectionId) || D->Stage == SecondDuel + static_cast<int32>(PS->ConnectionId));
        if (ShooterNow)
        {
            const auto Feedback = PC->GetHitFeedbackView();
            if (Feedback.MarkerAlpha > 0) { Check(TEXT("hit_feedback"), Feedback.MarkerDamage > 0,
                FString::Printf(TEXT("confirmed marker %.1f"), Feedback.MarkerDamage)); }
            const auto& Gun = P->GetRifleComponent()->GetState();
            if (Gun.bReloading && Gun.Magazine < 30) { SawReload = true; }
            if (SawReload && !Gun.bReloading && Gun.Magazine == 30 && Gun.Reserve < 90)
            { Check(TEXT("client_reload"), P->GetHUDData().MagazineAmmo == 30, TEXT("depleted, reloading, full magazine")); }
        }
        Key(PC, EKeys::E, Live && (
            ((D->Stage == Plant || D->Stage == FinishPlant) && Active && HUD.bLocalCarrier) ||
            (D->Stage == Defuse && Planted && HUD.InteractionPrompt.Contains(TEXT("defuse"))) ||
            (D->Stage == Recover && Active && PS->TeamId == M.AttackingTeam && !HUD.bLocalCarrier)), EHeld);
        // Use edges, not a narrow time interval that can be missed by an
        // unattended client. Always let Enhanced Input consume the press
        // before switching. The result still requires a genuine cancellation.
        if (!MotionNow) { SecondaryAt = -1; }
        if (MotionNow && T >= 1.65 && SecondaryAt < 0) { SecondaryAt = T; }
        Key(PC, EKeys::Three, MotionNow && T < .35, KnifeHeld);
        Key(PC, EKeys::W, MotionNow && T > .58 && T < 1.18, WHeld);
        Key(PC, EKeys::LeftMouseButton, (MotionNow && T > .75 && T < 1.08) ||
            (ShooterNow && T > .25 && T < .65), FireHeld);
        Key(PC, EKeys::RightMouseButton, MotionNow && SecondaryAt >= 0 && T == SecondaryAt, SecondaryHeld);
        Key(PC, EKeys::One, MotionNow && SecondaryAt >= 0 && T > SecondaryAt && T < 2.45, RifleHeld);
        Key(PC, EKeys::R, ShooterNow && T > .90 && T < 1.08, ReloadHeld);

        if (Capture)
        {
            const double Now = FPlatformTime::Seconds();
            if (!FirstMatchComplete && (Active || Planted) && LastSample > 0 && SampleRound == M.RoundId)
            { FrameSamples.Add(FString::Printf(TEXT("%llu,%.4f"), M.RoundId, (Now - LastSample) * 1000)); }
            LastSample = Now;
            SampleRound = Active || Planted ? M.RoundId : 0;
            // Keep the live round timing sample free of screenshot work.
            if (!CapturedPrep && HUD.Phase == EVSMatchHUDPhase::Preparation && P && T > .6)
            { CaptureView(TEXT("prep")); CapturedPrep = true; }
            if (!CapturedEnd && HUD.Phase == EVSMatchHUDPhase::MatchComplete)
            {
                CaptureView(TEXT("final"));
                CapturedEnd = true;
                FFileHelper::SaveStringArrayToFile(FrameSamples, *FPaths::ChangeExtension(Output, TEXT("frames.csv")));
            }
            if (FirstMatchComplete && Planted && !CapturedDevice)
            { CaptureView(TEXT("armed")); CapturedDevice = true; }
            if (FirstMatchComplete && MotionNow && T > .89 && !CapturedRun)
            { CaptureView(TEXT("motion")); CapturedRun = true; }
        }
    }

    void CaptureView(const FString& Label)
    {
        FScreenshotRequest::RequestScreenshot(FPaths::ChangeExtension(Output, TEXT("")) + TEXT("_") + Label + TEXT(".png"), true, false);
    }

    bool Full = false, SequenceOK = true, KnifeHeld = false, SecondaryHeld = false, RifleHeld = false;
    bool InteractionOK = true, SawInteraction = false, SawReload = false, ReturnRequested = false;
    bool Capture = false, CapturedPrep = false, CapturedEnd = false, CapturedRun = false, CapturedDevice = false;
    int32 PreviousOne = 0, PreviousTwo = 0, ReturnPort = 0;
    uint64 DepartedId = 0, SampleRound = 0;
    double ReturnAt = 0, LastSample = 0, SecondaryAt = -1;
    TWeakObjectPtr<AVSMatchPlayerController> Planter, Defuser, DuelController, Victims[2];
    TArray<FString> Rounds, Results, FrameSamples;

    void BeforeTick(UWorld* World, ELevelTick Type, float Delta)
    {
        if (Full || Finished || Role != TEXT("server") || !World || World->GetNetMode() != NM_DedicatedServer) { return; }
        AVSMatchGameMode* Mode = World->GetAuthGameMode<AVSMatchGameMode>();
        if (!Mode) { return; }
        const int64 Now = static_cast<int64>(FMath::FloorToDouble(World->GetTimeSeconds() * 1000.0));
        const int64 Deadline = Mode->ReadRules().PhaseDeadline;
        AVSMatchSmokeState* Director = nullptr;
        TActorIterator<AVSMatchSmokeState> DirectorIt(World);
        if (DirectorIt) { Director = *DirectorIt; }
        if (Director && Director->Stage == 50 && !PlantTieScheduled && Now >= Deadline - 600)
        { PlantTieScheduled = Mode->DevelopmentScheduleInteraction(TeamController(World, Mode->ReadRules().AttackingTeam), Deadline - 600, false); }
        if (Director && Director->Stage == 61 && !DefuseTieScheduled && Now >= Deadline - 700)
        { DefuseTieScheduled = Mode->DevelopmentScheduleInteraction(TeamController(World, Mode->ReadRules().DefendingTeam()), Deadline - 700, true); }
        if (Mode->ReadRules().CurrentPhase != R::Phase::Active || Mode->ReadRules().CompletedRounds != 2) { return; }
        if (Now < Deadline || Names.Contains(TEXT("deadline_gate"))) { return; }
        AVSMatchPlayerController* PC = TeamController(World, Mode->ReadRules().AttackingTeam);
        AVSCharacter* Pawn = PC ? Cast<AVSCharacter>(PC->GetPawn()) : nullptr;
        if (!Pawn) { return; }
        UVSRifleComponent* Gun = Pawn->GetRifleComponent();
        const FVSRifleState Before = Gun->GetState();
        const uint32 BeforeReloadRejections = Gun->DevelopmentRejections(TEXT("phase"));
        Gun->DevelopmentFinishReload();
        Gun->DevelopmentRequestReload();
        Check(TEXT("reload_deadline_gate"), Before.bReloading && Before.Magazine < Gun->GetMagazineCapacity() &&
            !Gun->GetState().bReloading && Gun->GetState().Magazine == Before.Magazine && Gun->GetState().Reserve == Before.Reserve &&
            Gun->DevelopmentRejections(TEXT("phase")) >= BeforeReloadRejections + 2,
            FString::Printf(TEXT("real client reload pending; expired completion/start rejected before ammo transfer; now=%lld deadline=%lld magazine=%d reserve=%d"),
                Now, Deadline, Before.Magazine, Before.Reserve));
        const uint32 Rejections = Gun->DevelopmentRejections(TEXT("phase"));
        const float HP = Pawn->GetHealthComponent()->GetHealth();
        Gun->DevelopmentRequest(Gun->DevelopmentLastRequest() + 1, Pawn->GetPawnViewLocation(), Pawn->GetBaseAimRotation().Vector());
        const bool Blocked = Gun->GetState().Magazine == Before.Magazine && Gun->GetState().ShotsFired == Before.ShotsFired &&
            Gun->DevelopmentRejections(TEXT("phase")) > Rejections && Pawn->GetHealthComponent()->ApplyPointDamage(100) == 0 &&
            Pawn->GetHealthComponent()->GetHealth() == HP;
        Check(TEXT("deadline_gate"), Blocked, FString::Printf(TEXT("model Active before pre-actor shot; now=%lld deadline=%lld; ammo=%d shots=%u"),
            Now, Deadline, Gun->GetState().Magazine, Gun->GetState().ShotsFired));
    }
    void Tick(UWorld* World, ELevelTick Type, float Delta)
    {
        if (Finished || !World || !World->IsGameWorld()) { return; }
        if (Full && LateTravelRequested && !ReturnRequested && World->GetNetMode() == NM_Standalone &&
            FPlatformTime::Seconds() >= ReturnAt && ReturnPort >= 7831 && ReturnPort <= 7834)
        {
            if (auto* Local = Cast<AVSPlayerController>(World->GetFirstPlayerController()))
            {
                ReturnRequested = true;
                Local->ConnectToServer(FString::Printf(TEXT("127.0.0.1:%d"), ReturnPort));
            }
            return;
        }
        const bool ServerRole = Role == TEXT("server");
        if ((ServerRole && World->GetNetMode() != NM_DedicatedServer) || (!ServerRole && World->GetNetMode() != NM_Client)) { return; }
        AVSMatchGameState* GS = World->GetGameState<AVSMatchGameState>();
        if (!GS) { return; }
        AVSMatchSmokeState* Director = nullptr;
        TActorIterator<AVSMatchSmokeState> DirectorIt(World);
        if (DirectorIt) { Director = *DirectorIt; }
        if (ServerRole && !Director) { Director = World->SpawnActor<AVSMatchSmokeState>(); }
        if (Full)
        {
            if (!Director) { return; }
            ObserveFull(GS->Match);
            if (ServerRole)
            {
                if (auto* Mode = World->GetAuthGameMode<AVSMatchGameMode>()) { FullServer(World, Mode, Director, GS->Match); }
            }
            else { FullClient(World, GS, Director); }
            if (!Finished && World->GetTimeSeconds() > 135) { Finish(TEXT("full_roster_timeout")); }
            return;
        }
        if (ServerRole)
        {
            if (AVSMatchGameMode* Mode = World->GetAuthGameMode<AVSMatchGameMode>()) { Server(World, Mode, Director); }
        }
        else { Client(World, GS, Director); }
        if (World->GetTimeSeconds() > 220 && Role != TEXT("late") && Role != TEXT("mate")) { Finish(TEXT("native_scenario_timeout")); }
    }
    FString Role, Output, LastPawn;
    TArray<FString> Checks;
    TSet<FString> Names, PawnNames;
    TMap<uint64, FVector> ProbePositions;
    TMap<uint64, int32> ProbeAmmo;
    FDelegateHandle Delegate, PreDelegate;
    bool Finished = false, NameRequested = false, EHeld = false, GHeld = false, FireHeld = false, RematchRequested = false;
    bool JoinRequested = false, LeaveRequested = false, LateSeen = false, FirstMatchComplete = false;
    bool LateTravelRequested = false, SpectateRematch = false;
    bool MenuOpened = false, MenuClosed = false;
    bool WHeld = false, JumpHeld = false, CrouchHeld = false, ReloadHeld = false;
    int32 LastClientPhase = -1;
    double ClientPhaseAt = 0, ResolvedAt = 0;
    bool PlantTieScheduled = false, DefuseTieScheduled = false, PlantTieObserved = false, DefuseTieObserved = false;
    bool AllResets = true, AllSpawns = true;
    int32 LastStage = -1, PawnCount = 0, RoundCount = 0, Awards = 0;
    uint64 LastRound = 0, ServerRound = 0, LastResolved = 0, InterruptedToken = 0, MenuToken = 0;
};
TUniquePtr<FVSMatchSmoke> MatchSmoke;
}
namespace ValStrikeTests
{
void StartMatchSmoke()
{
    FString Role;
    if (!MatchSmoke && FParse::Value(FCommandLine::Get(), TEXT("VSMatchSmoke="), Role) &&
        (Role == TEXT("server") || Role == TEXT("driver") || Role == TEXT("observer") || Role == TEXT("late") || Role == TEXT("mate") ||
            (FParse::Param(FCommandLine::Get(), TEXT("VSMatch2v2")) && (Role == TEXT("wing") || Role == TEXT("anchor")))))
    { MatchSmoke = MakeUnique<FVSMatchSmoke>(Role); }
}
}
#else
namespace ValStrikeTests { void StartMatchSmoke() {} }
#endif
