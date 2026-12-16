#pragma once

#include "CoreMinimal.h"

class UPoseableMeshComponent;
class USkeletalMesh;

namespace VSFirearmPoses
{
    bool Supports(const USkeletalMesh& Mesh);
    void Apply(UPoseableMeshComponent& Hands, bool bPistol);
    const FTransform& Frame(bool bPistol);
}
