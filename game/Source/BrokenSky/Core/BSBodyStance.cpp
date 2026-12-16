#include "BSBodyStance.h"
#include "BSBodyTop.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "ReferenceSkeleton.h"
#include "UObject/ObjectKey.h"

namespace
{
	/** The bone a body is carried by: its pelvis by name, else the first bone two limbs or more grow from. */
	struct FStanceTrunk
	{
		int32 Bone = INDEX_NONE;
		FVector At = FVector::ZeroVector;      // in the reference pose, in the mesh's space
		int32 Bones = 0;
	};

	const FStanceTrunk& StanceTrunkOf(const USkeletalMesh* Asset)
	{
		static TMap<TObjectKey<USkeletalMesh>, FStanceTrunk> Known;
		if (const FStanceTrunk* Found = Known.Find(Asset))
		{
			return *Found;
		}
		FStanceTrunk Made;
		const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
		Made.Bones = Skeleton.GetNum();
		for (int32 Bone = 0; Bone < Made.Bones && Made.Bone == INDEX_NONE; ++Bone)
		{
			const FString Name = Skeleton.GetBoneName(Bone).ToString().ToLower();
			if (Name.Contains(TEXT("pelvis")) || Name.EndsWith(TEXT("hips")))
			{
				Made.Bone = Bone;
			}
		}
		if (Made.Bone == INDEX_NONE)
		{
			TArray<int32> Children;
			Children.SetNumZeroed(Made.Bones);
			for (int32 Bone = 1; Bone < Made.Bones; ++Bone)
			{
				const int32 Parent = Skeleton.GetParentIndex(Bone);
				if (Children.IsValidIndex(Parent))
				{
					++Children[Parent];
				}
			}
			// (Not the root: it stands on the ground whatever the body does.)
			for (int32 Bone = 1; Bone < Made.Bones && Made.Bone == INDEX_NONE; ++Bone)
			{
				Made.Bone = Children[Bone] >= 2 ? Bone : INDEX_NONE;
			}
		}
		if (Made.Bone != INDEX_NONE)
		{
			FTransform InMesh = Skeleton.GetRefBonePose()[Made.Bone];
			for (int32 Parent = Skeleton.GetParentIndex(Made.Bone); Parent != INDEX_NONE; Parent = Skeleton.GetParentIndex(Parent))
			{
				InMesh *= Skeleton.GetRefBonePose()[Parent];
			}
			Made.At = InMesh.GetLocation();
		}
		return Known.Add(Asset, Made);
	}

	/** What is kept of a body: its leading mesh and how high it stands over that mesh's own place. Looked at again twice a
	 *  second (a helmet put on, another body), not in every frame. */
	struct FStanceBody
	{
		TWeakObjectPtr<const USkeletalMeshComponent> Leader;
		TObjectKey<USkeletalMesh> Asset;
		double Top = 0.0;
		double Again = -1.0;
		bool bHas = false;
	};
}

bool FBSBodyStance::Of(const AActor* Unit, double& OutStanding, double& OutTrunk)
{
	if (!Unit || !Unit->GetWorld())
	{
		return false;
	}
	static TMap<TObjectKey<AActor>, FStanceBody> Bodies;
	static int32 LookAt = 512;
	if (Bodies.Num() >= LookAt)
	{
		// Bodies that are gone leave their rows behind.
		for (auto It = Bodies.CreateIterator(); It; ++It)
		{
			if (!It.Key().ResolveObjectPtr())
			{
				It.RemoveCurrent();
			}
		}
		LookAt = FMath::Max(512, Bodies.Num() * 2);
	}
	FStanceBody& Body = Bodies.FindOrAdd(Unit);
	const double Now = Unit->GetWorld()->GetRealTimeSeconds();
	const USkeletalMeshComponent* Leader = Body.Leader.Get();
	// (A clock that stands before the row's: another level has begun.)
	if (Now >= Body.Again || Body.Again > Now + 1.0 || (Body.bHas && (!Leader || Body.Asset != TObjectKey<USkeletalMesh>(Leader->GetSkeletalMeshAsset()))))
	{
		Leader = FBSBodyTop::LeaderOf(Unit);
		double Top = 0.0;
		Body.bHas = Leader && FBSBodyTop::Standing(Unit, Top);
		Body.Leader = Leader;
		Body.Asset = Leader ? Leader->GetSkeletalMeshAsset() : nullptr;
		Body.Top = Body.bHas ? Top - Leader->GetComponentLocation().Z : 0.0;
		Body.Again = Now + 0.4 + 0.2 * (Unit->GetUniqueID() % 16) / 16.0;
	}
	if (!Body.bHas || !Leader)
	{
		return false;
	}
	OutTrunk = 0.0;
	const FTransform& ToWorld = Leader->GetComponentTransform();
	const double Base = Unit->GetActorLocation().Z;
	OutStanding = ToWorld.GetLocation().Z + Body.Top - Base;
	const FStanceTrunk& Trunk = StanceTrunkOf(Leader->GetSkeletalMeshAsset());
	const TArray<FTransform>& Pose = Leader->GetComponentSpaceTransforms();
	if (Trunk.Bone == INDEX_NONE || Pose.Num() != Trunk.Bones)
	{
		return true;      // no pose yet (a body that was never drawn): as it stands
	}
	OutTrunk = ToWorld.TransformPosition(Pose[Trunk.Bone].GetTranslation()).Z - ToWorld.TransformPosition(Trunk.At).Z;
	return true;
}
