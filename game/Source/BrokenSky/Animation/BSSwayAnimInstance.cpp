#include "BSSwayAnimInstance.h"
#include "BSSwayCheats.h"
#include "BrokenSky.h"
#include "Animation/AnimClassInterface.h"
#include "Animation/Skeleton.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/SkeletalMeshRenderData.h"

void FBSSwayProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	PendingSeconds += DeltaSeconds;
	if (UBSSwayAnimInstance* Owner = Cast<UBSSwayAnimInstance>(InAnimInstance))   // Cast kept: the instance's own worker (a friend) reads and writes its private state
	{
		Owner->BuildSwayInput(*this);
		if (!bStepAsked)
		{
			bStepAsked = true;
			BeforeSway = Owner->MakePoseStep();
		}
	}
	if (BeforeSway.IsValid())
	{
		BeforeSway->PreUpdate(InAnimInstance, DeltaSeconds);
	}
}

void FBSSwayProxy::PreEvaluateAnimation(UAnimInstance* InAnimInstance)
{
	FAnimInstanceProxy::PreEvaluateAnimation(InAnimInstance);
	if (BeforeSway.IsValid())
	{
		BeforeSway->PreEvaluate(InAnimInstance);
	}
}

bool FBSSwayProxy::Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode)
{
	// the graph first, as if nothing were here; then the sway on the pose it made
	EvaluateAnimationNode_WithRoot(Output, InRootNode);
	if (BeforeSway.IsValid() && InRootNode == GetRootNode())
	{
		BeforeSway->Evaluate(Output, GetComponentTransform());
	}
	if (bActive && InRootNode == GetRootNode())
	{
		Solver.Evaluate(Output.Pose, GetComponentTransform(), PendingSeconds, Input, Settings);
		PendingSeconds = 0.f;
		Input.bReset = false;
		Input.bMarkStats = false;
	}
	return true;
}

void FBSSwayProxy::PostEvaluate(UAnimInstance* InAnimInstance)
{
	FAnimInstanceProxy::PostEvaluate(InAnimInstance);
	if (BeforeSway.IsValid())
	{
		BeforeSway->PostEvaluate(InAnimInstance);
	}
	if (UBSSwayAnimInstance* Owner = Cast<UBSSwayAnimInstance>(InAnimInstance))   // Cast kept: the instance's own worker (a friend) reads and writes its private state
	{
		Owner->SwayWeight = bActive ? Solver.GetWeight() : 0.f;
		if (Owner->bSwayWatched)
		{
			Owner->SwayStats = Solver.Stats;
		}
	}
}

FAnimInstanceProxy* UBSSwayAnimInstance::CreateAnimInstanceProxy()
{
	return new FBSSwayProxy(this);
}

void UBSSwayAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}

void UBSSwayAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	ProfileGeneration = -1;
	TrailMode = -1;
	LastAttachParent.Reset();
	LastAttachSocket = NAME_None;
	UBSSwayCheats::RegisterWithCheatManagers(GetWorld());
}

int32 UBSSwayAnimInstance::SetTrailNodes(bool bOn)
{
	// The graph's Trail Controllers (Tools/Hero/build_hero_abp.py made them before D028) are switched by their own
	// alpha, here, so the Blueprint need not be built again for the sway to be the only thing that lags a chain.
	int32 Found = 0;
	if (const IAnimClassInterface* Class = IAnimClassInterface::GetFromClass(GetClass()))
	{
		for (const FStructProperty* Property : Class->GetAnimNodeProperties())
		{
			if (Property && Property->Struct && Property->Struct->GetFName() == FName(TEXT("AnimNode_Trail")))
			{
				if (const FFloatProperty* Alpha = FindFProperty<FFloatProperty>(Property->Struct, TEXT("Alpha")))
				{
					Alpha->SetPropertyValue_InContainer(Property->ContainerPtrToValuePtr<void>(this), bOn ? 1.f : 0.f);
					++Found;
				}
			}
		}
	}
	TrailNodes = Found;
	return Found;
}

void UBSSwayAnimInstance::TakeProfile()
{
	// The followers' list below is read here and changed by UBSWornComponent::Refresh, both on the game thread only.
	check(IsInGameThread());
	FBSSwayLibrary& Library = FBSSwayLibrary::Get();
	ProfileGeneration = Library.GetGeneration();
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	Profile = !SwayProfile.IsNone()
		? Library.FindProfileByName(SwayProfile)
		: Library.FindProfile(Asset ? Asset->GetFName() : NAME_None, CurrentSkeleton ? CurrentSkeleton->GetFName() : NAME_None);
	bProfileNew = true;
	LiveChains = 0;
	if (!Profile.IsValid() || !Asset)
	{
		return;
	}
	// A chain sways only where the mesh has skin on it: every body of a skeleton has the cloak's bones, few have a cloak.
	const FSkeletalMeshRenderData* Data = Asset->GetResourceForRendering();
	if (!Data || Data->LODRenderData.Num() == 0)
	{
		LiveChains = 0xffffffffu;
		return;
	}
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	TSet<FName> Skinned;
	for (const FBoneIndexType Bone : Data->LODRenderData[0].ActiveBoneIndices)
	{
		Skinned.Add(Skeleton.GetBoneName(Bone));
	}
	// (The gear lane's.) A worn piece led by this body's pose counts as the body's own skin: a cloak put on a body
	// that has none of its own makes the cloak's chains live (UBSWornComponent calls SwayFollowersChanged). Game thread
	// only: FBSSwayProxy::PreUpdate calls this, which UAnimInstance::PreUpdateAnimation reaches through
	// GetProxyOnGameThread (check(IsInGameThread()), after this mesh's worker task is waited for); the followers' list
	// is changed on the game thread too (SetLeaderPoseComponent), and the worker reads LiveChains only as Input's copy.
	for (const TWeakObjectPtr<USkinnedMeshComponent>& Follower : Mesh->GetFollowerPoseComponents())
	{
		const USkeletalMesh* Piece = Follower.IsValid() ? Cast<USkeletalMesh>(Follower->GetSkinnedAsset()) : nullptr;
		const FSkeletalMeshRenderData* PieceData = Piece ? Piece->GetResourceForRendering() : nullptr;
		if (PieceData && PieceData->LODRenderData.Num() > 0)
		{
			for (const FBoneIndexType Bone : PieceData->LODRenderData[0].ActiveBoneIndices)
			{
				Skinned.Add(Piece->GetRefSkeleton().GetBoneName(Bone));
			}
		}
	}
	for (int32 Index = 0; Index < Profile->Chains.Num(); ++Index)
	{
		for (const FName& Bone : Profile->Chains[Index].Bones)
		{
			if (Skinned.Contains(Bone))
			{
				LiveChains |= 1u << Index;
				break;
			}
		}
	}
	if (FBSSwayLibrary::bLog)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Sway: %s"), *DescribeSway());
	}
}

void UBSSwayAnimInstance::BuildSwayInput(FBSSwayProxy& Proxy)
{
	FBSSwayLibrary& Library = FBSSwayLibrary::Get();
	if (ProfileGeneration != Library.GetGeneration())
	{
		TakeProfile();
	}
	if (bProfileNew)
	{
		Proxy.Solver.SetProfile(Profile);
		bProfileNew = false;
	}
	const int32 Mode = FBSSwayLibrary::Mode;
	if (TrailMode != Mode)
	{
		SetTrailNodes(Mode == 2);
		TrailMode = Mode;
	}
	Proxy.bActive = bSway && Mode == 1 && Profile.IsValid() && LiveChains != 0;
	if (!Proxy.bActive)
	{
		return;
	}
	Proxy.Settings = Library.GetSettings();
	FBSSwayFrameInput& Input = Proxy.Input;
	Input.LiveChains = LiveChains;
	Input.bReset = Input.bReset || bSwayResetAsked;
	Input.bMarkStats = Input.bMarkStats || bSwayMarkAsked;
	Input.bWatched = bSwayWatched;
	bSwayResetAsked = false;
	bSwayMarkAsked = false;

	// A body taken from one place and hung on another (a rider into the saddle and out of it) starts at rest there.
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	if (Mesh)
	{
		USceneComponent* Parent = Mesh->GetAttachParent();
		const FName Socket = Mesh->GetAttachSocketName();
		if (LastAttachParent.Get() != Parent || LastAttachSocket != Socket)
		{
			Input.bReset = true;
			LastAttachParent = Parent;
			LastAttachSocket = Socket;
		}
	}

	// The player's own body and mount sway always and keep off the body; everybody else near the camera.
	const APawn* Pawn = Cast<APawn>(GetOwningActor());
	const bool bPlayers = Pawn && Pawn->IsPlayerControlled();
	Input.bCollide = true;
	Input.WeightTarget = 1.f;
	if (!bPlayers && Mesh)
	{
		Input.bCollide = Proxy.Settings.bOthersCollide;
		const UWorld* World = GetWorld();
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		if (Controller && Controller->PlayerCameraManager)
		{
			const double Within = Proxy.Settings.OthersWithinCm;
			Input.WeightTarget = FVector::DistSquared(Controller->PlayerCameraManager->GetCameraLocation(), Mesh->GetComponentLocation()) < Within * Within ? 1.f : 0.f;
		}
	}
	Input.ExtraCapsules.Reset();
	Input.bRiding = SwayRiding();
	Input.bHasGround = false;
	if (Input.bCollide && Input.WeightTarget > 0.f)
	{
		GatherSwayCapsules(Input.ExtraCapsules);
		// The ground a part may lie on and not sink into: the level of the feet, which is the bottom of the body's own
		// capsule (a rider's is his mount's). A level plane; nothing is traced here.
		if (Pawn)
		{
			Input.bHasGround = true;
			Input.GroundZ = Pawn->GetActorLocation().Z - Pawn->GetSimpleCollisionHalfHeight();
		}
	}
}

FString UBSSwayAnimInstance::DescribeSway() const
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	FString Live;
	if (Profile.IsValid())
	{
		for (int32 Index = 0; Index < Profile->Chains.Num(); ++Index)
		{
			if (LiveChains & (1u << Index))
			{
				Live += (Live.IsEmpty() ? TEXT("") : TEXT(",")) + Profile->Chains[Index].Name.ToString();
			}
		}
	}
	// what the graph's trail nodes last worked with (their own eased alpha): 0 says they are off
	float TrailAlpha = 0.f;
	if (const IAnimClassInterface* Class = IAnimClassInterface::GetFromClass(GetClass()))
	{
		for (const FStructProperty* Property : Class->GetAnimNodeProperties())
		{
			if (Property && Property->Struct && Property->Struct->GetFName() == FName(TEXT("AnimNode_Trail")))
			{
				if (const FFloatProperty* Actual = FindFProperty<FFloatProperty>(Property->Struct, TEXT("ActualAlpha")))
				{
					TrailAlpha += Actual->GetPropertyValue_InContainer(Property->ContainerPtrToValuePtr<void>(this));
				}
			}
		}
	}
	return FString::Printf(TEXT("mesh=%s profile=%s chains_with_skin=%s weight=%.2f mode=%d trail_nodes=%d trail_alpha=%.2f"),
		*GetNameSafe(Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr), Profile.IsValid() ? *Profile->Name.ToString() : TEXT("none"),
		Live.IsEmpty() ? TEXT("none") : *Live, SwayWeight, FBSSwayLibrary::Mode, TrailNodes, TrailAlpha);
}
