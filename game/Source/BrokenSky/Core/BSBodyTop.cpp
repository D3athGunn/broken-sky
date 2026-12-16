#include "BSBodyTop.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"

namespace
{
	/** The top of one mesh's own bounds in its component's space (the reference pose). */
	bool TopOfMesh(const USkeletalMeshComponent* Part, double& OutTop)
	{
		const USkeletalMesh* Asset = Part && Part->IsVisible() ? Part->GetSkeletalMeshAsset() : nullptr;
		if (!Asset)
		{
			return false;
		}
		const FBoxSphereBounds Bounds = Asset->GetImportedBounds();
		OutTop = Bounds.Origin.Z + Bounds.BoxExtent.Z;
		return Bounds.BoxExtent.Z > 0.0;
	}

	/** The highest of the body's meshes' tops, in the leader's space: a hero's body, head and hair are meshes of
	 *  their own on one skeleton and stand in one space. */
	bool StandingTop(const AActor* Unit, const USkeletalMeshComponent* Leader, double& OutTop)
	{
		bool bFound = TopOfMesh(Leader, OutTop);
		OutTop = bFound ? OutTop : 0.0;
		// A part that follows the leader's pose stands in its space; any other part (a mount under the rider, a tool in a
		// hand) is not the body's own top. The leader knows who follows it: nobody looks through all the parts of the body
		// for that (the plates ask for every body in every frame).
		for (const TWeakObjectPtr<USkinnedMeshComponent>& Follower : Leader->GetFollowerPoseComponents())
		{
			const USkeletalMeshComponent* Part = Cast<USkeletalMeshComponent>(Follower.Get());
			double Top = 0.0;
			if (Part && Part->GetOwner() == Unit && Part->LeaderPoseComponent.Get() == Leader && TopOfMesh(Part, Top))
			{
				OutTop = bFound ? FMath::Max(OutTop, Top) : Top;
				bFound = true;
			}
		}
		return bFound;
	}

	/** What the leader's reference pose says of its bones: the highest of those that count, in its component's space,
	 *  and which ones count. */
	struct FBonesOfReference
	{
		double Highest = 0.0;
		TBitArray<> Counts;
		TArray<int32> Which;      // (the same bones, one after another)
	};

	/** A bone of an arm from the elbow down, or of what the hand holds. A hand held up over the head (a wave, a cast, a
	 *  swing) is not the top of the body: the plate must not go up with it. */
	bool IsOfAnArm(const FString& Name)
	{
		return Name.Contains(TEXT("hand"), ESearchCase::IgnoreCase) || Name.Contains(TEXT("forearm"), ESearchCase::IgnoreCase)
			|| Name.Contains(TEXT("lowerarm"), ESearchCase::IgnoreCase) || Name.Contains(TEXT("elbow"), ESearchCase::IgnoreCase)
			|| Name.Contains(TEXT("wrist"), ESearchCase::IgnoreCase) || Name.Contains(TEXT("weapon"), ESearchCase::IgnoreCase);
	}

	/** Kept for each mesh: the plates ask on every frame, and the answer is the mesh's own. Game thread only. The
	 *  answer is used at once: the next question may move the rows. */
	const FBonesOfReference* BonesOfReference(const USkeletalMeshComponent* Leader)
	{
		const USkeletalMesh* Asset = Leader->GetSkeletalMeshAsset();
		if (!Asset)
		{
			return nullptr;
		}
		static TMap<TWeakObjectPtr<const USkeletalMesh>, FBonesOfReference> Known;
		if (const FBonesOfReference* Found = Known.Find(Asset))
		{
			return Found;
		}
		if (Known.Num() > 512)
		{
			Known.Reset();      // meshes that are gone leave their rows behind
		}
		const FReferenceSkeleton& Bones = Asset->GetRefSkeleton();
		TArray<FTransform> InComponent;
		InComponent.SetNum(Bones.GetNum());
		FBonesOfReference Row;
		Row.Counts.Init(true, Bones.GetNum());
		double HighestOfAll = 0.0;
		int32 Counted = 0;
		for (int32 Bone = 0; Bone < Bones.GetNum(); ++Bone)
		{
			// A parent always stands before its children in the list.
			const int32 Parent = Bones.GetParentIndex(Bone);
			InComponent[Bone] = Parent == INDEX_NONE ? Bones.GetRefBonePose()[Bone] : Bones.GetRefBonePose()[Bone] * InComponent[Parent];
			const double Height = InComponent[Bone].GetLocation().Z;
			HighestOfAll = FMath::Max(HighestOfAll, Height);
			// An arm's bone, and all that hangs on it (the fingers, a tool's bone).
			if ((Parent != INDEX_NONE && !Row.Counts[Parent]) || IsOfAnArm(Bones.GetBoneName(Bone).ToString()))
			{
				Row.Counts[Bone] = false;
				continue;
			}
			Row.Highest = FMath::Max(Row.Highest, Height);
			++Counted;
		}
		if (Counted == 0)
		{
			// A skeleton of nothing but such bones: all of them count.
			Row.Counts.Init(true, Bones.GetNum());
			Row.Highest = HighestOfAll;
		}
		for (TConstSetBitIterator<> Bone(Row.Counts); Bone; ++Bone)
		{
			Row.Which.Add(Bone.GetIndex());
		}
		return &Known.Add(Asset, MoveTemp(Row));
	}
}

const USkeletalMeshComponent* FBSBodyTop::LeaderOf(const AActor* Unit)
{
	if (!Unit)
	{
		return nullptr;
	}
	if (const ACharacter* Character = Cast<ACharacter>(Unit))
	{
		if (Character->GetMesh() && Character->GetMesh()->GetSkeletalMeshAsset())
		{
			return Character->GetMesh();
		}
	}
	TInlineComponentArray<USkeletalMeshComponent*> Parts(Unit);
	for (const USkeletalMeshComponent* Part : Parts)
	{
		if (Part && Part->IsVisible() && Part->GetSkeletalMeshAsset() && !Part->LeaderPoseComponent.IsValid())
		{
			return Part;
		}
	}
	return nullptr;
}

bool FBSBodyTop::Standing(const AActor* Unit, double& OutTopZ)
{
	const USkeletalMeshComponent* Leader = LeaderOf(Unit);
	double Top = 0.0;
	if (!Leader || !StandingTop(Unit, Leader, Top))
	{
		return false;
	}
	OutTopZ = Leader->GetComponentTransform().TransformPosition(FVector(0.0, 0.0, Top)).Z;
	return true;
}

bool FBSBodyTop::Now(const AActor* Unit, double& OutTopZ)
{
	const USkeletalMeshComponent* Leader = LeaderOf(Unit);
	double Top = 0.0;
	if (!Leader || !StandingTop(Unit, Leader, Top))
	{
		return false;
	}
	const TArray<FTransform>& Pose = Leader->GetComponentSpaceTransforms();
	const FTransform& ToWorld = Leader->GetComponentTransform();
	// The highest bone that counts: an arm from the elbow down does not (a hand held up is not the body's top).
	// No pose yet (a body that was never drawn), or a pose that is not of this mesh's bones: as it stands in its
	// reference pose.
	const FBonesOfReference* Reference = Pose.Num() > 0 ? BonesOfReference(Leader) : nullptr;
	if (!Reference || Reference->Counts.Num() != Pose.Num())
	{
		OutTopZ = ToWorld.TransformPosition(FVector(0.0, 0.0, Top)).Z;
		return true;
	}
	if (Reference->Which.IsEmpty())
	{
		OutTopZ = ToWorld.TransformPosition(FVector(0.0, 0.0, Top)).Z;
		return true;
	}
	// Only the height is wanted, so only the height is worked out: a bone's three numbers times the body's third column.
	const FMatrix Body = ToWorld.ToMatrixWithScale();
	const double X = Body.M[0][2], Y = Body.M[1][2], Z = Body.M[2][2];
	double Highest = -UE_BIG_NUMBER;
	for (const int32 Bone : Reference->Which)
	{
		const FVector At = Pose[Bone].GetTranslation();
		Highest = FMath::Max(Highest, At.X * X + At.Y * Y + At.Z * Z);
	}
	Highest += Body.M[3][2];
	// The crown: what the meshes have over that bone when the body stands (skull, hair, horns), at the body's own
	// size.
	const double Crown = FMath::Max(Top - Reference->Highest, 0.0) * ToWorld.GetScale3D().Z;
	OutTopZ = Highest + Crown;
	return true;
}
