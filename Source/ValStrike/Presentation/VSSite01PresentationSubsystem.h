#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "VSSite01PresentationSubsystem.generated.h"

// The same non-interactive wayfinding layer runs in practice and on match clients.
UCLASS()
class UVSSite01PresentationSubsystem final : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void OnWorldBeginPlay(UWorld& World) override;

protected:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
};
