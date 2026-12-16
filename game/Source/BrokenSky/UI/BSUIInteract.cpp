// What F does, the click that chooses it, and when the target is let go (design points of 2 Dec 2026, task fx-002).
// The choice itself is made where the reach is gathered (UBSUISubsystem::GatherReach, BSUIQuests.cpp).

#include "BSUISubsystem.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSDemonSubsystem.h"
#include "BSNpcCharacter.h"
#include "BSNpcSubsystem.h"
#include "BSQuestSubsystem.h"
#include "BSRuneSubsystem.h"
#include "BSTravelSubsystem.h"
#include "BSUIIcons.h"
#include "BSUISettings.h"
#include "BrokenSky.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "SBSHud.h"

bool UBSUISubsystem::Interact()
{
	if (Model.bTitle)
	{
		return false;
	}
	UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	// The press does what the prompt names (the judge's read of 2 Dec 2026: chosen afresh at the press, a hero who
	// turned since the prompt was last written, four times a second, got the other one of a close pair). The reach is
	// gathered again, and what the prompt named wins while it is still in reach; only when it is not, or no prompt
	// stood, is it the fresh choice.
	if (!Model.PromptText.IsEmpty())
	{
		KeepKind = ChoiceKind;
		KeepId = ChoiceId;
		KeepPoint = ChoicePoint;
	}
	GatherReach(Quests);
	KeepKind = 0;
	const int32 Kind = ChoiceKind;
	const FName Id = ChoiceId;
	const int32 Point = ChoicePoint;
	const FString Words = Model.PromptText;
	bool bDone = false;
	if (Kind == 1 && People)
	{
		ABSNpcCharacter* Npc = People->FindNpc(Id);
		bDone = Npc && People->TalkTo(Npc);
	}
	else if (Kind == 2 && Quests)
	{
		bDone = Quests->UseThing(Id, Point);
		// Used: it is no longer the thing he chose (a shard is gone, a book was read); the next press is free again.
		ChosenThing = NAME_None;
	}
	else if (Kind == 3 && Quests)
	{
		bDone = Quests->SitOnNearest();
	}
	else if (Kind == 4)
	{
		// A rune stone (runes-001): touched by his hero; online the server gives the blessing.
		UBSRuneSubsystem* Runes = UBSRuneSubsystem::Get(this);
		ACharacter* Hero = GetHero();
		if (Runes && Hero)
		{
			Runes->Touch(Hero, Id);
			bDone = true;
		}
	}
	else if (Kind == 5)
	{
		// A fast travel sign (travel-001): the big map with every destination; a click there travels.
		OpenTravelMap(Id);
		bDone = Model.TravelSign == Id;
	}
	else if (Kind == 6)
	{
		// The secret demon (demon-001): a red stone's Press, the pentagram's question marks and summoning, the way back.
		UBSDemonSubsystem* Demon = UBSDemonSubsystem::Get(this);
		ACharacter* Hero = GetHero();
		if (Demon && Hero)
		{
			Demon->Use(Hero, Id, Point);
			bDone = true;
		}
	}
	if (Settings && Settings->bDebugLog)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: the interact key: %s%s"),
			Kind == 0 ? TEXT("nothing in reach") : *FString::Printf(TEXT("%s '%s' (%s)"), Kind == 1 ? TEXT("talks to") : Kind == 2 ? TEXT("uses") : Kind == 4 ? TEXT("touches") : Kind == 5 ? TEXT("opens the map of the sign") : Kind == 6 ? TEXT("uses the demon's") : TEXT("sits on"), *Id.ToString(), *Words),
			Kind == 0 || bDone ? TEXT("") : TEXT(": it was not done"));
	}
	return Kind != 0;
}

bool UBSUISubsystem::ClickPrompt()
{
	const FBox2f Rect = Model.PromptAbsolute;
	if (Model.bTitle || Model.PromptText.IsEmpty() || Rect.Max.X <= Rect.Min.X)
	{
		return false;
	}
	const FVector2f At = GetPointerAbsolute();
	if (At.X < Rect.Min.X || At.X >= Rect.Max.X || At.Y < Rect.Min.Y || At.Y >= Rect.Max.Y)
	{
		return false;
	}
	PlaySound(TEXT("click"));
	Interact();
	return true;
}

void UBSUISubsystem::NoteWorldClick(float X, float Y, bool bPerson)
{
	bClickPending = false;
	if (Model.bTitle || bPerson)
	{
		return;   // a person under the click is the target already (and a thing chosen before is forgotten)
	}
	// A name plate under the press: the camera makes its unit the target later in this frame.
	const TSharedPtr<SBSWorldLayer> World = Root.IsValid() ? Root->GetWorldLayer() : nullptr;
	if (World.IsValid() && World->GetPressedPlate())
	{
		return;
	}
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	FName ThingId;
	int32 Point = 0;
	if (Quests && Quests->FindThingAtScreen(X, Y, ThingId, Point))
	{
		// A thing of a quest under the click: F uses it while it is in reach, and the prompt says so at once.
		ChosenThing = ThingId;
		ChosenPoint = Point;
		MarksGatheredAt = -1000.0;
		if (Settings && Settings->bDebugLog)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Interface: a left click at %.0f %.0f chose the thing %s #%d"), X, Y, *ThingId.ToString(), Point + 1);
		}
		return;
	}
	// Nobody and nothing so far. Combat hears the same click in this frame, in an order nobody promises: whether it
	// took a unit is asked in the next frame (UpdateTargetKeeping).
	bClickPending = true;
	ClickFrame = GFrameCounter;
}

void UBSUISubsystem::UpdateTargetKeeping()
{
	// Where the prompt stands, in the viewport's own pixels: combat chooses nobody by a click there (the click does
	// what the key does). The picture's absolute place less the viewport's own corner.
	if (UBSCombatSubsystem* Clicks = BoundCombat.Get())
	{
		FBox2f Box(FVector2f::ZeroVector, FVector2f::ZeroVector);
		const FBox2f Prompt = Model.PromptAbsolute;
		if (Root.IsValid() && !Model.PromptText.IsEmpty() && Prompt.Max.X > Prompt.Min.X)
		{
			const FVector2f Corner(Root->GetCachedGeometry().GetAbsolutePosition());
			Box = FBox2f(Prompt.Min - Corner, Prompt.Max - Corner);
		}
		Clicks->SetNoClickBox(Box);
	}

	// A left click on empty ground or sky clears the target, and its frame beside the player's closes.
	if (bClickPending && GFrameCounter > ClickFrame)
	{
		bClickPending = false;
		const UBSCombatSubsystem* Combat = BoundCombat.Get();
		if (!(Combat && Combat->ClickTookUnit(ClickFrame)) && (TargetActor.IsValid() || !ChosenThing.IsNone()))
		{
			if (Settings && Settings->bDebugLog)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("Interface: a left click on nobody and nothing: the target (%s) is cleared"), TargetActor.IsValid() ? *TargetActor->GetName() : TEXT("none"));
			}
			ChosenThing = NAME_None;
			SetTarget(nullptr);
			MarksGatheredAt = -1000.0;
		}
	}

	// A friendly target is let go by itself: far away, or not seen for some seconds (a house between, or farther
	// than the name plates reach). Something hostile stays: a fight keeps its target.
	AActor* Target = TargetActor.Get();
	const ACharacter* Hero = GetHero();
	if (!Target || !Hero || Target == Hero || !Settings || Model.bTitle)
	{
		TargetLostSince = -1.0;
		return;
	}
	const UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Target);
	const UBSCombatComponent* Player = BoundPlayerCombat.Get();
	if (Unit && Player && Unit->IsHostileTo(Player))
	{
		TargetLostSince = -1.0;
		return;
	}
	const double Distance = FVector::Dist(Target->GetActorLocation(), Hero->GetActorLocation());
	if (Settings->TargetLetGoDistance > 0.f && Distance > Settings->TargetLetGoDistance)
	{
		if (Settings->bDebugLog)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Interface: the target %s is %.0f m away: let go"), *Target->GetName(), Distance / 100.0);
		}
		SetTarget(nullptr);
		return;
	}
	// Out of sight is what the plates' own look at the world says. A target that has no plate at this moment (the
	// plates' budget in a crowd) is not counted as unseen: only a plate the world hides lets it go.
	bool bUnseen = false;
	for (const FBSUIPlate& Plate : Model.Plates)
	{
		if (Plate.Actor.Get() == Target)
		{
			bUnseen = Plate.bHiddenByWorld;
			break;
		}
	}
	if (!bUnseen || Settings->TargetLetGoSeconds <= 0.f)
	{
		TargetLostSince = -1.0;
	}
	else if (TargetLostSince < 0.0)
	{
		TargetLostSince = Model.Now;
	}
	else if (Model.Now - TargetLostSince > Settings->TargetLetGoSeconds)
	{
		if (Settings->bDebugLog)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Interface: the target %s was not seen for %.1f s: let go"), *Target->GetName(), Model.Now - TargetLostSince);
		}
		SetTarget(nullptr);
	}
}

// ------------------------------------------------------------------------------------------------ a test's watch

void UBSUISubsystem::WatchPlate(const FString& Name)
{
	PlateWatch = FBSUIPlateWatch();
	PlateWatch.Name = Name.Replace(TEXT("_"), TEXT(" "));
	PlateWatch.bOn = !Name.Equals(TEXT("none"), ESearchCase::IgnoreCase) && !Name.IsEmpty();
	PlateWatch.Since = Model.Now;
}

void UBSUISubsystem::UpdatePlateWatch()
{
	FBSUIPlateWatch& Watch = PlateWatch;
	const APlayerController* Controller = GetPlayerController();
	const UWorld* World = GetWorld();
	const TSharedPtr<SBSWorldLayer> Layer = Root.IsValid() ? Root->GetWorldLayer() : nullptr;
	if (!Watch.bOn || !Controller || !Controller->PlayerCameraManager || !World || !Layer.IsValid() || !Settings)
	{
		return;
	}
	++Watch.Frames;
	const FBSUIPlate* Plate = FindPlateByName(Watch.Name, false);
	const AActor* Unit = Plate ? Plate->Actor.Get() : nullptr;
	FVector2D Pixel;
	int32 SizeX = 0;
	int32 SizeY = 0;
	Controller->GetViewportSize(SizeX, SizeY);
	if (!Unit || !Controller->ProjectWorldLocationToScreen(Plate->Info.WorldLocation, Pixel, false) || Pixel.X < 0.0 || Pixel.Y < 0.0 || Pixel.X > SizeX || Pixel.Y > SizeY)
	{
		++Watch.Away;
		Watch.StateSince = Model.Now;
		return;
	}
	// The world's own answer in this frame: both the head and the chest behind something that stands still.
	const FVector Eye = Controller->PlayerCameraManager->GetCameraLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSUIPlateWatch), Settings->bNameplateSightComplex);
	Params.AddIgnoredActor(GetHero());
	Params.AddIgnoredActor(Unit);
	if (const UPrimitiveComponent* Own = Plate->Info.OwnModel.Get())
	{
		Params.AddIgnoredComponent(Own);
	}
	const FCollisionObjectQueryParams Things(ECC_WorldStatic);
	const bool bCovered = World->LineTraceTestByObjectType(Eye, Plate->Info.WorldLocation - FVector(0.0, 0.0, Settings->NameplateSightDrop), Things, Params)
		&& World->LineTraceTestByObjectType(Eye, Plate->Info.WorldLocation - FVector(0.0, 0.0, Settings->NameplateSightChestDrop), Things, Params);
	if (bCovered != Watch.bWasCovered)
	{
		Watch.bWasCovered = bCovered;
		Watch.StateSince = Model.Now;
	}
	if (Model.Now - Watch.StateSince < Watch.GraceSeconds)
	{
		return;
	}
	float Alpha = 0.f;
	int32 Why = 0;
	FBox2f Box(ForceInit);
	FBox2f Natural(ForceInit);
	const bool bShown = Layer->GetPlateShown(Unit, Alpha, Why, Box, &Natural) && Alpha > 0.05f;
	// Its icon (icons-001): due whenever the hero is near enough, whatever stands between, and always as high over the top
	// of its unit.
	const UBSUIIconSubsystem* Icons = UBSUIIconSubsystem::Get(this);
	if (Icons && !Plate->Info.Marker.IsNone() && Plate->Distance <= Settings->WorldIconShowDistance)
	{
		++Watch.MarkerDue;
		const FBSUIWorldIcon* Icon = Icons->Find(Plate->Key);
		FVector2D TopAt;
		if (Icon && Icon->bInPicture && Icon->Shown > 0.05f && Controller->ProjectWorldLocationToScreen(Icon->Top, TopAt, false))
		{
			++Watch.MarkerDrawn;
			Watch.Lifted += bShown && FMath::Abs(Natural.Max.Y - Box.Max.Y) > 0.5f ? 1 : 0;
			const float Height = static_cast<float>(TopAt.Y) / FMath::Max(Model.Scale, 0.01f) - Icon->Box().Max.Y;
			Watch.HeightMin = FMath::Min(Watch.HeightMin, Height);
			Watch.HeightMax = FMath::Max(Watch.HeightMax, Height);
		}
	}
	if (bCovered)
	{
		++Watch.Covered;
		Watch.CoveredShown += bShown ? 1 : 0;
		return;
	}
	++Watch.Clear;
	Watch.ClearMissing += bShown ? 0 : 1;
}

// ------------------------------------------------------------------------------------------------ the cursor

void UBSUISubsystem::ApplyCursor()
{
	const UBSUISettings* Look = UBSUISettings::Get();
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Viewport || !Look || Look->CursorPath.IsEmpty())
	{
		return;
	}
	// The same glove for every shape the interface asks for: it draws its own buttons and fields, so the arrow, the
	// hand over a link and the two grabbing hands are all "the pointer". The text beam and the hidden cursor of a
	// camera drag stay the system's.
	const FName Path(*Look->CursorPath);
	int32 Set = 0;
	for (const EMouseCursor::Type Shape : { EMouseCursor::Default, EMouseCursor::Hand, EMouseCursor::GrabHand, EMouseCursor::GrabHandClosed })
	{
		Set += Viewport->SetHardwareCursor(Shape, Path, Look->CursorHotSpot) ? 1 : 0;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: the cursor is %s (%d of 4 shapes set; hot spot %.3f, %.3f)%s"), *Look->CursorPath, Set, Look->CursorHotSpot.X, Look->CursorHotSpot.Y,
		Set == 4 ? TEXT("") : TEXT(": its pictures were not found under Content, the system's pointer stays"));
	// The sword over a foe, on a shape of its own (BSUIEmotes.cpp).
	ApplySwordCursor(Viewport);
}
