#include "VSFirearmPoses.h"

#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"

namespace VSFirearmPoses
{
    struct FVSFirearmBone
    {
        const TCHAR* Name;
        FQuat Rotation;
        FVector Translation;
    };

    #include "VSFirearmPoses.inl"

    bool Supports(const USkeletalMesh& Mesh)
    {
        // Both poses have the same parent-first list of deforming bones.
        static_assert(UE_ARRAY_COUNT(RiflePose) == UE_ARRAY_COUNT(PistolPose));
        const FReferenceSkeleton& Skeleton = Mesh.GetRefSkeleton();
        for (const FVSFirearmBone& Bone : RiflePose)
        {
            if (Skeleton.FindBoneIndex(FName(Bone.Name)) == INDEX_NONE) { return false; }
        }
        return true;
    }

    void Apply(UPoseableMeshComponent& Hands, bool bPistol)
    {
        // SetBoneTransformByName resolves the parent from the pose written so far.
        // Set once on attachment. Following the model needs no bone writes per tick.
        const auto& Pose = bPistol ? PistolPose : RiflePose;
        for (const FVSFirearmBone& Bone : Pose)
        {
            Hands.SetBoneTransformByName(FName(Bone.Name), FTransform(Bone.Rotation.GetNormalized(), Bone.Translation),
                EBoneSpaces::ComponentSpace);
        }
        Hands.RefreshBoneTransforms();
    }

    const FTransform& Frame(bool bPistol)
    {
        return bPistol ? PistolFrame : RifleFrame;
    }
}
