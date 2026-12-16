#include "VSSite01PresentationSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "../ValStrike.h"

namespace
{
void ConfigureMarking(AActor& Owner, UPrimitiveComponent* Component)
{
    Owner.AddInstanceComponent(Component);
    Component->SetupAttachment(Owner.GetRootComponent());
    Component->SetMobility(EComponentMobility::Static);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetCollisionResponseToAllChannels(ECR_Ignore);
    Component->SetGenerateOverlapEvents(false);
    Component->SetCanEverAffectNavigation(false);
    Component->SetCastShadow(false);
    Component->bReceivesDecals = false;
}

// Local +Y is right when viewed from the lane, +Z is up. Keep all signs flush
// to their wall, out of the playable and cover silhouettes.
struct FSwitchyardFace
{
    FVector Center;
    FRotator Rotation;

    FVector At(double Right, double Up, double Depth) const
    {
        return Center + Rotation.RotateVector(FVector(-Depth, Right, Up));
    }

    void Bar(UInstancedStaticMeshComponent* Batch, double X, double Y, double Width, double Height,
        double Depth = 1.0, double Thickness = 1.0, double Slope = 0.0) const
    {
        Batch->AddInstance(FTransform(Rotation.Quaternion() * FRotator(0, 0, -Slope).Quaternion(),
            At(X, Y, Depth), FVector(Thickness, Width, Height) / 100.0));
    }

    void Lettering(AActor& Owner, const TCHAR* Text, double X, double Y, float Size, FColor Color) const
    {
        UTextRenderComponent* Label = NewObject<UTextRenderComponent>(&Owner);
        ConfigureMarking(Owner, Label);
        Label->SetText(FText::FromString(Text));
        Label->SetTextRenderColor(Color);
        Label->SetHorizontalAlignment(EHTA_Center);
        Label->SetVerticalAlignment(EVRTA_TextCenter);
        Label->SetWorldSize(Size);
        Label->SetRelativeLocationAndRotation(At(X, Y, 2), FRotator(0, Rotation.Yaw + 180, 0));
        Label->RegisterComponent();
    }

    void SiteA(UInstancedStaticMeshComponent* Ink, UInstancedStaticMeshComponent* Ivory,
        UInstancedStaticMeshComponent* Amber, bool bTurn) const
    {
        // ART-06 Service / Transformer sight lines. The A has an open counter
        // and the turned arrow remains legible without relying on colour.
        const double W = bTurn ? 220 : 128;
        const double H = bTurn ? 110 : 128;
        Bar(Ink, 0, 0, W, H, 1.5, 3);
        Bar(Amber, 0, -H / 2 + 3, W, 6, 3.2);
        const double X = bTurn ? 48 : 0;
        const double Size = bTurn ? 72 : 94;
        for (const int Side : {-1, 1})
        {
            Bar(Ivory, X + Side * Size * .16, 2, Size * 1.02, Size * .18, 3.6 + Side * .08, 1, -Side * 72);
        }
        Bar(Ivory, X, 2 - Size * .16, Size * .41, Size * .15, 3.8);
        if (bTurn)
        {
            Bar(Ivory, -32, -4, 17, 61, 3.5);
            Bar(Ivory, -52, 18, 48, 17, 3.6);
            Bar(Ivory, -71, 29, 42, 16, 3.7, 1, 45);
            Bar(Ivory, -71, 7, 42, 16, 3.8, 1, -45);
        }
    }
};
}

bool UVSSite01PresentationSubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{
    return Type == EWorldType::Game || Type == EWorldType::PIE;
}

void UVSSite01PresentationSubsystem::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    if (World.GetNetMode() == NM_DedicatedServer || !FApp::CanEverRender() ||
        UWorld::RemovePIEPrefix(World.GetPackage()->GetName()) != TEXT("/Game/Maps/Site01/VS_Site01"))
    {
        return;
    }

    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Trim = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Art/Environment/Materials/M_VS_Trim.M_VS_Trim"));
    UMaterialInterface* Accent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Art/Environment/Materials/M_VS_Accent.M_VS_Accent"));
    UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Trim || !Accent || !Paint)
    {
        UE_LOG(LogValStrike, Warning, TEXT("Switchyard markings unavailable. Check the environment kit."));
        return;
    }

    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* Owner = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
    if (!Owner) { return; }
    Owner->SetActorEnableCollision(false);
    USceneComponent* Root = NewObject<USceneComponent>(Owner);
    Root->SetMobility(EComponentMobility::Static);
    Owner->SetRootComponent(Root);
    Owner->AddInstanceComponent(Root);
    Root->RegisterComponent();

    const auto Batch = [&](UMaterialInterface* Material)
    {
        auto* Component = NewObject<UInstancedStaticMeshComponent>(Owner);
        ConfigureMarking(*Owner, Component);
        Component->SetStaticMesh(Cube);
        Component->SetMaterial(0, Material);
        return Component;
    };
    const FColor Cream(240, 232, 213);
    UMaterialInstanceDynamic* Enamel = UMaterialInstanceDynamic::Create(Paint, Owner);
    Enamel->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(Cream));
    auto* Ink = Batch(Trim);
    auto* Ivory = Batch(Enamel);
    auto* Amber = Batch(Accent);

    const FSwitchyardFace Service{{2549, 1725, 250}, FRotator::ZeroRotator};
    const FSwitchyardFace Site{{1749, -260, 286}, FRotator::ZeroRotator};
    Service.SiteA(Ink, Ivory, Amber, true);
    Site.SiteA(Ink, Ivory, Amber, false);

    // High lane numbers and a continuous cap keep player-height surfaces quiet.
    const FSwitchyardFace Split{{-401, 1375, 278}, FRotator::ZeroRotator};
    Split.Bar(Ink, 0, 0, 224, 90);
    Split.Bar(Amber, 0, 0, 5, 90, 1.6);
    Split.Lettering(*Owner, TEXT("01"), -56, 0, 68, Cream);
    Split.Lettering(*Owner, TEXT("03"), 56, 0, 68, Cream);
    const FSwitchyardFace Lane{{600, 2049, 250}, FRotator(0, 90, 0)};
    Lane.Bar(Ink, 0, 158, 3850, 12);
    Lane.Bar(Amber, 0, 144, 3850, 6);
    Lane.Bar(Ink, 0, -232, 3850, 34);
    Lane.Lettering(*Owner, TEXT("03   /   SERVICE"), 340, 44, 66, FColor(48, 60, 65));

    // Transformer 02. Recessed-looking louvres and stencilled ID, using only
    // three instanced batches for all solid geometry across the yard.
    const FSwitchyardFace End{{-700, -1200, 130}, FRotator::ZeroRotator};
    const FSwitchyardFace Side{{-500, -1400, 130}, FRotator(0, 90, 0)};
    const FSwitchyardFace Return{{-300, -1200, 130}, FRotator(0, 180, 0)};
    for (const auto& Panel : {End, Side, Return})
    {
        Panel.Bar(Ink, 0, 121, 400, 18);
        Panel.Bar(Ink, 0, -117, 400, 26);
        Panel.Bar(Amber, 0, 103, 400, 6);
        for (int Seam : {-186, 0, 186}) { Panel.Bar(Ink, Seam, -2, 3, 204); }
        for (int Row = 0; Row < 7; ++Row)
        {
            Panel.Bar(Ink, 93, 73 - 10 * Row, 125, 6, 1.5, 2);
        }
        Panel.Lettering(*Owner, TEXT("02"), -93, 30, 104, Cream);
        Panel.Lettering(*Owner, TEXT("TRANSFORMER"), -93, -38, 17, Cream);
    }
    for (auto* Component : {Ink, Ivory, Amber}) { Component->RegisterComponent(); }
    UE_LOG(LogValStrike, Display, TEXT("Switchyard route signs active on Site01."));
}
