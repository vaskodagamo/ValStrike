#include "VSFirearmBodyAnimInstance.h"

#include "Animation/AnimationAsset.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"

namespace
{
    void SampleFirearmClip(const UAnimSequence& Clip, float Phase, FPoseContext& Context)
    {
        FAnimationPoseData Data(Context);
        Clip.GetAnimationPose(Data, FAnimExtractContext(static_cast<double>(Phase) * Clip.GetPlayLength()));
    }

    // Approximate sole heights measured on the UrbanEntry01 skin, in cm.
    // Correct the walk's uneven clearance and the dip when a straight leg
    // blends back to standing. Leave the flight phase of the run intact.
    float GaitHeight(const FVSFirearmPose& Input)
    {
        const float Phase = UE_TWO_PI * Input.Phase;
        const float Heel = FMath::Max(0.0f, FMath::Cos(Phase - 0.31f));
        const float WalkClearance = 1.5f + 1.6f * FMath::Square(FMath::Square(Heel));
        const float Run = Input.Running;
        const float Clearance = FMath::Lerp(WalkClearance, 0.85f, Run) - 2.0f * Run * (1.0f - Run);
        const float Stretch = FMath::Sin(Phase + FMath::Lerp(-0.38f, 0.72f, Run));
        const float Dip = 1.0f + 2.6f * FMath::Square(FMath::Square(Stretch));
        return Input.Moving * (4.0f * (1.0f - Input.Moving) * Dip - Clearance);
    }

    struct FVSFirearmBodyProxy final : public FAnimInstanceProxy
    {
        explicit FVSFirearmBodyProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

        virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
        {
            FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
            Input = CastChecked<UVSFirearmBodyAnimInstance>(Instance)->Pose;
        }

        virtual bool Evaluate(FPoseContext& Output) override
        {
            if (!Input.Hold)
            {
                Output.ResetToRefPose();
                return true;
            }
            SampleFirearmClip(*Input.Hold, 0.0f, Output);
            const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
            const FReferenceSkeleton& Reference = Bones.GetReferenceSkeleton();
            auto Index = [&](const TCHAR* Name)
            {
                return Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Reference.FindBoneIndex(FName(Name))));
            };
            const FCompactPoseBoneIndex Hips = Index(TEXT("pelvis"));
            const FCompactPoseBoneIndex Spine = Index(TEXT("spine_01"));
            if (!Hips.IsValid() || !Spine.IsValid()) { return true; }
            const FTransform RestHips = Output.Pose[Hips];
            const FTransform RestSpine = Output.Pose[Spine] * RestHips;
            FVector Offset(0.0, 0.0, Input.Breath);
            if (Input.Moving > 0.001f && (Input.Walk || Input.Run))
            {
                // Both clips use the same pelvis-root skeleton. At full walk/run
                // only one moving pose needs sampling. The run's stance arrives
                // about a tenth of a cycle earlier than the walk's.
                const float RunPhase = FMath::Frac(Input.Phase + 0.9f);
                const bool bRunOnly = !Input.Walk || (Input.Run && Input.Running >= 0.999f);
                FPoseContext Gait(this);
                SampleFirearmClip(bRunOnly ? *Input.Run : *Input.Walk, bRunOnly ? RunPhase : Input.Phase, Gait);
                if (!bRunOnly && Input.Run && Input.Running > 0.001f)
                {
                    FPoseContext Fast(this);
                    SampleFirearmClip(*Input.Run, RunPhase, Fast);
                    for (const FCompactPoseBoneIndex Bone : Gait.Pose.ForEachBoneIndex())
                    {
                        Gait.Pose[Bone].BlendWith(Fast.Pose[Bone], Input.Running);
                    }
                }
                for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
                {
                    if (Bone != Spine && !Bones.BoneIsChildOf(Bone, Spine))
                    {
                        Output.Pose[Bone].BlendWith(Gait.Pose[Bone], Input.Moving);
                    }
                }
                FTransform& Pelvis = Output.Pose[Hips];
                const FQuat Turn = FRotator(0, Input.LegYaw, 0).Quaternion();
                Pelvis.SetRotation(Turn * Pelvis.GetRotation());
                FVector Travel = Turn.RotateVector(Pelvis.GetTranslation() - RestHips.GetTranslation());
                Travel.Z += GaitHeight(Input);
                Pelvis.SetTranslation(RestHips.GetTranslation() + Travel);
                Offset += Travel;
            }

            // Taper the pelvis turn across the jacket instead of putting the
            // entire counter-rotation at the belt. The chest still faces forward.
            const FCompactPoseBoneIndex Mid = Index(TEXT("spine_02"));
            const FCompactPoseBoneIndex Chest = Index(TEXT("spine_03"));
            const bool bSpineChain = Mid.IsValid() && Chest.IsValid()
                && Output.Pose.GetParentBoneIndex(Mid) == Spine && Output.Pose.GetParentBoneIndex(Chest) == Mid;
            const float Sway = Input.Moving * FMath::Sin(UE_TWO_PI * Input.Phase);
            const FQuat Lean = FRotator(-Input.Moving * (1.5f + 5.5f * Input.Running), 0, -1.35f * Sway).Quaternion();
            auto Bend = [&](const FTransform& Rest, float Fraction)
            {
                const FQuat Rotation = Lean * FRotator(0, Input.LegYaw * Fraction, 0).Quaternion();
                const FVector Pivot = RestSpine.GetTranslation();
                return FTransform(Rotation * Rest.GetRotation(),
                    Pivot + Offset + Rotation.RotateVector(Rest.GetTranslation() - Pivot), Rest.GetScale3D());
            };
            const FTransform Lower = Bend(RestSpine, bSpineChain ? 0.63f : 0.0f);
            Output.Pose[Spine] = Lower.GetRelativeTransform(Output.Pose[Hips]);
            if (bSpineChain)
            {
                const FTransform RestMid = Output.Pose[Mid] * RestSpine;
                const FTransform RestChest = Output.Pose[Chest] * RestMid;
                const FTransform Middle = Bend(RestMid, 0.32f);
                Output.Pose[Mid] = Middle.GetRelativeTransform(Lower);
                Output.Pose[Chest] = Bend(RestChest, 0.0f).GetRelativeTransform(Middle);
            }

            // Rotate both shoulders through the same arc around the upper chest.
            // Moving them as a pair preserves the authored two-hand relationship.
            if (Chest.IsValid() && !FMath::IsNearlyZero(Input.ShoulderPitch))
            {
                FTransform ChestSpace = Output.Pose[Chest];
                for (FCompactPoseBoneIndex Parent = Output.Pose.GetParentBoneIndex(Chest);
                     Parent.IsValid(); Parent = Output.Pose.GetParentBoneIndex(Parent))
                {
                    ChestSpace = ChestSpace * Output.Pose[Parent];
                }
                const FQuat Arc = FRotator(Input.ShoulderPitch, 0, 0).Quaternion();
                const FQuat Local = ChestSpace.GetRotation().Inverse() * Arc * ChestSpace.GetRotation();
                for (const FCompactPoseBoneIndex Shoulder : {Index(TEXT("clavicle_l")), Index(TEXT("clavicle_r"))})
                {
                    if (Shoulder.IsValid() && Output.Pose.GetParentBoneIndex(Shoulder) == Chest)
                    {
                        FTransform& Joint = Output.Pose[Shoulder];
                        Joint.SetTranslation(Local.RotateVector(Joint.GetTranslation()));
                        Joint.SetRotation(Local * Joint.GetRotation());
                    }
                }
            }
            return true;
        }

        FVSFirearmPose Input;
    };
}

FAnimInstanceProxy* UVSFirearmBodyAnimInstance::CreateAnimInstanceProxy()
{
    return new FVSFirearmBodyProxy(this);
}

void UVSFirearmBodyAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
    delete static_cast<FVSFirearmBodyProxy*>(InProxy);
}
