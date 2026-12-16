#include "BSDevLibrary.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "ReferenceSkeleton.h"
#if WITH_EDITOR
#include "Editor.h"
#include "EngineUtils.h"
#include "LandscapeProxy.h"
#include "StatusBarSubsystem.h"
#endif

int32 UBSDevLibrary::RecookLandscapePhysicalMaterials()
{
	int32 Told = 0;
#if WITH_EDITOR
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (World)
	{
		for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
		{
			It->ChangedPhysMaterial();
			It->MarkPackageDirty();
			++Told;
		}
	}
#endif
	return Told;
}

bool UBSDevLibrary::DismissEditorDrawers()
{
#if WITH_EDITOR
	if (GEditor)
	{
		if (UStatusBarSubsystem* StatusBars = GEditor->GetEditorSubsystem<UStatusBarSubsystem>())
		{
			return StatusBars->ForceDismissDrawer();
		}
	}
#endif
	return false;
}

FString UBSDevLibrary::SetSkeletonSocket(USkeleton* Skeleton, FName SocketName, FName Bone, FVector Location, FRotator Rotation)
{
	if (!Skeleton || SocketName.IsNone())
	{
		return FString();
	}
	const FReferenceSkeleton& Reference = Skeleton->GetReferenceSkeleton();
	const int32 BoneIndex = Reference.FindBoneIndex(Bone);
	if (BoneIndex == INDEX_NONE)
	{
		return FString();
	}
	USkeletalMeshSocket* Socket = Skeleton->FindSocket(SocketName);
	const bool bMade = Socket == nullptr;
	Skeleton->Modify();
	if (bMade)
	{
		Socket = NewObject<USkeletalMeshSocket>(Skeleton);
		Socket->SocketName = SocketName;
		Skeleton->Sockets.Add(Socket);
	}
	Socket->BoneName = Bone;
	Socket->RelativeLocation = Location;
	Socket->RelativeRotation = Rotation;
	Socket->RelativeScale = FVector::OneVector;
	Skeleton->MarkPackageDirty();

	// The bone in the reference pose, in the body's own space: its own place, then each parent's.
	FTransform InBody = FTransform::Identity;
	for (int32 Index = BoneIndex; Index != INDEX_NONE; Index = Reference.GetParentIndex(Index))
	{
		InBody = InBody * Reference.GetRefBonePose()[Index];
	}
	const FTransform SocketInBody = FTransform(Rotation, Location) * InBody;
	const FVector At = SocketInBody.GetLocation();
	const FVector Up = SocketInBody.GetUnitAxis(EAxis::Z);
	const FVector Front = SocketInBody.GetUnitAxis(EAxis::X);
	return FString::Printf(TEXT("%s %s on %s | at %.2f %.2f %.2f | up %.3f %.3f %.3f | front %.3f %.3f %.3f"),
		bMade ? TEXT("made") : TEXT("moved"), *SocketName.ToString(), *Bone.ToString(),
		At.X, At.Y, At.Z, Up.X, Up.Y, Up.Z, Front.X, Front.Y, Front.Z);
}

FString UBSDevLibrary::SetMeshSocket(USkeletalMesh* Mesh, FName SocketName, FName Bone, FVector Location, FRotator Rotation)
{
	if (!Mesh || SocketName.IsNone() || Mesh->GetRefSkeleton().FindBoneIndex(Bone) == INDEX_NONE)
	{
		return FString();
	}
	// Only the mesh's own sockets: the skeleton's socket of this name stays as it is for every other body.
	USkeletalMeshSocket* Socket = nullptr;
	for (USkeletalMeshSocket* Own : Mesh->GetMeshOnlySocketList())
	{
		if (Own && Own->SocketName == SocketName)
		{
			Socket = Own;
			break;
		}
	}
	const bool bMade = Socket == nullptr;
	Mesh->Modify();
	if (bMade)
	{
		Socket = NewObject<USkeletalMeshSocket>(Mesh);
		Socket->SocketName = SocketName;
		Mesh->GetMeshOnlySocketList().Add(Socket);
	}
	Socket->BoneName = Bone;
	Socket->RelativeLocation = Location;
	Socket->RelativeRotation = Rotation;
	Socket->RelativeScale = FVector::OneVector;
	Mesh->RebuildSocketMap();
	Mesh->MarkPackageDirty();
	return FString::Printf(TEXT("%s %s on %s of %s"), bMade ? TEXT("made") : TEXT("moved"), *SocketName.ToString(), *Bone.ToString(),
		*Mesh->GetName());
}

int32 UBSDevLibrary::SetTranslationRetargeting(USkeleton* Skeleton, FName AnimationBone, FName ScaledBone)
{
	if (!Skeleton)
	{
		return 0;
	}
	const FReferenceSkeleton& Reference = Skeleton->GetReferenceSkeleton();
	const int32 Count = Reference.GetRawBoneNum();
	Skeleton->Modify();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Skeleton->SetBoneTranslationRetargetingMode(Index, EBoneTranslationRetargetingMode::Skeleton);
	}
	const int32 FromClip = Reference.FindRawBoneIndex(AnimationBone);
	if (FromClip != INDEX_NONE)
	{
		Skeleton->SetBoneTranslationRetargetingMode(FromClip, EBoneTranslationRetargetingMode::Animation);
	}
	const int32 Scaled = Reference.FindRawBoneIndex(ScaledBone);
	if (Scaled != INDEX_NONE)
	{
		Skeleton->SetBoneTranslationRetargetingMode(Scaled, EBoneTranslationRetargetingMode::AnimationScaled);
	}
	Skeleton->MarkPackageDirty();
	return Count;
}

FString UBSDevLibrary::DescribeTranslationRetargeting(const USkeleton* Skeleton)
{
	if (!Skeleton)
	{
		return TEXT("no skeleton");
	}
	const FReferenceSkeleton& Reference = Skeleton->GetReferenceSkeleton();
	int32 OnSkeleton = 0, OnAnimation = 0, OnScaled = 0, OnOther = 0;
	FString Others;
	for (int32 Index = 0; Index < Reference.GetRawBoneNum(); ++Index)
	{
		const EBoneTranslationRetargetingMode::Type Mode = Skeleton->GetBoneTranslationRetargetingMode(Index);
		const TCHAR* Word = TEXT("other");
		switch (Mode)
		{
		case EBoneTranslationRetargetingMode::Skeleton: ++OnSkeleton; continue;
		case EBoneTranslationRetargetingMode::Animation: ++OnAnimation; Word = TEXT("Animation"); break;
		case EBoneTranslationRetargetingMode::AnimationScaled: ++OnScaled; Word = TEXT("AnimationScaled"); break;
		default: ++OnOther; break;
		}
		Others += FString::Printf(TEXT("%s%s=%s"), Others.IsEmpty() ? TEXT("") : TEXT(", "), *Reference.GetBoneName(Index).ToString(), Word);
	}
	return FString::Printf(TEXT("bones=%d skeleton=%d animation=%d scaled=%d other=%d | %s"), Reference.GetRawBoneNum(),
		OnSkeleton, OnAnimation, OnScaled, OnOther, *Others);
}
