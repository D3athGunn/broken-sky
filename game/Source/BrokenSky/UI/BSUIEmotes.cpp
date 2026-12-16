// The interface's side of emotes (design points 6 and 7, 3 Dec 2026): the emote wheel on X, the one way the chat's
// /dance and the wheel make the hero emote (his BSEmoteComponent), and the cursor that turns into a sword over a foe.

#include "BSUIEmotes.h"
#include "BSUISubsystem.h"
#include "BSUIProjector.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSEmoteComponent.h"
#include "BSEmoteSettings.h"
#include "BSPlayerKeys.h"
#include "BSText.h"
#include "BSUIEmoteCheats.h"
#include "BSUISettings.h"
#include "BrokenSky.h"
#include "SBSHud.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Paths.h"
#include "BSKeyMap.h"

namespace
{
	UBSEmoteComponent* EmoteOf(const ACharacter* Hero)
	{
		return Hero ? Hero->FindComponentByClass<UBSEmoteComponent>() : nullptr;
	}

	const FName CursorSword(TEXT("sword"));
	const FName CursorGauntlet(TEXT("gauntlet"));
}

// ---------------------------------------------------------------------------------------------- the wheel's emotes

FString UBSUISubsystem::EmoteDisplayName(FName Id)
{
	// The sector's word, in the player's language where it is drawn.
	static const TMap<FName, FString> Names = {
		{ FName(TEXT("dance")), FString(BSLOC("Dance")) },
		{ FName(TEXT("wave")), FString(BSLOC("Wave")) },
		{ FName(TEXT("cheer")), FString(BSLOC("Cheer")) },
		{ FName(TEXT("sit")), FString(BSLOC("Sit")) },
		{ FName(TEXT("bow")), FString(BSLOC("Bow")) },
		{ FName(TEXT("laugh")), FString(BSLOC("Laugh")) },
		{ FName(TEXT("clap")), FString(BSLOC("Clap")) },
		{ FName(TEXT("salute")), FString(BSLOC("Salute")) },
		{ FName(TEXT("point")), FString(BSLOC("Point")) },
		{ FName(TEXT("shrug")), FString(BSLOC("Shrug")) },
		{ FName(TEXT("thank")), FString(BSLOC("Thank")) },
		{ FName(TEXT("yawn")), FString(BSLOC("Yawn")) },
		{ FName(TEXT("toast")), FString(BSLOC("Toast")) },
		{ FName(TEXT("whistle")), FString(BSLOC("Whistle")) },
		{ FName(TEXT("wish")), FString(BSLOC("Wish")) },
		{ FName(TEXT("look")), FString(BSLOC("Look")) },
	};
	// None for an emote this list has no word for: the wheel leaves it off rather than show its id untranslated.
	const FString* Found = Names.Find(Id);
	return Found ? *Found : FString();
}

void UBSUISubsystem::BuildEmoteWheel()
{
	EmoteWheel.Entries.Reset();
	TArray<FString> Shown;
	TArray<FString> Left;
	for (const FName Id : UBSUISettings::Get()->EmoteWheel)
	{
		if (!UBSEmoteComponent::FindSpec(Id))
		{
			Left.Add(Id.ToString());
			continue;
		}
		if (EmoteWheel.Entries.ContainsByPredicate([Id](const FBSEmoteWheelEntry& Each) { return Each.Id == Id; }))
		{
			continue;
		}
		FBSEmoteWheelEntry Entry;
		Entry.Id = Id;
		Entry.Name = EmoteDisplayName(Id);
		if (Entry.Name.IsEmpty())
		{
			Left.Add(Id.ToString() + TEXT(" (no word for it in EmoteDisplayName)"));
			continue;
		}
		EmoteWheel.Entries.Add(MoveTemp(Entry));
		Shown.Add(Id.ToString());
	}
	EmoteWheel.bBuilt = true;
	UE_LOG(LogBrokenSky, Display, TEXT("Emote wheel: %d emotes, clockwise from the top: %s"), EmoteWheel.Entries.Num(), *FString::Join(Shown, TEXT(", ")));
	for (const FString& Id : Left)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Emote wheel: %s is left off: lines.json has no such emote, hero_clips.json no clip for it, or it has no word"), *Id);
	}
}

// ---------------------------------------------------------------------------------------------- open, point, choose

void UBSUISubsystem::OnKeyEmoteWheel()
{
	OpenEmoteWheel();
}

void UBSUISubsystem::OnKeyEmoteWheelUp()
{
	if (!EmoteWheel.bOpen)
	{
		return;
	}
	const int32 Hover = GetEmoteWheelHover();
	if (Hover != INDEX_NONE)
	{
		ChooseEmoteWheelSector(Hover, TEXT("release"));
		return;
	}
	++EmoteWheel.ClosedEmpty;
	CloseEmoteWheel(TEXT("X was let go over no emote"));
}

bool UBSUISubsystem::OpenEmoteWheel()
{
	if (EmoteWheel.bOpen)
	{
		return true;
	}
	// Not over the title, the map, the menu or a spyglass, and not while words are typed (the chat, a name's field).
	if (!Root.IsValid() || Model.bTitle || Model.bMapOpen || Model.bMenuOpen || Model.bSettingsOpen || Model.bSpyglass)
	{
		return false;
	}
	if (Root->GetChat().IsValid() && Root->GetChat()->IsInputOpen())
	{
		return false;
	}
	if (FSlateApplication::IsInitialized())
	{
		const TSharedPtr<SWidget> Focus = FSlateApplication::Get().GetKeyboardFocusedWidget();
		static const FName EditableText(TEXT("SEditableText"));
		static const FName MultiLineText(TEXT("SMultiLineEditableText"));
		if (Focus.IsValid() && (Focus->GetType() == EditableText || Focus->GetType() == MultiLineText))
		{
			return false;
		}
	}
	if (!EmoteOf(GetHero()))
	{
		return false;
	}
	if (!EmoteWheel.bBuilt)
	{
		BuildEmoteWheel();
	}
	if (EmoteWheel.Entries.Num() == 0)
	{
		return false;
	}
	// The pointer is free while the wheel is open: the camera lets go of the mouse, and the pointer starts in the middle.
	APlayerController* Controller = GetPlayerController();
	if (IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(Controller))
	{
		Keys->CancelCameraHold();
	}
	if (Controller && UBSUISettings::Get()->bEmoteWheelCentresPointer && !bPointerOverride)
	{
		const FVector2f Middle = Model.ViewportSize * 0.5f;
		Controller->SetMouseLocation(FMath::RoundToInt(Middle.X), FMath::RoundToInt(Middle.Y));
	}
	EmoteWheel.bOpen = true;
	EmoteWheel.OpenedAt = Model.Now;
	UE_LOG(LogBrokenSky, Display, TEXT("Emote wheel: open (%d emotes)"), EmoteWheel.Entries.Num());
	return true;
}

void UBSUISubsystem::CloseEmoteWheel(const TCHAR* Why)
{
	if (!EmoteWheel.bOpen)
	{
		return;
	}
	EmoteWheel.bOpen = false;
	UE_LOG(LogBrokenSky, Display, TEXT("Emote wheel: closed (%s)"), Why);
}

void UBSUISubsystem::GetEmoteWheelRadii(float& OutInner, float& OutOuter) const
{
	const UBSUISettings* Look = UBSUISettings::Get();
	OutOuter = Look->EmoteWheelOuterRadius;
	const float Room = Look->EmoteWheelRoomShare * FMath::Min(Model.DesignSize.X, Model.DesignSize.Y);
	if (Room > 0.f)
	{
		OutOuter = FMath::Min(OutOuter, Room);
	}
	OutInner = FMath::Min(Look->EmoteWheelInnerRadius, OutOuter * 0.6f);
}

FVector2f UBSUISubsystem::GetEmoteWheelCentreAbsolute() const
{
	const FVector2f Middle = Model.ViewportSize * 0.5f;
	return Root.IsValid() ? Root->PictureToAbsolute(Middle) : Middle;
}

int32 UBSUISubsystem::GetEmoteWheelHover() const
{
	if (!EmoteWheel.bOpen)
	{
		return INDEX_NONE;
	}
	float Inner = 0.f;
	float Outer = 0.f;
	GetEmoteWheelRadii(Inner, Outer);
	const FVector2f FromCentre = (GetPointerAbsolute() - GetEmoteWheelCentreAbsolute()) / FMath::Max(Model.Scale, 0.01f);
	return FBSEmoteWheel::SectorAt(FromCentre, Inner, Outer, EmoteWheel.Entries.Num());
}

bool UBSUISubsystem::GetEmoteWheelSectorAbsolute(FName Id, FVector2f& OutAbsolute) const
{
	if (!EmoteWheel.bBuilt)
	{
		const_cast<UBSUISubsystem*>(this)->BuildEmoteWheel();
	}
	const int32 Index = EmoteWheel.Entries.IndexOfByPredicate([Id](const FBSEmoteWheelEntry& Each) { return Each.Id == Id; });
	if (Index == INDEX_NONE)
	{
		return false;
	}
	float Inner = 0.f;
	float Outer = 0.f;
	GetEmoteWheelRadii(Inner, Outer);
	const float Width = 2.f * PI / static_cast<float>(EmoteWheel.Entries.Num());
	const FVector2f Way = FBSEmoteWheel::SectorDirection(static_cast<float>(Index) * Width);
	OutAbsolute = GetEmoteWheelCentreAbsolute() + Way * ((Inner + Outer) * 0.5f * FMath::Max(Model.Scale, 0.01f));
	return true;
}

void UBSUISubsystem::ChooseEmoteWheelSector(int32 Index, const TCHAR* How)
{
	if (!EmoteWheel.Entries.IsValidIndex(Index))
	{
		CloseEmoteWheel(TEXT("no such sector"));
		return;
	}
	const FName Id = EmoteWheel.Entries[Index].Id;
	CloseEmoteWheel(*FString::Printf(TEXT("%s chose %s"), How, *Id.ToString()));
	EmoteWheel.LastChosen = Id;
	EmoteWheel.LastHow = How;
	PlayPlayerEmote(Id);
}

// ---------------------------------------------------------------------------------------------- the hero emotes

bool UBSUISubsystem::PlayPlayerEmote(FName Id)
{
	// The chat's own way (RunEmote): the hero plays it, then "You dance." and the AI players' answer.
	if (const FEmote* Emote = Emotes.Find(Id.ToString().ToLower()))
	{
		return RunEmote(*Emote, Id);
	}
	return RequestPlayerEmote(Id);
}

bool UBSUISubsystem::RequestPlayerEmote(FName Id)
{
	UBSEmoteComponent* Emote = EmoteOf(GetHero());
	if (!Emote)
	{
		return true;   // no hero to show it (a test's empty level): the chat's line alone, as before
	}
	return Emote->RequestEmote(Id) == EBSEmoteRefusal::None;
}

void UBSUISubsystem::UpdateEmotes()
{
	UBSUIEmoteCheats::RegisterWithCheatManagers();
	ACharacter* Hero = GetHero();
	UBSEmoteComponent* Emote = EmoteOf(Hero);

	// A refused emote says why in red, once (single player at once; online when the server's answer comes).
	if (Emote != EmoteWheel.SeenComponent.Get())
	{
		EmoteWheel.SeenComponent = Emote;
		EmoteWheel.SeenRefusals = Emote ? Emote->GetRefusalCount() : 0;
	}
	else if (Emote && Emote->GetRefusalCount() != EmoteWheel.SeenRefusals)
	{
		EmoteWheel.SeenRefusals = Emote->GetRefusalCount();
		const FString Line = UBSEmoteComponent::RefusalText(Emote->GetLastRefusal());
		if (!Line.IsEmpty())
		{
			ShowError(Line);
		}
	}

	// The wheel shuts where it may not be open, and when X is up although its release never came (the window lost
	// the keyboard while it was held).
	if (EmoteWheel.bOpen)
	{
		const APlayerController* Controller = GetPlayerController();
		const TCHAR* Why = nullptr;
		if (!Hero || !Root.IsValid())
		{
			Why = TEXT("no hero");
		}
		else if (Model.bTitle || Model.bMapOpen || Model.bMenuOpen || Model.bSettingsOpen || Model.bSpyglass)
		{
			Why = TEXT("a page over the picture");
		}
		else if (Root->GetChat().IsValid() && Root->GetChat()->IsInputOpen())
		{
			Why = TEXT("the chat's line opened");
		}
		else if (Controller && Model.Now - EmoteWheel.OpenedAt > UBSEmoteSettings::Get()->WheelReleaseGraceSeconds && !UBSKeyMap::IsKeyDown(Controller, EBSKey::EmoteWheel))
		{
			Why = TEXT("the emote wheel's key is up");
		}
		if (Why)
		{
			++EmoteWheel.ClosedEmpty;
			CloseEmoteWheel(Why);
		}
	}
	UpdateCursor();
}

// ---------------------------------------------------------------------------------------------- the cursor

void UBSUISubsystem::ApplySwordCursor(UGameViewportClient* Viewport)
{
	const UBSUISettings* Look = UBSUISettings::Get();
	CursorLook.bSwordChecked = true;
	CursorLook.bSwordReady = false;
	if (!Viewport || Look->SwordCursorPath.IsEmpty())
	{
		return;
	}
	const FString File = FPaths::Combine(FPaths::ProjectContentDir(), Look->SwordCursorPath + TEXT(".png"));
	if (!FPaths::FileExists(File))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Interface: the sword cursor's pictures are not there (%s): the gauntlet stays over foes too"), *File);
		return;
	}
	// Its own shape, which nothing else of the game asks for: the controller's cursor picks the sword or the gauntlet.
	CursorLook.bSwordReady = Viewport->SetHardwareCursor(EMouseCursor::Crosshairs, FName(*Look->SwordCursorPath), Look->SwordCursorHotSpot);
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: the sword cursor is %s (hot spot %.3f, %.3f)%s"), *Look->SwordCursorPath, Look->SwordCursorHotSpot.X, Look->SwordCursorHotSpot.Y,
		CursorLook.bSwordReady ? TEXT("") : TEXT(": the engine could not make a cursor of it, the gauntlet stays over foes too"));
}

bool UBSUISubsystem::IsFoeUnderPointer(FString& OutWhy) const
{
	const UWorld* World = GetWorld();
	const APlayerController* Controller = GetPlayerController();
	const UBSCombatSubsystem* Combat = BoundCombat.Get();
	const UBSCombatComponent* Player = BoundPlayerCombat.Get();
	if (!World || !Controller || !Combat || !Player || !Root.IsValid())
	{
		OutWhy = TEXT("no combat here");
		return false;
	}
	const FVector2f Pixel = Root->AbsoluteToPicture(GetPointerAbsolute());
	if (Pixel.X < 0.f || Pixel.Y < 0.f || Pixel.X > Model.ViewportSize.X || Pixel.Y > Model.ViewportSize.Y)
	{
		OutWhy = TEXT("the pointer is off the picture");
		return false;
	}
	// Asked at most ten times a second while the pointer stands on one pixel (the units move slower than that matters).
	if (Model.Now - FoeAskedAt >= 0.f && Model.Now - FoeAskedAt < 0.1 && FVector2f::DistSquared(Pixel, FoeAskedPixel) < 1.f)
	{
		OutWhy = FoeWhyLast;
		return bFoeLast;
	}
	FoeAskedAt = Model.Now;
	FoeAskedPixel = Pixel;
	const bool bFoe = IsFoeAt(Pixel, Controller, Combat, Player, OutWhy);
	bFoeLast = bFoe;
	FoeWhyLast = OutWhy;
	return bFoe;
}

bool UBSUISubsystem::IsFoeAt(const FVector2f& Pixel, const APlayerController* Controller, const UBSCombatSubsystem* Combat, const UBSCombatComponent* Player, FString& OutWhy) const
{
	const UWorld* World = GetWorld();
	const UBSUISettings* Look = UBSUISettings::Get();

	// The click's own test (BSCombatSubsystem::SelectAtScreen), choosing nobody: the first unit the pointer's ray meets,
	// the hero's own body aside; else the nearest unit's middle within the near miss on the screen.
	const UBSCombatComponent* Found = nullptr;
	FVector Origin;
	FVector Direction;
	if (Controller->DeprojectScreenPositionToWorld(Pixel.X, Pixel.Y, Origin, Direction))
	{
		TArray<FHitResult> Hits;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(BSUICursor), false, Player->GetOwner());
		World->LineTraceMultiByObjectType(Hits, Origin, Origin + Direction * Look->CursorHoverRange, FCollisionObjectQueryParams(ECC_Pawn), Params);
		Hits.Sort([](const FHitResult& A, const FHitResult& B) { return A.Distance < B.Distance; });
		for (const FHitResult& Hit : Hits)
		{
			const UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Hit.GetActor());
			if (Unit && Unit != Player)
			{
				Found = Unit;
				break;
			}
		}
	}
	if (!Found && Look->CursorNearMiss > 0.f)
	{
		TArray<UBSCombatComponent*> CombatUnits;
		Combat->GetUnits(CombatUnits);
		double Best = FMath::Square(static_cast<double>(Look->CursorNearMiss));
		// Only units within the pointer's reach of the camera, as the ray's (CursorHoverRange).
		const FVector Eye = Controller->PlayerCameraManager ? Controller->PlayerCameraManager->GetCameraLocation() : Player->GetUnitLocation();
		const double Reach = FMath::Square(static_cast<double>(Look->CursorHoverRange));
		const FBSUIProjector Project(Controller);
		for (const UBSCombatComponent* Unit : CombatUnits)
		{
			FVector2D At;
			if (Unit && Unit != Player && FVector::DistSquared(Unit->GetUnitLocation(), Eye) <= Reach && Project.ToScreen(Unit->GetUnitLocation(), At))
			{
				const double Distance = FVector2D::DistSquared(At, FVector2D(Pixel.X, Pixel.Y));
				if (Distance < Best)
				{
					Best = Distance;
					Found = Unit;
				}
			}
		}
	}
	if (!Found)
	{
		OutWhy = TEXT("no unit under it");
		return false;
	}
	if (Found->IsDead())
	{
		OutWhy = FString::Printf(TEXT("%s is dead"), *Found->GetUnitName());
		return false;
	}
	if (!Player->IsHostileTo(Found))
	{
		OutWhy = FString::Printf(TEXT("%s is no foe"), *Found->GetUnitName());
		return false;
	}
	OutWhy = FString::Printf(TEXT("%s is a foe"), *Found->GetUnitName());
	return true;
}

void UBSUISubsystem::UpdateCursor()
{
	APlayerController* Controller = GetPlayerController();
	if (!Controller || !Root.IsValid())
	{
		return;
	}
	// While a button holds the camera the pointer is hidden: the cursor stays as it was until the hand lets go.
	if (!EmoteWheel.bOpen && (Controller->IsInputKeyDown(EKeys::LeftMouseButton) || Controller->IsInputKeyDown(EKeys::RightMouseButton)) && !bPointerOverride)
	{
		return;
	}
	FName Wanted = CursorGauntlet;
	FString Why;
	FName OverPart;
	if (EmoteWheel.bOpen)
	{
		Why = TEXT("the emote wheel is open");
	}
	else if (Model.bTitle)
	{
		Why = TEXT("the title");
	}
	else if (Root->IsPointerOverHud(GetPointerAbsolute(), OverPart))
	{
		Why = FString::Printf(TEXT("over the interface (%s)"), *OverPart.ToString());
	}
	else if (IsFoeUnderPointer(Why))
	{
		Wanted = CursorSword;
	}
	const bool bSword = Wanted == CursorSword && CursorLook.bSwordReady;
	const EMouseCursor::Type Shape = bSword ? EMouseCursor::Crosshairs : EMouseCursor::Default;
	if (Controller->CurrentMouseCursor != Shape)
	{
		Controller->CurrentMouseCursor = Shape;
		// At once, under the pointer's tip: Slate asks the viewport for its cursor again now, not on the next move.
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().QueryCursor();
		}
	}
	const FName Shown = bSword ? CursorSword : CursorGauntlet;
	if (Shown != CursorLook.Shown)
	{
		++CursorLook.Changes;
		if (UBSUISettings::Get()->bDebugLog)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Cursor: %s (%s)"), *Shown.ToString(), *Why);
		}
	}
	CursorLook.Shown = Shown;
	CursorLook.Wanted = Wanted;
	CursorLook.Why = MoveTemp(Why);
}
