#include "BSFigures.h"

#include "BrokenSky.h"
#include "Components/MeshComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"

static TAutoConsoleVariable<int32> CVarBSLightFigures(
	TEXT("bs.Light.Figures"),
	1,
	TEXT("1: every pawn's meshes are drawn into the custom depth with the figures' stencil value, so that the shade lift gives people, heroes, creatures and mounts a shade of their own (BSFigures.h). 0: the mark is taken off again."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarBSLightFiguresSlowLook(
	TEXT("bs.Light.Figures.SlowLook"),
	1,
	TEXT("1: every half second one look goes through every pawn and every marked mesh (gear put on since, a weapon let go of). 0: none, so that a test sees what the look after a spawn does alone."),
	ECVF_Default);

const FName UBSFigureSubsystem::NoFigureTag(TEXT("BSNoFigure"));

UBSFigureSubsystem* UBSFigureSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UBSFigureSubsystem>() : nullptr;
}

bool UBSFigureSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// Nothing is drawn on a dedicated server.
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

bool UBSFigureSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBSFigureSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &UBSFigureSubsystem::OnActorSpawned));
	InWorld.GetTimerManager().SetTimer(LookTimer, FTimerDelegate::CreateUObject(this, &UBSFigureSubsystem::SlowLook), CheckSeconds, true);
	Look();
}

void UBSFigureSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(SpawnedHandle);
		World->GetTimerManager().ClearTimer(LookTimer);
		World->GetTimerManager().ClearTimer(NewTimer);
	}
	SpawnedHandle.Reset();
	NewPawns.Reset();
	// What this subsystem wrote goes with it: an actor that lives on into the next world (a seamless travel) has its
	// own values again there, and that world's subsystem marks it anew. Only the values are put back here, nothing is
	// asked of the renderer while the world is taken down: the next look's mark does that for a mesh that lives on.
	for (const TPair<TWeakObjectPtr<UMeshComponent>, int32>& Entry : Marked)
	{
		UMeshComponent* Mesh = Entry.Key.Get();
		if (Mesh && Mesh->bRenderCustomDepth && Mesh->CustomDepthStencilValue == Stencil)
		{
			Mesh->bRenderCustomDepth = false;
			Mesh->CustomDepthStencilValue = Entry.Value;
		}
	}
	Marked.Reset();
	Super::Deinitialize();
}

bool UBSFigureSubsystem::Wanted()
{
	return CVarBSLightFigures.GetValueOnGameThread() != 0;
}

bool UBSFigureSubsystem::SlowLookWanted()
{
	return CVarBSLightFiguresSlowLook.GetValueOnGameThread() != 0;
}

bool UBSFigureSubsystem::IsFigureMesh(const UMeshComponent* Mesh)
{
	// Skinned bodies and gear, and static pieces fixed to them. A name plate is a widget component: also a mesh
	// component, and never a figure. A mesh that keeps a place of its own in the world does not move with its pawn (a
	// creature's aim line): no part of the figure. Neither is one whose owner says so with the tag, nor one that its
	// actor still owns and no longer carries (a weapon let go of as a component: off the actor's root).
	if (!Mesh || !(Mesh->IsA<USkinnedMeshComponent>() || Mesh->IsA<UStaticMeshComponent>())
		|| Mesh->IsUsingAbsoluteLocation() || Mesh->ComponentHasTag(NoFigureTag))
	{
		return false;
	}
	const AActor* Owner = Mesh->GetOwner();
	const USceneComponent* Root = Owner ? Owner->GetRootComponent() : nullptr;
	return !Root || Mesh == Root || Mesh->IsAttachedTo(Root);
}

void UBSFigureSubsystem::Gather(const AActor* Pawn, TArray<UMeshComponent*>& Out)
{
	// The pawn and what is attached to it, each actor once, AttachDepth steps down. A pawn attached to a pawn (a rider
	// on a creature) is a figure of its own and is looked at as one, so its meshes are not taken here.
	TArray<const AActor*, TInlineAllocator<8>> Actors;
	TArray<int32, TInlineAllocator<8>> Steps;
	Actors.Add(Pawn);
	Steps.Add(0);
	TArray<AActor*> Attached;
	for (int32 Index = 0; Index < Actors.Num(); ++Index)
	{
		const AActor* Actor = Actors[Index];
		const int32 Step = Steps[Index];
		if (!IsValid(Actor))
		{
			continue;
		}
		for (UActorComponent* Component : Actor->GetComponents())
		{
			UMeshComponent* Mesh = Cast<UMeshComponent>(Component);
			if (IsFigureMesh(Mesh))
			{
				Out.Add(Mesh);
			}
		}
		if (Step >= AttachDepth)
		{
			continue;
		}
		Attached.Reset();
		Actor->GetAttachedActors(Attached, true, false);
		for (const AActor* Child : Attached)
		{
			if (Child && !Child->IsA<APawn>() && !Actors.Contains(Child))
			{
				Actors.Add(Child);
				Steps.Add(Step + 1);
			}
		}
	}
}

bool UBSFigureSubsystem::BelongsToPawn(const UMeshComponent* Mesh)
{
	const AActor* Actor = Mesh ? Mesh->GetOwner() : nullptr;
	for (int32 Step = 0; Actor && Step <= AttachDepth; ++Step)
	{
		if (Actor->IsA<APawn>())
		{
			return true;
		}
		Actor = Actor->GetAttachParentActor();
	}
	return false;
}

int32 UBSFigureSubsystem::MarkPawn(APawn* Pawn)
{
	if (!IsValid(Pawn))
	{
		return 0;
	}
	TArray<UMeshComponent*> Meshes;
	Gather(Pawn, Meshes);
	int32 Changed = 0;
	for (UMeshComponent* Mesh : Meshes)
	{
		// Ours already, or somebody else's: a mesh that is drawn into the custom depth without this subsystem having
		// asked for it, or whose stencil write mask somebody has set, is left alone whatever its value (their outline
		// stays theirs when the mark is switched off). Only what is written here is in the list.
		if (Mesh->bRenderCustomDepth || Mesh->CustomDepthStencilWriteMask != ERendererStencilMask::ERSM_Default)
		{
			continue;
		}
		Marked.Add(Mesh, Mesh->CustomDepthStencilValue);
		Mesh->SetCustomDepthStencilValue(Stencil);
		Mesh->SetRenderCustomDepth(true);
		++Changed;
	}
	return Changed;
}

bool UBSFigureSubsystem::Unmark(UMeshComponent* Mesh, int32 ValueBefore)
{
	// Only while it still carries this very mark: a value somebody has set since is theirs, and so is the drawing.
	if (!Mesh || !Mesh->bRenderCustomDepth || Mesh->CustomDepthStencilValue != Stencil)
	{
		return false;
	}
	Mesh->SetRenderCustomDepth(false);
	Mesh->SetCustomDepthStencilValue(ValueBefore);
	return true;
}

void UBSFigureSubsystem::OnActorSpawned(AActor* Actor)
{
	// Only a pawn asks for a look: a fight spawns many other actors (darts, effects), and they are no reason to go
	// through anything. A pawn's meshes may not all be there yet: it is marked in the next frame, and what comes later
	// still (gear, a body built late) is taken by the slow look.
	APawn* Pawn = Cast<APawn>(Actor);
	UWorld* World = GetWorld();
	if (!Pawn || !World)
	{
		return;
	}
	NewPawns.Add(Pawn);
	if (!NewTimer.IsValid())
	{
		NewTimer = World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &UBSFigureSubsystem::LookAtNew));
	}
}

void UBSFigureSubsystem::LookAtNew()
{
	NewTimer.Invalidate();
	if (Wanted())
	{
		for (const TWeakObjectPtr<APawn>& Pawn : NewPawns)
		{
			MarkedWhenNew += MarkPawn(Pawn.Get());
		}
	}
	NewPawns.Reset();
}

void UBSFigureSubsystem::SlowLook()
{
	// With the slow look switched off (a test), the mark is still taken off and put on when its own switch changes.
	if (SlowLookWanted() || Wanted() != bWasWanted)
	{
		Look();
	}
}

int32 UBSFigureSubsystem::Look()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}
	const bool bWanted = Wanted();
	int32 Changed = 0;
	// What this subsystem marked: a mesh that is gone leaves the list; one that no longer belongs to a figure (a weapon
	// let go of, a piece taken off and kept) loses the mark; with the mark switched off all of them do.
	for (auto It = Marked.CreateIterator(); It; ++It)
	{
		UMeshComponent* Mesh = It.Key().Get();
		if (!Mesh)
		{
			It.RemoveCurrent();
			continue;
		}
		if (!bWanted || !IsFigureMesh(Mesh) || !BelongsToPawn(Mesh))
		{
			Changed += Unmark(Mesh, It.Value()) ? 1 : 0;
			It.RemoveCurrent();
		}
	}
	if (bWanted)
	{
		for (TActorIterator<APawn> It(World); It; ++It)
		{
			Changed += MarkPawn(*It);
		}
	}
	bWasWanted = bWanted;
	return Changed;
}

void UBSFigureSubsystem::Count(int32& OutPawns, int32& OutMarked, int32& OutUnmarked, int32& OutOthers) const
{
	OutPawns = OutMarked = OutUnmarked = OutOthers = 0;
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	TArray<UMeshComponent*> Meshes;
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		++OutPawns;
		Meshes.Reset();
		Gather(*It, Meshes);
		for (const UMeshComponent* Mesh : Meshes)
		{
			if (!Mesh->IsRegistered() || !Mesh->IsVisible())
			{
				continue;
			}
			if (!Mesh->bRenderCustomDepth)
			{
				// (One whose write mask somebody set is counted here too: it cannot be marked, and a test should say so.)
				++OutUnmarked;
			}
			else if (Mesh->CustomDepthStencilValue >= Stencil && Mesh->CustomDepthStencilWriteMask == ERendererStencilMask::ERSM_Default)
			{
				++OutMarked;
			}
			else
			{
				++OutOthers;
			}
		}
	}
}

FString UBSFigureSubsystem::Describe() const
{
	int32 Pawns, MarkedNow, Unmarked, Others;
	Count(Pawns, MarkedNow, Unmarked, Others);
	return FString::Printf(TEXT("the mark is %s (bs.Light.Figures), the slow look %s; %d pawns; %d of their meshes carry a figure's stencil value (%d or more), %d do not, %d are left to another's value under it; %d meshes were marked in the frame after their pawn was spawned; %d meshes are in this subsystem's list"),
		Wanted() ? TEXT("on") : TEXT("off"), SlowLookWanted() ? TEXT("on") : TEXT("off"), Pawns, MarkedNow, Stencil, Unmarked, Others, MarkedWhenNew, Marked.Num());
}
