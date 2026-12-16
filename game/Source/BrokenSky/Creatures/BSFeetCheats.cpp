#include "BSFeetCheats.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSActionAnimator.h"
#include "BrokenSky.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CoreDelegates.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"

namespace
{
	// The test's commands come without a line in any subsystem: they register themselves once the engine has started.
	struct FBSFeetCheatsAutoRegister
	{
		FBSFeetCheatsAutoRegister()
		{
			FCoreDelegates::GetOnPostEngineInit().AddStatic(&UBSFeetCheats::RegisterWithCheatManagers);
		}
	} GBSFeetCheatsAutoRegister;

	const TCHAR* QuarterNames[4] = { TEXT("fore-left"), TEXT("fore-right"), TEXT("hind-left"), TEXT("hind-right") };

	/** The bone that carries most of a vertex of the mesh's LOD. */
	FName VertexBone(USkeletalMeshComponent* Mesh, const FSkeletalMeshLODRenderData& LodData, const FSkinWeightVertexBuffer& Weights, int32 Vertex)
	{
		for (const FSkelMeshRenderSection& Section : LodData.RenderSections)
		{
			if (Vertex < static_cast<int32>(Section.BaseVertexIndex) || Vertex >= static_cast<int32>(Section.BaseVertexIndex + Section.NumVertices))
			{
				continue;
			}
			uint32 Best = 0;
			uint16 BestWeight = 0;
			for (uint32 Influence = 0; Influence < Weights.GetMaxBoneInfluences(); ++Influence)
			{
				const uint16 Weight = Weights.GetBoneWeight(Vertex, Influence);
				if (Weight > BestWeight)
				{
					BestWeight = Weight;
					Best = Weights.GetBoneIndex(Vertex, Influence);
				}
			}
			return Section.BoneMap.IsValidIndex(Best) ? Mesh->GetBoneName(Section.BoneMap[Best]) : NAME_None;
		}
		return NAME_None;
	}

	/** The floor under the creature's middle, and its skinned body's lowest point over it in each quarter, with the bone under each. */
	bool MeasureLow(ABSCreature* Body, float OutQuarters[4], float& OutLowest, float& OutFloor, FName OutBones[4] = nullptr, FName* OutLowestBone = nullptr)
	{
		USkeletalMeshComponent* Mesh = Body ? Body->GetMesh() : nullptr;
		UWorld* World = Body ? Body->GetWorld() : nullptr;
		FSkeletalMeshRenderData* RenderData = Mesh ? Mesh->GetSkeletalMeshRenderData() : nullptr;
		if (!Mesh || !World || !RenderData || RenderData->LODRenderData.Num() == 0)
		{
			return false;
		}
		const FVector Middle = Body->GetActorLocation();
		FCollisionQueryParams Query(TEXT("BSFeetFloor"), false, Body);
		FHitResult Hit;
		if (!World->LineTraceSingleByObjectType(Hit, Middle, Middle - FVector(0.0, 0.0, 2000.0), FCollisionObjectQueryParams(ECC_WorldStatic), Query))
		{
			return false;
		}
		OutFloor = static_cast<float>(Hit.ImpactPoint.Z);
		const int32 Lod = FMath::Clamp(Mesh->GetPredictedLODLevel(), 0, RenderData->LODRenderData.Num() - 1);
		FSkinWeightVertexBuffer* Weights = Mesh->GetSkinWeightBuffer(Lod);
		if (!Weights)
		{
			return false;
		}
		TArray<FMatrix44f> RefToLocals;
		Mesh->CacheRefToLocalMatrices(RefToLocals);
		TArray<FVector3f> Positions;
		USkinnedMeshComponent::ComputeSkinnedPositions(Mesh, Positions, RefToLocals, RenderData->LODRenderData[Lod], *Weights);
		if (Positions.Num() == 0)
		{
			return false;
		}
		const FTransform ToWorld = Mesh->GetComponentTransform();
		const FTransform Own = Body->GetActorTransform();
		for (int32 Q = 0; Q < 4; ++Q)
		{
			OutQuarters[Q] = TNumericLimits<float>::Max();
		}
		OutLowest = TNumericLimits<float>::Max();
		int32 LowVertex[4] = { 0, 0, 0, 0 };
		int32 LowestVertex = 0;
		for (int32 Vertex = 0; Vertex < Positions.Num(); ++Vertex)
		{
			const FVector At = ToWorld.TransformPosition(FVector(Positions[Vertex]));
			const FVector Local = Own.InverseTransformPosition(At);
			const int32 Q = (Local.X >= 0.0 ? 0 : 2) + (Local.Y < 0.0 ? 0 : 1);
			const float Gap = static_cast<float>(At.Z) - OutFloor;
			if (Gap < OutQuarters[Q])
			{
				OutQuarters[Q] = Gap;
				LowVertex[Q] = Vertex;
			}
			if (Gap < OutLowest)
			{
				OutLowest = Gap;
				LowestVertex = Vertex;
			}
		}
		if (OutBones)
		{
			for (int32 Q = 0; Q < 4; ++Q)
			{
				OutBones[Q] = VertexBone(Mesh, RenderData->LODRenderData[Lod], *Weights, LowVertex[Q]);
			}
		}
		if (OutLowestBone)
		{
			*OutLowestBone = VertexBone(Mesh, RenderData->LODRenderData[Lod], *Weights, LowestVertex);
		}
		return true;
	}
}

#if !BS_PUBLIC_BUILD // piece L: no test words in a public build
namespace
{
	/** One creature as this game shows it (its mesh, eased), from frame to frame. */
	struct FBSShownBody
	{
		FVector At = FVector::ZeroVector;
		bool bHas = false;
		double Walked = 0.0;
		double Dart = 0.0;
		double Back = 0.0;
		double WorstBack = 0.0;
		double Halt = 0.0;
		double WorstHalt = 0.0;
		double Snap = 0.0;
		double Speed = 0.0;
		double LongestFrame = 0.0;
		int32 Frames = 0;
		int32 WalksOnly = 0;
		float Yaw = 0.f;
		double Nearest = 1.e9;
	};

	/**
	 * BSCreatureShown <tag> <kind> <seconds> (online piece OO): how this game shows the creatures of a kind that stand 40 to
	 * 115 m from its own hero. Of each, over the time: how far it walked, the furthest it got in one frame beyond its walk, the
	 * furthest it slid backwards, the longest it stood while its speed said that it walks, its largest turn in a frame beyond a turn's
	 * speed (800 degrees a second), and in how many of 100 frames the server said that it only walks (its tier).
	 */
	void BSCreatureShown(const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		if (Args.Num() < 3 || !Player)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSCreatureShown: want <tag> <kind> <seconds>, in a game with a hero"));
			return;
		}
		const FString Tag = Args[0];
		const FName Kind(*Args[1]);
		const double Ends = World->GetTimeSeconds() + FCString::Atof(*Args[2]);
		TSharedRef<TMap<TWeakObjectPtr<const ABSCreature>, FBSShownBody>> Bodies = MakeShared<TMap<TWeakObjectPtr<const ABSCreature>, FBSShownBody>>();
		TWeakObjectPtr<UWorld> WeakWorld(World);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([=](float)
		{
			UWorld* Here = WeakWorld.Get();
			const APlayerController* Mine = Here ? Here->GetFirstPlayerController() : nullptr;
			const APawn* Hero = Mine ? Mine->GetPawn() : nullptr;
			const double Dt = Here ? Here->GetDeltaSeconds() : 0.0;
			if (!Hero || Dt <= 0.0)
			{
				return Here != nullptr && Here->GetTimeSeconds() < Ends;
			}
			for (TActorIterator<ABSCreature> It(Here); It; ++It)
			{
				const double Away = FVector::Dist2D(It->GetActorLocation(), Hero->GetActorLocation());
				if (It->GetCreatureId() != Kind)
				{
					continue;
				}
				if (Away < 4000.0 || Away > 11500.0)
				{
					if (FBSShownBody* Gone = Bodies->Find(*It))
					{
						// What it did in the ring stays; nothing is measured over the time outside.
						Gone->bHas = false;
						Gone->Back = Gone->Halt = 0.0;
					}
					continue;
				}
				FBSShownBody& Body = Bodies->FindOrAdd(*It);
				const FVector At = It->GetMesh()->GetComponentLocation();
				const float Yaw = static_cast<float>(It->GetMesh()->GetComponentRotation().Yaw);
				if (Body.bHas)
				{
					const FVector Step = (At - Body.At) * FVector(1.0, 1.0, 0.0);
					const double Along = FVector::DotProduct(Step, It->GetActorForwardVector());
					Body.Walked += Step.Size();
					// (In the frame in which it is told to stop it still walks: the speed of the frame before counts too.)
					Body.Dart = FMath::Max(Body.Dart, Step.Size() - FMath::Max(It->GetVelocity().Size2D(), Body.Speed) * Dt);
					Body.LongestFrame = FMath::Max(Body.LongestFrame, Dt);
					Body.Back = Along < -0.01 ? Body.Back - Along : Along > 0.01 ? 0.0 : Body.Back;
					Body.WorstBack = FMath::Max(Body.WorstBack, Body.Back);
					Body.Halt = It->GetVelocity().Size2D() > 50.0 && Step.Size() < 10.0 * Dt ? Body.Halt + Dt : 0.0;
					Body.WorstHalt = FMath::Max(Body.WorstHalt, Body.Halt);
					Body.Snap = FMath::Max(Body.Snap, FMath::Abs(FMath::FindDeltaAngleDegrees(Body.Yaw, Yaw)) - 800.0 * Dt);
					++Body.Frames;
					Body.WalksOnly += It->IsWalkingOnly() ? 1 : 0;
				}
				Body.At = At;
				Body.Yaw = Yaw;
				Body.Speed = It->GetVelocity().Size2D();
				Body.bHas = true;
				Body.Nearest = FMath::Min(Body.Nearest, Away);
			}
			if (Here->GetTimeSeconds() < Ends)
			{
				return true;
			}
			int32 Walkers = 0;
			for (const TPair<TWeakObjectPtr<const ABSCreature>, FBSShownBody>& Each : *Bodies)
			{
				Walkers += Each.Value.Walked > 100.0 ? 1 : 0;
				UE_LOG(LogBrokenSky, Display, TEXT("BSCreatureShown %s body=%s nearest_m=%.0f walked_cm=%.0f dart_cm=%.1f back_cm=%.1f halt_s=%.2f snap_deg=%.0f walks_only=%d longest_frame_s=%.2f"), *Tag, *GetNameSafe(Each.Key.Get()),
					Each.Value.Nearest / 100.0, Each.Value.Walked, Each.Value.Dart, Each.Value.WorstBack, Each.Value.WorstHalt, Each.Value.Snap,
					Each.Value.Frames > 0 ? 100 * Each.Value.WalksOnly / Each.Value.Frames : 0, Each.Value.LongestFrame);
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSCreatureShown %s bodies=%d walked=%d"), *Tag, Bodies->Num(), Walkers);
			return false;
		}));
	}

#if DO_ENABLE_NET_TEST
	/**
	 * BSNetGap <every seconds> <gap seconds> <for seconds> (online piece OO): this game hears nothing from its server for so long,
	 * again and again (all that comes in is thrown away): a word that is lost, and lost again, on purpose and not by luck.
	 */
	void BSNetGap(const TArray<FString>& Args, UWorld* World)
	{
		if (!World || !World->GetNetDriver() || World->GetNetMode() != NM_Client || Args.Num() < 3)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetGap: want <every seconds> <gap seconds> <for seconds>, in a game on a server"));
			return;
		}
		const double Every = FCString::Atod(*Args[0]), Gap = FCString::Atod(*Args[1]), Began = World->GetRealTimeSeconds(), Ends = Began + FCString::Atod(*Args[2]);
		TWeakObjectPtr<UWorld> Weak(World);
		const FPacketSimulationSettings Line = World->GetNetDriver()->PacketSimulationSettings;
		TSharedRef<int32> Gaps = MakeShared<int32>(0);
		TSharedRef<bool> bDeaf = MakeShared<bool>(false);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([=](float)
		{
			UNetDriver* Driver = Weak.IsValid() ? Weak->GetNetDriver() : nullptr;
			if (!Driver)
			{
				return false;
			}
			const double Now = Weak->GetRealTimeSeconds();
			const bool bWant = Now < Ends && FMath::Fmod(Now - Began, Every) < Gap;
			if (bWant != *bDeaf)
			{
				*bDeaf = bWant;
				*Gaps += bWant ? 1 : 0;
				FPacketSimulationSettings Now100 = Line;
				Now100.PktIncomingLoss = 100;
				Driver->SetPacketSimulationSettings(bWant ? Now100 : Line);
			}
			UE_CLOG(Now >= Ends, LogBrokenSky, Display, TEXT("BSNetGap: done: %d gaps of %.1f s"), *Gaps, Gap);
			return Now < Ends;
		}));
	}
	FAutoConsoleCommandWithWorldAndArgs GBSNetGap(TEXT("BSNetGap"), TEXT("BSNetGap <every seconds> <gap seconds> <for seconds>: this game hears nothing from its server in the gaps (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&BSNetGap), ECVF_Cheat);
#endif
	FAutoConsoleCommandWithWorldAndArgs GBSCreatureShown(TEXT("BSCreatureShown"), TEXT("BSCreatureShown <tag> <kind> <seconds>: how this game shows the creatures of a kind 40 to 115 m from its hero."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&BSCreatureShown), ECVF_Cheat);
}
#endif

void UBSFeetCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSFeetCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSFeetCheats>(Manager));
		}
	}));
}

ABSCreature* UBSFeetCheats::FindCreature(FName CreatureId) const
{
	const APlayerController* Controller = GetPlayerController();
	const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(this);
	if (!Controller || !Creatures)
	{
		return nullptr;
	}
	const APawn* Pawn = Controller->GetPawn();
	const FVector Origin = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
	ABSCreature* Body = Creatures->FindNearestOfKind(CreatureId, Origin, 8000.f);
	if (!Body)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSFeet %s: none within 80 m"), *CreatureId.ToString());
	}
	return Body;
}

void UBSFeetCheats::BSFeetWatch(FName CreatureId, float Distance, float Side, float Height, float Along)
{
	ABSCreature* Body = FindCreature(CreatureId);
	APlayerController* Controller = GetPlayerController();
	UWorld* World = GetWorld();
	if (!Body || !Controller || !World)
	{
		return;
	}
	Watched = Body;
	WatchDistance = Distance;
	WatchSide = Side;
	WatchHeight = Height;
	WatchAlong = Along;
	if (!Camera.IsValid())
	{
		Camera = World->SpawnActor<ACameraActor>(Body->GetActorLocation(), FRotator::ZeroRotator);
	}
	if (Camera.IsValid())
	{
		Camera->GetCameraComponent()->SetFieldOfView(55.f);
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		Controller->SetViewTarget(Camera.Get());
	}
	if (!TickHandle.IsValid())
	{
		TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBSFeetCheats::Tick));
	}
	Tick(0.f);
	UE_LOG(LogBrokenSky, Display, TEXT("BSFeetWatch %s: %.0f cm off, side %.0f, %.1f cm over its feet, %.0f cm along"), *CreatureId.ToString(), Distance, Side, Height, Along);
}

void UBSFeetCheats::BSFeetWatchOff()
{
	Watched = nullptr;
	APlayerController* Controller = GetPlayerController();
	if (Controller && Controller->GetPawn())
	{
		Controller->SetViewTarget(Controller->GetPawn());
	}
}

void UBSFeetCheats::BSFeetStance(FName CreatureId, FName Stance)
{
	ABSCreature* Body = FindCreature(CreatureId);
	IBSActionAnimator* Beast = Body ? Cast<IBSActionAnimator>(Body->GetMesh()->GetAnimInstance()) : nullptr;
	if (!Beast || !Beast->ShowStance(Stance))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSFeetStance %s: no body with a beast's animation"), *CreatureId.ToString());
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSFeetStance %s: shows %s"), *CreatureId.ToString(), *Stance.ToString());
}

void UBSFeetCheats::BSFeetLow(FName CreatureId, FName Label)
{
	ABSCreature* Body = FindCreature(CreatureId);
	float Quarters[4];
	float Lowest = 0.f;
	float Floor = 0.f;
	FName Bones[4];
	if (!Body || !MeasureLow(Body, Quarters, Lowest, Floor, Bones))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSFeetLow %s %s: not measured"), *CreatureId.ToString(), *Label.ToString());
		return;
	}
	const float CapsuleGap = static_cast<float>(Body->GetActorLocation().Z) - Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Floor;
	UE_LOG(LogBrokenSky, Display, TEXT("BSFeetLow %s %s: lowest %.1f cm; %s %.1f (%s), %s %.1f (%s), %s %.1f (%s), %s %.1f (%s); capsule bottom %.1f; mesh z %.1f; speed %.0f cm/s; stance %s"),
		*CreatureId.ToString(), *Label.ToString(), Lowest, QuarterNames[0], Quarters[0], *Bones[0].ToString(), QuarterNames[1], Quarters[1], *Bones[1].ToString(), QuarterNames[2], Quarters[2], *Bones[2].ToString(), QuarterNames[3], Quarters[3], *Bones[3].ToString(),
		CapsuleGap, Body->GetMesh()->GetRelativeLocation().Z, Body->GetVelocity().Size2D(), *Body->GetStance().ToString());
}

void UBSFeetCheats::BSFeetTrack(FName CreatureId, float Seconds)
{
	ABSCreature* Body = FindCreature(CreatureId);
	if (!Body)
	{
		return;
	}
	Tracked = Body;
	TrackLeft = Seconds;
	TrackLeast = TNumericLimits<float>::Max();
	TrackMost = -TNumericLimits<float>::Max();
	TrackFrames = 0;
	TrackLeastBone = NAME_None;
	TrackMostBone = NAME_None;
	if (!TickHandle.IsValid())
	{
		TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBSFeetCheats::Tick));
	}
}

bool UBSFeetCheats::Tick(float DeltaSeconds)
{
	if (ABSCreature* Body = Watched.Get())
	{
		if (Camera.IsValid())
		{
			const float Yaw = static_cast<float>(Body->GetActorRotation().Yaw);
			const FVector Forward = FRotator(0.f, Yaw, 0.f).Vector();
			const float Feet = static_cast<float>(Body->GetActorLocation().Z) - Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			FVector Aim = Body->GetActorLocation() + Forward * WatchAlong;
			Aim.Z = Feet + WatchHeight;
			const FRotator Look(0.f, Yaw + WatchSide, 0.f);
			Camera->SetActorLocationAndRotation(Aim - Look.Vector() * WatchDistance, Look);
		}
	}
	if (ABSCreature* Body = Tracked.Get())
	{
		float Quarters[4];
		float Lowest = 0.f;
		float Floor = 0.f;
		FName LowestBone;
		if (MeasureLow(Body, Quarters, Lowest, Floor, nullptr, &LowestBone) && Body->GetVelocity().Size2D() > 10.0)
		{
			if (Lowest < TrackLeast)
			{
				TrackLeastBone = LowestBone;
			}
			if (Lowest > TrackMost)
			{
				TrackMostBone = LowestBone;
			}
			TrackLeast = FMath::Min(TrackLeast, Lowest);
			TrackMost = FMath::Max(TrackMost, Lowest);
			++TrackFrames;
		}
		TrackLeft -= DeltaSeconds;
		if (TrackLeft <= 0.f)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSFeetTrack %s: %d moving frames, lowest point from %.1f (%s) to %.1f (%s) cm over the floor"),
				*Body->GetCreatureId().ToString(), TrackFrames, TrackFrames > 0 ? TrackLeast : 0.f, *TrackLeastBone.ToString(), TrackFrames > 0 ? TrackMost : 0.f, *TrackMostBone.ToString());
			Tracked = nullptr;
		}
	}
	return true;
}

void UBSFeetCheats::BeginDestroy()
{
	if (TickHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		TickHandle.Reset();
	}
	Super::BeginDestroy();
}
