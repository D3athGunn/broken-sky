// The swindler's shell game (task quests-002, 6 Dec 2026, the swindler in Highcrown): the table, the cups, the ball
// and the camera of a round. See BSShellGame.h; the quests' side is BSQuestSwindle.cpp.

#include "BSShellGame.h"
#include "BrokenSky.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

static TAutoConsoleVariable<int32> CVarBSOldWayShell(TEXT("bs.OldWay.Shell"), 0,
	TEXT("1: the swindler's shell game as it was before quests-002-fix-1: the table's own wood on the cups, no outline on a cup, the line \"Click a cup\" that fades, and only the right mouse button picks. For the task's before pictures and film only."));

namespace
{
	/** The table's top is this high (SM_ShellTable: exactly 72 cm); the cups' pivot is the middle of their mouth. */
	constexpr float ShellTableTop = 72.f;
	/** The cups' row across the table: this far apart, this far towards the hero from the table's middle. */
	constexpr float ShellSlotGap = 19.f;
	constexpr float ShellSlotX = 3.f;
	/** A cup lifted: so high, so far towards the hero, tipped so far that its mouth shows him what is under it. */
	constexpr float ShellLiftUp = 14.f;
	constexpr float ShellLiftOut = 7.f;
	constexpr float ShellTipDegrees = 70.f;
	/** The cup under the pointer while the hero chooses: lifted this little. */
	constexpr float ShellHoverUp = 1.6f;
	/** The ball's radius (SM_ShellBall: 4.5 cm across, the pivot at its bottom). */
	constexpr float ShellBallRadius = 2.25f;
	/** The swindler's stool: its seat's middle behind the table (he sits 30 cm behind its middle, 42.5 cm in front of the seat). */
	constexpr float ShellStoolX = -72.5f;
	/** The swap of two cups: so long at the start of the shuffle, so long at its end (faster and faster). */
	constexpr float ShellSwapFirst = 0.36f;
	constexpr float ShellSwapLast = 0.2f;
	/** How far apart the two cups of a swap pass each other (one in front, one behind). */
	constexpr float ShellSwapArc = 7.f;
	/** Placing: the cup lifts, the ball rolls, the cup comes down, a breath. Revealing: the hero's cup lifts, then the
	 *  swindler's, and both stay up a while. */
	constexpr float ShellUp = 0.35f;
	constexpr float ShellRoll = 0.7f;
	constexpr float ShellPause = 0.25f;
	constexpr float ShellSecondCupAt = 1.3f;
	constexpr float ShellRevealSeconds = 3.f;

	float ShellEase(float T)
	{
		T = FMath::Clamp(T, 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	UStaticMeshComponent* MakePart(AActor* Owner, USceneComponent* Root, const TCHAR* Name, bool bCollides)
	{
		UStaticMeshComponent* Part = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Root);
		Part->SetCollisionEnabled(bCollides ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetMobility(EComponentMobility::Movable);
		return Part;
	}
}

ABSShellGame::ABSShellGame()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
	Table = MakePart(this, Root, TEXT("Table"), true);
	Stool = MakePart(this, Root, TEXT("Stool"), false);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Cups.Add(MakePart(this, Root, *FString::Printf(TEXT("Cup%d"), Index), false));
	}
	Ball = MakePart(this, Root, TEXT("Ball"), false);
	OutlineShell = MakePart(this, Root, TEXT("CupOutline"), false);
	OutlineShell->SetCastShadow(false);
	OutlineShell->SetVisibility(false);
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	// From the hero's side, 1.5 m from the table's middle and 1.5 m up, 16 degrees down: the cups in the lower half and the swindler,
	// seated behind them, from his hands to his head (his head is about 128 cm up and 60 cm behind the table's middle). His
	// hair is about an eighth of the picture down, under the banner at the top ("Empty!"; the judge's second look of 6 Dec
	// 2026: from 110 cm back the banner lay across his forehead).
	const FVector Eye(150.f, 0.f, 150.f);
	const FVector Look(-10.f, 0.f, 104.f);
	Camera->SetRelativeLocationAndRotation(Eye, (Look - Eye).Rotation());
	Camera->SetFieldOfView(62.f);
	Camera->bConstrainAspectRatio = false;
}

bool ABSShellGame::IsOldWay()
{
	return CVarBSOldWayShell.GetValueOnGameThread() != 0;
}

void ABSShellGame::SetCupLook(const FSoftObjectPath& Wood, FName WoodSlot, const FSoftObjectPath& Outline)
{
	CupWood = Wood.IsNull() ? nullptr : Cast<UMaterialInterface>(Wood.TryLoad());
	CupOutline = Outline.IsNull() ? nullptr : Cast<UMaterialInterface>(Outline.TryLoad());
	CupWoodSlot = WoodSlot;
	if (!Wood.IsNull() && !CupWood)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Quests: the shell game's cup wood %s cannot be loaded: the cups keep the mesh's own"), *Wood.ToString());
	}
	if (!Outline.IsNull() && !CupOutline)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Quests: the shell game's outline %s cannot be loaded: a lit cup only lifts"), *Outline.ToString());
	}
	LookIs = -1;
	ApplyLook();
}

void ABSShellGame::ApplyLook()
{
	const bool bOld = IsOldWay();
	if (LookIs != (bOld ? 1 : 0))
	{
		LookIs = bOld ? 1 : 0;
		for (UStaticMeshComponent* Part : Cups)
		{
			const int32 Slot = Part ? Part->GetMaterialIndex(CupWoodSlot) : INDEX_NONE;
			if (Slot != INDEX_NONE)
			{
				// (Null takes the override off: the mesh's own wood again.)
				Part->SetMaterial(Slot, bOld ? nullptr : CupWood.Get());
			}
			else if (Part && Part->GetStaticMesh() && CupWood && !bOld)
			{
				UE_LOG(LogBrokenSky, Warning, TEXT("Quests: the shell game's cup has no material slot '%s': it keeps its own wood"), *CupWoodSlot.ToString());
			}
		}
		OutlinedCup = INDEX_NONE;
		OutlineShell->SetVisibility(false);
		// The shell wears the outline in every one of its slots, and is drawn as a plain mesh (its faces are pushed out
		// and half of them left out by its material).
		OutlineShell->SetForceDisableNanite(true);
		for (int32 Index = 0; Index < OutlineShell->GetNumMaterials(); ++Index)
		{
			OutlineShell->SetMaterial(Index, CupOutline.Get());
		}
	}
	// The outline: on the cup that is lit while the hero chooses, and on the one he chose while the cups lift.
	const int32 Slot = bOld || !CupOutline ? INDEX_NONE : GetOutlinedSlot();
	const int32 Cup = Slot >= 0 && Slot < 3 ? CupInSlot[Slot] : INDEX_NONE;
	if (Cup != OutlinedCup)
	{
		if (Cups.IsValidIndex(Cup) && Cups[Cup])
		{
			// On the cup itself: it lifts, tips and moves with it, in the same frame.
			OutlineShell->AttachToComponent(Cups[Cup], FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			OutlineShell->SetVisibility(true);
		}
		else
		{
			OutlineShell->SetVisibility(false);
		}
		OutlinedCup = Cup;
	}
}

int32 ABSShellGame::GetOutlineShownSlot() const
{
	if (!OutlineShell || !OutlineShell->IsVisible() || !OutlineShell->GetStaticMesh() || !CupOutline || OutlineShell->GetMaterial(0) != CupOutline)
	{
		return INDEX_NONE;
	}
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		if (Cups.IsValidIndex(CupInSlot[Slot]) && OutlineShell->GetAttachParent() == Cups[CupInSlot[Slot]])
		{
			return Slot;
		}
	}
	return INDEX_NONE;
}

int32 ABSShellGame::GetOutlinedSlot() const
{
	switch (Phase)
	{
	case EBSShellPhase::Picking: return HoveredSlot;
	case EBSShellPhase::Revealing:
	case EBSShellPhase::Over: return PickedSlot;
	default: return INDEX_NONE;
	}
}

void ABSShellGame::Setup(const FSoftObjectPath& TableMesh, const FSoftObjectPath& CupMesh, const FSoftObjectPath& BallMesh, const FSoftObjectPath& StoolMesh,
	float InShuffleSeconds, int32 Seed)
{
	auto Load = [](const FSoftObjectPath& Path) { return Path.IsNull() ? nullptr : Cast<UStaticMesh>(Path.TryLoad()); };
	Table->SetStaticMesh(Load(TableMesh));
	Stool->SetStaticMesh(Load(StoolMesh));
	Stool->SetRelativeLocation(FVector(ShellStoolX, 0.f, 0.f));
	UStaticMesh* Cup = Load(CupMesh);
	for (UStaticMeshComponent* Part : Cups)
	{
		Part->SetStaticMesh(Cup);
	}
	OutlineShell->SetStaticMesh(Cup);
	Ball->SetStaticMesh(Load(BallMesh));
	ShuffleSeconds = FMath::Max(InShuffleSeconds, 0.5f);
	Random.Initialize(Seed);
	BallRest = FVector(-13.f, -14.f, ShellTableTop);
	Phase = EBSShellPhase::Idle;
	PlaceCups();
	LookIs = -1;
	ApplyLook();
}

FVector ABSShellGame::SlotLocal(int32 Slot) const
{
	// Slot 0 is the hero's left: he faces -X, so his left is +Y.
	return FVector(ShellSlotX, (1 - Slot) * ShellSlotGap, ShellTableTop);
}

void ABSShellGame::PlaceCups()
{
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		CupInSlot[Slot] = Slot;
		HoverLift[Slot] = 0.f;
		PoseCup(Slot, SlotLocal(Slot), 0.f);
	}
	Ball->SetRelativeLocationAndRotation(BallRest, FRotator::ZeroRotator);
	BallTurn = 0.f;
}

void ABSShellGame::PoseCup(int32 Cup, const FVector& Base, float Lift)
{
	if (!Cups.IsValidIndex(Cup))
	{
		return;
	}
	const float Up = ShellEase(Lift);
	// A positive pitch turns the cup's mouth (its -Z) towards +X: the hero's side.
	Cups[Cup]->SetRelativeLocationAndRotation(Base + FVector(ShellLiftOut * Up, 0.f, ShellLiftUp * Up), FRotator(ShellTipDegrees * Up, 0.f, 0.f));
}

bool ABSShellGame::StartRound()
{
	if (IsRoundRunning())
	{
		return false;
	}
	PlaceCups();
	BallSlot = Random.RandRange(0, 2);
	BallSlotAtPick = INDEX_NONE;
	PickedSlot = INDEX_NONE;
	HoveredSlot = INDEX_NONE;
	Swaps = 0;
	SetPhase(EBSShellPhase::Placing);
	return true;
}

void ABSShellGame::StopRound()
{
	SetPhase(EBSShellPhase::Idle);
	PlaceCups();
	HoveredSlot = INDEX_NONE;
	PickedSlot = INDEX_NONE;
	ApplyLook();
}

bool ABSShellGame::Pick(int32 Slot)
{
	if (Phase != EBSShellPhase::Picking || Slot < 0 || Slot > 2)
	{
		return false;
	}
	PickedSlot = Slot;
	BallSlotAtPick = BallSlot;
	// He never wins: had he found it, the ball is under another cup when they lift (a sleight of the swindler's hand).
	if (BallSlot == Slot)
	{
		BallSlot = (Slot + Random.RandRange(1, 2)) % 3;
	}
	HoveredSlot = INDEX_NONE;
	SetPhase(EBSShellPhase::Revealing);
	// (The cup he chose keeps the outline while the cups lift: which one was his stays plain.)
	ApplyLook();
	return true;
}

FVector ABSShellGame::GetCupMiddle(int32 Slot) const
{
	const int32 Cup = Slot >= 0 && Slot < 3 ? CupInSlot[Slot] : INDEX_NONE;
	return Cups.IsValidIndex(Cup) && Cups[Cup] ? Cups[Cup]->Bounds.Origin : GetActorLocation();
}

int32 ABSShellGame::SlotAtScreen(const APlayerController* Controller, float X, float Y) const
{
	if (!Controller)
	{
		return INDEX_NONE;
	}
	// The cup nearest the point on the screen, if the point is within a cup's reach of it (its middle, half way up).
	int32 Best = INDEX_NONE;
	double BestDistance = TNumericLimits<double>::Max();
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		FVector2D OnScreen;
		double Reach = 0.0;
		if (!CupOnScreen(Controller, Slot, OnScreen, Reach))
		{
			continue;
		}
		const double Distance = FVector2D::Distance(OnScreen, FVector2D(X, Y));
		if (Distance <= Reach && Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = Slot;
		}
	}
	return Best;
}

bool ABSShellGame::CupOnScreen(const APlayerController* Controller, int32 Slot, FVector2D& OutMiddle, double& OutReach) const
{
	if (!Controller || Slot < 0 || Slot > 2)
	{
		return false;
	}
	const FVector Middle = GetActorTransform().TransformPosition(SlotLocal(Slot) + FVector(0.f, 0.f, 6.f));
	const FVector Edge = GetActorTransform().TransformPosition(SlotLocal(Slot) + FVector(0.f, ShellSlotGap * 0.5f, 6.f));
	FVector2D EdgeOnScreen;
	if (!Controller->ProjectWorldLocationToScreen(Middle, OutMiddle) || !Controller->ProjectWorldLocationToScreen(Edge, EdgeOnScreen))
	{
		return false;
	}
	OutReach = FMath::Max(FVector2D::Distance(OutMiddle, EdgeOnScreen) * 1.1, 12.0);
	return true;
}

FVector ABSShellGame::GetPlayerSpot() const
{
	return GetActorTransform().TransformPosition(FVector(95.f, 0.f, 0.f));
}

float ABSShellGame::GetPlayerYaw() const
{
	return static_cast<float>(FRotator::NormalizeAxis(GetActorRotation().Yaw + 180.0));
}

void ABSShellGame::SetPhase(EBSShellPhase NewPhase)
{
	Phase = NewPhase;
	PhaseTime = 0.f;
	if (Phase == EBSShellPhase::Shuffling)
	{
		StartSwap();
	}
}

void ABSShellGame::StartSwap()
{
	Exchange.A = Random.RandRange(0, 2);
	Exchange.B = (Exchange.A + Random.RandRange(1, 2)) % 3;
	const float Along = FMath::Clamp(PhaseTime / ShuffleSeconds, 0.f, 1.f);
	Exchange.Seconds = FMath::Lerp(ShellSwapFirst, ShellSwapLast, Along) * Random.FRandRange(0.9f, 1.1f);
	SwapTime = 0.f;
}

void ABSShellGame::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ApplyLook();
	if (Phase == EBSShellPhase::Idle)
	{
		return;
	}
	PhaseTime += DeltaSeconds;
	switch (Phase)
	{
	case EBSShellPhase::Placing:
	{
		// The cup of the ball's slot lifts, the ball rolls under it from beside the row, the cup comes down.
		const int32 Cup = CupInSlot[BallSlot];
		const FVector Base = SlotLocal(BallSlot);
		const float Lift = PhaseTime < ShellUp ? PhaseTime / ShellUp
			: (PhaseTime < ShellUp + ShellRoll ? 1.f : 1.f - (PhaseTime - ShellUp - ShellRoll) / ShellUp);
		PoseCup(Cup, Base, Lift);
		const float Roll = ShellEase((PhaseTime - ShellUp) / ShellRoll);
		const FVector From = BallRest;
		const FVector To = Base;
		const FVector At = FMath::Lerp(From, To, Roll);
		const FVector Way = (To - From).GetSafeNormal();
		const float Turned = static_cast<float>(FVector::Dist(From, At) / ShellBallRadius);
		// It rolls about its middle: the mesh's pivot is at its bottom, so the turn is put back by where it moves that point.
		const FQuat Turn(FVector::CrossProduct(FVector::UpVector, Way).GetSafeNormal(), Turned);
		const FVector Middle(0.f, 0.f, ShellBallRadius);
		Ball->SetRelativeLocationAndRotation(At + Middle - Turn.RotateVector(Middle), Turn.Rotator());
		if (PhaseTime >= 2.f * ShellUp + ShellRoll + ShellPause)
		{
			PoseCup(Cup, Base, 0.f);
			Ball->SetRelativeLocationAndRotation(Base, FRotator::ZeroRotator);   // under its cup, unseen: upright again
			SetPhase(EBSShellPhase::Shuffling);
		}
		break;
	}
	case EBSShellPhase::Shuffling:
	{
		SwapTime += DeltaSeconds;
		const float U = ShellEase(SwapTime / Exchange.Seconds);
		for (int32 Slot = 0; Slot < 3; ++Slot)
		{
			FVector Base = SlotLocal(Slot);
			if (Slot == Exchange.A || Slot == Exchange.B)
			{
				const int32 Other = Slot == Exchange.A ? Exchange.B : Exchange.A;
				// One passes in front of the other (towards the hero), the other behind it.
				const float Side = Slot == Exchange.A ? 1.f : -1.f;
				Base = FMath::Lerp(SlotLocal(Slot), SlotLocal(Other), U) + FVector(Side * ShellSwapArc * FMath::Sin(PI * U), 0.f, 0.f);
			}
			PoseCup(CupInSlot[Slot], Base, 0.f);
			if (Slot == BallSlot)
			{
				Ball->SetRelativeLocation(Base);   // under its cup, unseen
			}
		}
		if (SwapTime >= Exchange.Seconds)
		{
			::Swap(CupInSlot[Exchange.A], CupInSlot[Exchange.B]);
			BallSlot = BallSlot == Exchange.A ? Exchange.B : (BallSlot == Exchange.B ? Exchange.A : BallSlot);
			++Swaps;
			for (int32 Slot = 0; Slot < 3; ++Slot)
			{
				PoseCup(CupInSlot[Slot], SlotLocal(Slot), 0.f);
			}
			Ball->SetRelativeLocation(SlotLocal(BallSlot));
			if (PhaseTime >= ShuffleSeconds)
			{
				SetPhase(EBSShellPhase::Picking);
			}
			else
			{
				StartSwap();
			}
		}
		break;
	}
	case EBSShellPhase::Picking:
	{
		// The cup under the pointer rises a little.
		for (int32 Slot = 0; Slot < 3; ++Slot)
		{
			HoverLift[Slot] = FMath::FInterpConstantTo(HoverLift[Slot], Slot == HoveredSlot ? 1.f : 0.f, DeltaSeconds, 8.f);
			const int32 Cup = CupInSlot[Slot];
			Cups[Cup]->SetRelativeLocationAndRotation(SlotLocal(Slot) + FVector(0.f, 0.f, ShellHoverUp * HoverLift[Slot]), FRotator::ZeroRotator);
		}
		break;
	}
	case EBSShellPhase::Revealing:
	{
		// The hero's cup lifts: nothing. Then the swindler lifts the one the ball is under now.
		Ball->SetRelativeLocation(SlotLocal(BallSlot));
		PoseCup(CupInSlot[PickedSlot], SlotLocal(PickedSlot), PhaseTime / ShellUp);
		if (BallSlot != PickedSlot)
		{
			PoseCup(CupInSlot[BallSlot], SlotLocal(BallSlot), (PhaseTime - ShellSecondCupAt) / ShellUp);
		}
		if (PhaseTime >= ShellRevealSeconds)
		{
			Phase = EBSShellPhase::Over;
			PhaseTime = 0.f;
		}
		break;
	}
	default:
		break;
	}
}
