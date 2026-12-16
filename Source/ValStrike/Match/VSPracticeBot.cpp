#include "VSPracticeBot.h"
#include "VSMatchGameMode.h"
#include "VSMatchGameState.h"
#include "VSMatchObjective.h"
#include "VSMatchPlayerController.h"
#include "VSMatchPlayerState.h"
#include "../Rules/VSMatchRules.h"
#include "../VSCharacter.h"
#include "../ValStrike.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"

#if PLATFORM_MAC
#import <Foundation/NSProcessInfo.h>
#endif

AVSPracticeBot::AVSPracticeBot()
{
    bReplicates = true;
    bOnlyRelevantToOwner = true;
    PrimaryActorTick.bCanEverTick = true;
    SetNetUpdateFrequency(30);
}

void AVSPracticeBot::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AVSPracticeBot, Intent);
}

void AVSPracticeBot::AttachSeat(AVSMatchPlayerController* PC, AVSMatchPlayerState* Player)
{
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
    FString Address;
    UWorld* World = PC->GetWorld();
    if (World->GetNetMode() != NM_DedicatedServer || !World->GetMapName().EndsWith(TEXT("VS_Site01"))
        || !FParse::Param(FCommandLine::Get(), TEXT("VSLocalPractice"))
        || !FParse::Value(FCommandLine::Get(), TEXT("multihome="), Address) || Address != TEXT("127.0.0.1")
        || Player->ConnectionId < 2 || Player->ConnectionId > 4) { return; }
    static const TCHAR* Names[] = {TEXT("Bot Kestrel"), TEXT("Bot Echo"), TEXT("Bot Slate")};
    const TCHAR* Name = Names[Player->ConnectionId - 2];
    World->GetAuthGameMode()->ChangeName(PC, Name, false);
    FActorSpawnParameters Params;
    Params.Owner = PC;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if (World->SpawnActor<AVSPracticeBot>(AVSPracticeBot::StaticClass(), FTransform::Identity, Params))
    {
        UE_LOG(LogValStrike, Display, TEXT("VSBOT seat=%llu team=%u name=%s"), Player->ConnectionId, Player->TeamId, Name);
    }
#endif
}

void AVSPracticeBot::BeginPlay()
{
    Super::BeginPlay();
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
    if (HasAuthority())
    {
        BuildPaths();
        return;
    }
    // Never drive a rendered client, a remote server or an ordinary session.
    const TCHAR* Cmd = FCommandLine::Get();
    if (!FParse::Param(Cmd, TEXT("VSPracticeBot")) || !FParse::Param(Cmd, TEXT("nullrhi"))
        || !FParse::Param(Cmd, TEXT("unattended")) || GetWorld()->URL.Host != TEXT("127.0.0.1")
        || !GetWorld()->GetMapName().EndsWith(TEXT("VS_Site01")))
    {
        SetActorTickEnabled(false);
        return;
    }
#if PLATFORM_MAC
    TimingActivity = [[[NSProcessInfo processInfo] beginActivityWithOptions:
        (NSActivityUserInitiatedAllowingIdleSystemSleep | NSActivityLatencyCritical)
        reason:@"ValStrike local practice input"] retain];
#endif
    UE_LOG(LogValStrike, Display, TEXT("VSBOT input ready"));
#else
    SetActorTickEnabled(false);
#endif
}

void AVSPracticeBot::EndPlay(const EEndPlayReason::Type Reason)
{
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
    if (auto* PC = Cast<AVSMatchPlayerController>(GetOwner()); PC && IsValid(PC) && bLogged)
    {
        Drive(*PC, nullptr, 0);
    }
#if PLATFORM_MAC
    if (TimingActivity)
    {
        [[NSProcessInfo processInfo] endActivity:(id)TimingActivity];
        [(id)TimingActivity release];
        TimingActivity = nullptr;
    }
#endif
#endif
    Super::EndPlay(Reason);
}

void AVSPracticeBot::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
    auto* PC = Cast<AVSMatchPlayerController>(GetOwner());
    if (!IsValid(PC))
    {
        if (HasAuthority()) { Destroy(); }
        return;
    }
    const auto* State = GetWorld()->GetGameState<AVSMatchGameState>();
    const auto* Self = PC->GetPlayerState<AVSMatchPlayerState>();
    auto* Pawn = Cast<AVSCharacter>(PC->GetPawn());
    const bool Live = State && Self && State->Match.bReady && Self->bAlive && Self->bParticipating &&
        IsValid(Pawn) && Pawn->CanMatchMove() && !PC->IsSessionMenuOpen();
    if (!HasAuthority())
    {
        if (PC->IsLocalController())
        {
            Drive(*PC, Live && Intent.Round && Intent.Round == State->Match.RoundId ? Pawn : nullptr, DeltaSeconds);
        }
        return;
    }
    if (!Live)
    {
        if (Intent.Round) { Intent = FVSPracticeIntent(); Focus.Reset(); ForceNetUpdate(); }
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now >= NextUpdate)
    {
        NextUpdate = Now + .05;
        Think(*Pawn, *Self, State->Match, Now);
    }
#endif
}

#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
void AVSPracticeBot::Drive(AVSMatchPlayerController& PC, AVSCharacter* Pawn, float DeltaSeconds)
{
    const auto Key = [&](FKey Name, bool Wanted, bool& Held)
    {
        if (Wanted == Held) { return; }
        PC.InputKey(FInputKeyEventArgs::CreateSimulated(Name, Wanted ? IE_Pressed : IE_Released, Wanted ? 1.f : 0.f));
        Held = Wanted;
    };
    bool Fire = false;
    if (Pawn)
    {
        const FRotator Facing = FMath::RInterpConstantTo(PC.GetControlRotation(), Intent.Look, DeltaSeconds, 235.f);
        PC.SetControlRotation(Facing);
        Pawn->AddMovementInput(Intent.Move);
        Fire = Intent.bFire && Facing.Equals(Intent.Look, 4.f);
        if (!bLogged)
        {
            UE_LOG(LogValStrike, Display, TEXT("VSBOT active round=%llu"), Intent.Round);
            bLogged = true;
        }
    }
    Key(EKeys::LeftMouseButton, Fire, bFireHeld);
    Key(EKeys::R, Pawn && Intent.bReload, bReloadHeld);
    Key(EKeys::E, Pawn && Intent.bUse, bUseHeld);
}

namespace VSPractice
{
bool Clear(UWorld* World, const FVector& A, const FVector& B, const FCollisionQueryParams& Query)
{
    return !World->SweepTestByChannel(A, B, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34, 84), Query);
}

FCollisionQueryParams PathQuery(UWorld* World)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(VSPracticeRoute), false);
    for (TActorIterator<APawn> It(World); It; ++It) { Query.AddIgnoredActor(*It); }
    return Query;
}
}

void AVSPracticeBot::BuildPaths()
{
    // Flat walkable anchors from Art/Source/Maps/Site01/design.py, with
    // extra approaches to the site. Capsule sweeps respect the current map.
    Points = {
        {-2250,250,90}, {-2250,1000,90}, {-1550,1000,90}, {-1100,850,90}, {350,850,90}, {800,650,90},
        {-2250,-250,90}, {-2250,-1100,90}, {-1100,-1100,90}, {-1000,-1600,90}, {-200,-1600,90}, {500,-1050,90},
        {-1000,1750,90}, {1900,1750,90}, {2200,1000,90}, {2200,850,90}, {1500,850,90},
        {2200,-850,90}, {1550,-850,90}, {1050,-650,90}, {1050,500,90}, {1050,0,90},
        {450,0,90}, {850,-450,90}, {1250,220,90}, {1620,-90,90}, {1620,-550,90}
    };
    Links.SetNum(Points.Num());
    const auto Query = VSPractice::PathQuery(GetWorld());
    for (int32 A = 0; A < Points.Num(); ++A)
    {
        for (int32 B = 0; B < A; ++B)
        {
            if (VSPractice::Clear(GetWorld(), Points[A], Points[B], Query))
            {
                Links[A].Add(B);
                Links[B].Add(A);
            }
        }
    }
}

FVector AVSPracticeBot::Navigate(const FVector& Start, const FVector& Goal) const
{
    const auto Query = VSPractice::PathQuery(GetWorld());
    const auto Open = [&](const FVector& A, const FVector& B) { return VSPractice::Clear(GetWorld(), A, B, Query); };
    if (Open(Start, Goal)) { return Goal; }
    // Search backwards from the destination. Source and device locations
    // can change independently of the fixed route anchors.
    TArray<double, TInlineAllocator<32>> Cost;
    TArray<bool, TInlineAllocator<32>> Done;
    Cost.Init(1.e12, Points.Num());
    Done.Init(false, Points.Num());
    for (int32 I = 0; I < Points.Num(); ++I)
    {
        if (Open(Points[I], Goal)) { Cost[I] = FVector::Dist(Points[I], Goal); }
    }
    double Best = 1.e12;
    FVector Next = Goal;
    for (;;)
    {
        int32 Index = INDEX_NONE;
        for (int32 I = 0; I < Points.Num(); ++I)
        {
            if (!Done[I] && Cost[I] < Best && (Index == INDEX_NONE || Cost[I] < Cost[Index])) { Index = I; }
        }
        if (Index == INDEX_NONE) { return Next; }
        Done[Index] = true;
        const double Distance = FVector::Dist(Start, Points[Index]);
        if (Distance > 48 && Cost[Index] + Distance < Best && Open(Start, Points[Index]))
        {
            Next = Points[Index];
            Best = Cost[Index] + Distance;
        }
        for (int32 Adjacent : Links[Index])
        {
            Cost[Adjacent] = FMath::Min(Cost[Adjacent], Cost[Index] + FVector::Dist(Points[Index], Points[Adjacent]));
        }
    }
}

void AVSPracticeBot::Think(AVSCharacter& Pawn, const AVSMatchPlayerState& Self,
    const FVSMatchRepState& Match, double Now)
{
    using DeviceState = ValStrike::Rules::DeviceState;
    const auto Device = static_cast<DeviceState>(Match.ObjectiveState);
    const bool Attack = Self.TeamId == Match.AttackingTeam;
    const bool Carrier = Match.CarrierId == Self.ConnectionId && Device == DeviceState::Carried;
    FVector Here = Pawn.GetActorLocation();
    Here.Z = 90;
    if (Intent.Round != Match.RoundId)
    {
        Intent = FVSPracticeIntent();
        Intent.Round = Match.RoundId;
        Focus.Reset();
        RoundStart = LastReport = Now;
        Lane = Here.Y > 0 ? 1.0 : -1.0;
        LastPosition = Here;
        NextBurst = EndBurst = SidestepUntil = 0;
        UE_LOG(LogValStrike, Display, TEXT("VSBOT start seat=%llu round=%llu attack=%d carrier=%d lane=%.0f"),
            Self.ConnectionId, Match.RoundId, Attack, Carrier, Lane);
    }

    const FVector Eye = Pawn.GetPawnViewLocation();
    const FVector Forward = Pawn.GetActorForwardVector();
    AVSCharacter* Visible = nullptr;
    double Best = 1.e12;
    bool OtherBotCloser = false;
    FVector Separation = FVector::ZeroVector;
    const bool Seek = (Attack && Device == DeviceState::Dropped) || (!Attack && Device == DeviceState::Planted);
    const auto* Objective = GetWorld()->GetAuthGameMode<AVSMatchGameMode>()->GetObjectiveActor();
    const FVector DevicePoint = Objective ? FVector(Objective->GetActorLocation().X, Objective->GetActorLocation().Y, 90)
                                          : FVector(1050, 0, 90);
    for (TActorIterator<AVSCharacter> It(GetWorld()); It; ++It)
    {
        const auto* Other = It->GetPlayerState<AVSMatchPlayerState>();
        if (!Other || !Other->bAlive || !Other->bParticipating || Other == &Self) { continue; }
        const FVector Delta = It->GetActorLocation() - Here;
        if (Other->TeamId == Self.TeamId)
        {
            if (Delta.Size2D() < 145) { Separation -= Delta.GetSafeNormal2D(); }
            if (Seek && Other->ConnectionId != 1 &&
                FVector::Dist2D(It->GetActorLocation(), DevicePoint) + 35 < FVector::Dist2D(Here, DevicePoint))
            { OtherBotCloser = true; }
            continue;
        }
        // Perception uses the server's world, including other pawns and cover.
        if (FVector::DotProduct(Delta.GetSafeNormal2D(), Forward) < .20 && Delta.Size2D() > 265) { continue; }
        const double Score = Delta.SizeSquared() * (Focus.Get() == *It ? .6 : 1.);
        if (Score >= Best) { continue; }
        FHitResult Hit;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(VSPracticeSight), false, &Pawn);
        if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, It->GetActorLocation() + FVector(0,0,20),
            ECC_Visibility, Query) && Hit.GetActor() != *It) { continue; }
        Visible = *It;
        Best = Score;
    }
    const double Age = Now - RoundStart;
    const bool Free = !Match.InteractionPlayerId || Match.InteractionPlayerId == Self.ConnectionId;
    const bool Recover = Seek && Free && !OtherBotCloser;
    const bool Eligible = (Carrier && Self.InteractionPrompt.Contains(TEXT("plant"))) ||
        (Recover && (Self.InteractionPrompt.Contains(TEXT("retrieve")) || Self.InteractionPrompt.Contains(TEXT("defuse"))));
    const bool Using = Match.InteractionPlayerId == Self.ConnectionId || (Eligible && (!Visible || Device == DeviceState::Dropped));
    const auto HUD = Pawn.GetHUDData();
    Intent.bUse = Using;
    Intent.bFire = false;
    Intent.bReload = !Using && !HUD.bReloading && HUD.ReserveAmmo > 0 &&
        (HUD.MagazineAmmo == 0 || (!Visible && HUD.MagazineAmmo < 6));
    if (Visible != Focus.Get())
    {
        Focus = Visible;
        Reaction = NextBurst = Now + FMath::FRandRange(.42f, .74f);
        EndBurst = 0;
        Bias = FVector::ZeroVector;
    }

    // Split the two approaches, then move between the pad and the lane exits.
    const bool VisitLane = FMath::Fmod(Age + (Lane > 0 ? 2. : 0.), 9.) >= 4.5;
    FVector Goal = VisitLane ? FVector(840, Lane * 610, 90) : FVector(1160, Lane * 335, 90);
    if (Carrier) { Goal = FVector(1000, Lane * 140, 90); }
    else if (Recover) { Goal = DevicePoint; }
    else if (!Attack && Device == DeviceState::Carried && Age > 13)
    {
        // Check the empty lane if no one has reached A.
        const double Patrol = FMath::Fmod(Age - 13, 30.);
        if (Patrol < 13) { Goal = FVector(-2080, Lane * 925, 90); }
    }
    FVector Move = FVector::ZeroVector;
    FVector Look = FVector(-1, -Lane * .35, 0);
    if (!Using)
    {
        const double Distance = FVector::Dist2D(Here, Goal);
        if (Distance > (Recover ? 30. : 78.))
        {
            Move = (Navigate(Here, Goal) - Here).GetSafeNormal2D();
            Look = Move;
        }
        if (!Attack && Here.X < 1400 && Here.X > 660 && !Recover && Age < 13)
        { Look = FVector(-1, Lane * (.45 + FMath::Sin(Age * 1.4) * .75), 0); }
        if (Attack && Here.X > 700 && !Recover)
        { Look = FVector(.75, -Lane * .65 + FMath::Sin(Age) * 1.2, 0); }
        if (Visible)
        {
            if (Now >= NextBurst)
            {
                Bias = FVector(FMath::FRandRange(-32.f,32.f), FMath::FRandRange(-32.f,32.f), FMath::FRandRange(-27.f,27.f));
                NextBurst = Now + FMath::FRandRange(.8f,1.3f);
                EndBurst = Now + .22;
            }
            Look = Visible->GetActorLocation() + FVector(0,0,20) + Bias - Eye;
            const FVector Side = FVector::CrossProduct(FVector::UpVector, Look.GetSafeNormal2D());
            Move = Side * (FMath::Sin(Age * 2.6 + Self.ConnectionId) > 0 ? .43 : -.43);
            Intent.bFire = Now >= Reaction && Now < EndBurst && !HUD.bReloading &&
                HUD.MagazineAmmo > 0 && Pawn.CanMatchCombat();
        }
        if (Now < SidestepUntil)
        { Move = FVector::CrossProduct(FVector::UpVector, Move.GetSafeNormal2D()) * Lane; }
        Move = (Move + Separation * 1.3).GetClampedToMaxSize(1);
    }
    Intent.Move = Move;
    Intent.Look = Look.Rotation();
    if (Now - LastReport > 2.0)
    {
        if (!Visible && !Using && FVector::Dist2D(Here, Goal) > 200 && FVector::Dist2D(LastPosition, Here) < 38)
        { SidestepUntil = Now + .38; }
        UE_LOG(LogValStrike, Display, TEXT("VSBOT seat=%llu xy=%.0f,%.0f contact=%d use=%d ammo=%d hp=%.0f"),
            Self.ConnectionId, Here.X, Here.Y, Visible != nullptr, Using, HUD.MagazineAmmo, HUD.Health);
        LastPosition = Here;
        LastReport = Now;
    }
}
#endif
