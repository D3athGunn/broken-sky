#include "BSUIEmoteCheats.h"
#include "BSActionAnimator.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSEmoteComponent.h"
#include "BSEmoteSettings.h"
#include "BSPlayCamera.h"
#include "BSPlayerKeys.h"
#include "BSUISettings.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "SBSHud.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UObjectIterator.h"

void UBSUIEmoteCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSUIEmoteCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSUIEmoteCheats>(Manager));
		}
	};
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda(Add));
	for (TObjectIterator<UCheatManager> It; It; ++It)
	{
		if (!It->HasAnyFlags(RF_ClassDefaultObject))
		{
			Add(*It);
		}
	}
}

UBSUISubsystem* UBSUIEmoteCheats::GetSubsystem() const
{
	UBSUISubsystem* Subsystem = UBSUISubsystem::Get(this);
	if (!Subsystem || !Subsystem->HasHud())
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSEmote: there is no HUD on this level yet"));
		return nullptr;
	}
	return Subsystem;
}

UBSEmoteComponent* UBSUIEmoteCheats::GetEmote() const
{
	const APlayerController* Controller = GetPlayerController();
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	UBSEmoteComponent* Emote = Hero ? Hero->FindComponentByClass<UBSEmoteComponent>() : nullptr;
	if (!Emote)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSEmote: the player has no hero with emotes"));
	}
	return Emote;
}

bool UBSUIEmoteCheats::WorldToAbsolute(const FVector& World, FVector2f& OutAbsolute) const
{
	const APlayerController* Controller = GetPlayerController();
	const UBSUISubsystem* Subsystem = UBSUISubsystem::Get(this);
	FVector2D Pixel;
	if (!Controller || !Subsystem || !Subsystem->GetRoot().IsValid() || !Controller->ProjectWorldLocationToScreen(World, Pixel))
	{
		return false;
	}
	OutAbsolute = Subsystem->GetRoot()->PictureToAbsolute(FVector2f(Pixel));
	return true;
}

// ---------------------------------------------------------------------------------------------- emotes

void UBSUIEmoteCheats::BSEmote(FName Id)
{
	UBSUISubsystem* Subsystem = GetSubsystem();
	UBSEmoteComponent* Emote = GetEmote();
	if (!Subsystem || !Emote)
	{
		return;
	}
	if (Id.IsNone() || Id == FName(TEXT("none")))
	{
		Emote->RequestStop();
		UE_LOG(LogBrokenSky, Display, TEXT("BSEmote: none: %s"), *Emote->Describe());
		return;
	}
	const bool bTaken = Subsystem->PlayPlayerEmote(Id);
	UE_LOG(LogBrokenSky, Display, TEXT("BSEmote: %s %s: %s"), *Id.ToString(), bTaken ? TEXT("taken") : TEXT("refused"), *Emote->Describe());
}

void UBSUIEmoteCheats::BSEmoteAskServer(FName Id)
{
	if (UBSEmoteComponent* Emote = GetEmote())
	{
		Emote->AskServerUnchecked(Id);
		UE_LOG(LogBrokenSky, Display, TEXT("BSEmoteAskServer: %s asked without the client's own check: %s"), *Id.ToString(), *Emote->Describe());
	}
}

void UBSUIEmoteCheats::BSEmoteState()
{
	const UBSUISubsystem* Subsystem = GetSubsystem();
	const UBSEmoteComponent* Emote = GetEmote();
	if (!Subsystem || !Emote)
	{
		return;
	}
	const FBSEmoteWheel& Wheel = Subsystem->GetEmoteWheel();
	const int32 Hover = Subsystem->GetEmoteWheelHover();
	const FBSCursorLook& Look = Subsystem->GetCursorLook();
	UE_LOG(LogBrokenSky, Display, TEXT("BSEmoteState: %s | wheel=%s hover=%s chosen=%s (%s) closed_empty=%d | cursor=%s wanted=%s (%s)"), *Emote->Describe(),
		Wheel.bOpen ? TEXT("open") : TEXT("closed"), Wheel.Entries.IsValidIndex(Hover) ? *Wheel.Entries[Hover].Id.ToString() : TEXT("none"),
		Wheel.LastChosen.IsNone() ? TEXT("none") : *Wheel.LastChosen.ToString(), *Wheel.LastHow, Wheel.ClosedEmpty, *Look.Shown.ToString(), *Look.Wanted.ToString(), *Look.Why);
}

void UBSUIEmoteCheats::BSEmoteExpect(const FString& What, const FString& Value)
{
	const UBSUISubsystem* Subsystem = GetSubsystem();
	const UBSEmoteComponent* Emote = GetEmote();
	if (!Subsystem || !Emote)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSEmoteExpect %s %s: NO (no HUD or no hero)"), *What, *Value);
		return;
	}
	const FBSEmoteWheel& Wheel = Subsystem->GetEmoteWheel();
	FString Is;
	bool bYes = false;
	auto Word = [](FName Name) { return Name.IsNone() ? FString(TEXT("none")) : Name.ToString(); };
	if (What == TEXT("wanted"))
	{
		Is = Word(Emote->GetWanted());
	}
	else if (What == TEXT("shown"))
	{
		Is = Word(Emote->GetShown());
	}
	else if (What == TEXT("phase"))
	{
		Is = Emote->GetPhaseName();
	}
	else if (What == TEXT("refusal"))
	{
		Is = UBSEmoteComponent::RefusalName(Emote->GetLastRefusal());
	}
	else if (What == TEXT("wheel"))
	{
		Is = Wheel.bOpen ? TEXT("open") : TEXT("closed");
	}
	else if (What == TEXT("hover"))
	{
		const int32 Hover = Subsystem->GetEmoteWheelHover();
		Is = Wheel.Entries.IsValidIndex(Hover) ? Wheel.Entries[Hover].Id.ToString() : FString(TEXT("none"));
	}
	else if (What == TEXT("chosen"))
	{
		Is = Word(Wheel.LastChosen);
	}
	else if (What == TEXT("rounds_over"))
	{
		Is = FString::Printf(TEXT("%.2f"), Emote->GetShownRounds());
		bYes = Emote->GetShownRounds() > FCString::Atof(*Value);
	}
	else if (What == TEXT("refusals_over"))
	{
		Is = FString::FromInt(Emote->GetRefusalCount());
		bYes = Emote->GetRefusalCount() > FCString::Atoi(*Value);
	}
	else if (What == TEXT("pointer"))
	{
		// Free: the cursor shows and the camera holds no button (the wheel cancelled its hold).
		const APlayerController* Controller = GetPlayerController();
		const IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(Controller);
		const bool bHeld = Keys && (Keys->GetPlayCamera().TookMouse() || Keys->GetPlayCamera().IsLeftHeld() || Keys->GetPlayCamera().IsRightHeld());
		const bool bFree = Controller && Controller->ShouldShowMouseCursor() && !bHeld;
		Is = bFree ? TEXT("free") : TEXT("held");
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSEmoteExpect %s %s: NO (no such word; wanted shown phase refusal wheel hover chosen rounds_over refusals_over pointer)"), *What, *Value);
		return;
	}
	if (!What.EndsWith(TEXT("_over")))
	{
		bYes = Is.Equals(Value, ESearchCase::IgnoreCase);
	}
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSEmoteExpect %s %s: yes (%s)"), *What, *Value, *Emote->Describe());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSEmoteExpect %s %s: NO (it is %s; %s)"), *What, *Value, *Is, *Emote->Describe());
	}
}

void UBSUIEmoteCheats::BSEmoteWheelPoint(FName Where)
{
	UBSUISubsystem* Subsystem = GetSubsystem();
	if (!Subsystem)
	{
		return;
	}
	static const FName Off(TEXT("off"));
	static const FName Centre(TEXT("centre"));
	static const FName Outside(TEXT("outside"));
	FVector2f At = Subsystem->GetEmoteWheelCentreAbsolute();
	if (Where.IsNone() || Where == Off)
	{
		Subsystem->SetPointerOverride(false, FVector2f::ZeroVector);
		UE_LOG(LogBrokenSky, Display, TEXT("BSEmoteWheelPoint: the pointer is the mouse again"));
		return;
	}
	if (Where == Outside)
	{
		float Inner = 0.f;
		float Outer = 0.f;
		Subsystem->GetEmoteWheelRadii(Inner, Outer);
		At += FVector2f((Outer + 40.f) * FMath::Max(Subsystem->GetModel().Scale, 0.01f), 0.f);
	}
	else if (Where != Centre && !Subsystem->GetEmoteWheelSectorAbsolute(Where, At))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSEmoteWheelPoint %s: NO (not an emote of the wheel)"), *Where.ToString());
		return;
	}
	Subsystem->SetPointerOverride(true, At);
	UE_LOG(LogBrokenSky, Display, TEXT("BSEmoteWheelPoint %s: the pointer is at %.0f, %.0f of the desktop"), *Where.ToString(), At.X, At.Y);
}

void UBSUIEmoteCheats::BSEmoteWheelClick(FName Where)
{
	UBSUISubsystem* Subsystem = GetSubsystem();
	if (!Subsystem || !FSlateApplication::IsInitialized())
	{
		return;
	}
	// The pointer goes there first (the wheel lights what is under it), then the press and the release.
	BSEmoteWheelPoint(Where);
	const FVector2f At = Subsystem->GetPointerAbsolute();
	FSlateApplication& Slate = FSlateApplication::Get();
	const FPointerEvent Down(FSlateApplicationBase::CursorPointerIndex, At, At, TSet<FKey>({ EKeys::LeftMouseButton }), EKeys::LeftMouseButton, 0.f, FModifierKeysState());
	const bool bTaken = Slate.ProcessMouseButtonDownEvent(nullptr, Down);
	const FPointerEvent Up(FSlateApplicationBase::CursorPointerIndex, At, At, TSet<FKey>(), EKeys::LeftMouseButton, 0.f, FModifierKeysState());
	Slate.ProcessMouseButtonUpEvent(Up);
	UE_LOG(LogBrokenSky, Display, TEXT("BSEmoteWheelClick %s: %s; the wheel is %s"), *Where.ToString(), bTaken ? TEXT("taken by a widget") : TEXT("taken by nothing"),
		Subsystem->IsEmoteWheelOpen() ? TEXT("open") : TEXT("closed"));
}

void UBSUIEmoteCheats::BSEmoteCheck()
{
	UBSUISubsystem* Subsystem = GetSubsystem();
	const UBSEmoteComponent* Emote = GetEmote();
	if (!Subsystem || !Emote)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSEmoteCheck: NO (no HUD or no hero)"));
		return;
	}
	const ACharacter* Hero = Cast<ACharacter>(Emote->GetOwner());
	const USkeletalMeshComponent* Mesh = Hero ? Hero->GetMesh() : nullptr;
	IBSActionAnimator* Anim = Mesh ? Cast<IBSActionAnimator>(Mesh->GetAnimInstance()) : nullptr;
	if (!Anim)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSEmoteCheck: NO (the hero has no animation to ask)"));
		return;
	}
	// The wheel as the settings ask for it: what is on it, and what was left off.
	const UBSEmoteSettings* Settings = UBSEmoteSettings::Get();
	int32 Missing = 0;
	TArray<FName> OnWheel;
	for (const FName Id : UBSUISettings::Get()->EmoteWheel)
	{
		const FBSEmoteSpec* Spec = UBSEmoteComponent::FindSpec(Id);
		if (!Spec)
		{
			// Every emote the settings put on the wheel is wanted there: one the data cannot give is a fault.
			++Missing;
			UE_LOG(LogBrokenSky, Error, TEXT("BSEmoteCheck %s: NO, left off the wheel (lines.json has no such emote, or hero_clips.json no clip or no length)"), *Id.ToString());
			continue;
		}
		OnWheel.Add(Id);
		TArray<FName> Clips;
		if (Spec->bSit)
		{
			Clips = { Settings->SitDownClip, Settings->SitLoopClip, Settings->SitUpClip };
		}
		else
		{
			Clips = { Spec->Clip };
		}
		for (const FName Clip : Clips)
		{
			const bool bHas = Anim->HasNamedClip(Clip);
			Missing += bHas ? 0 : 1;
			if (bHas)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSEmoteCheck %s: clip %s yes (%.2f s, %s)"), *Id.ToString(), *Clip.ToString(), Spec->Seconds, Spec->bSit ? TEXT("sit") : Spec->bLoop ? TEXT("loops") : TEXT("once"));
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSEmoteCheck %s: clip %s NO (the hero's body has no A_Hero_%s)"), *Id.ToString(), *Clip.ToString(), *Clip.ToString());
			}
		}
	}
	// What the chat has and the wheel has not.
	TArray<FName> Known;
	UBSEmoteComponent::GetKnownEmotes(Known);
	TArray<FString> ChatOnly;
	for (const FName Id : Known)
	{
		if (!OnWheel.Contains(Id))
		{
			ChatOnly.Add(Id.ToString());
		}
	}
	// The wheel as the game built it: the same emotes in the same order, each with its word (never its bare id).
	if (!Subsystem->GetEmoteWheel().bBuilt)
	{
		++Missing;
		UE_LOG(LogBrokenSky, Error, TEXT("BSEmoteCheck: NO (the wheel was never built: open it with X first)"));
	}
	else
	{
		const TArray<FBSEmoteWheelEntry>& Entries = Subsystem->GetEmoteWheelEntries();
		TArray<FString> Sectors;
		for (const FBSEmoteWheelEntry& Entry : Entries)
		{
			Sectors.Add(FString::Printf(TEXT("%s '%s'"), *Entry.Id.ToString(), *Entry.Name));
			if (Entry.Name.IsEmpty() || Entry.Name.Equals(Entry.Id.ToString(), ESearchCase::CaseSensitive))
			{
				++Missing;
				UE_LOG(LogBrokenSky, Error, TEXT("BSEmoteCheck %s: NO (its sector has no word of its own)"), *Entry.Id.ToString());
			}
		}
		bool bSame = Entries.Num() == OnWheel.Num();
		for (int32 Index = 0; bSame && Index < Entries.Num(); ++Index)
		{
			bSame = Entries[Index].Id == OnWheel[Index];
		}
		if (!bSame)
		{
			++Missing;
			UE_LOG(LogBrokenSky, Error, TEXT("BSEmoteCheck: NO (the wheel has %d sectors, the settings and the data give %d, or not in the same order)"), Entries.Num(), OnWheel.Num());
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSEmoteCheck: the wheel's sectors, clockwise from the top: %s"), *FString::Join(Sectors, TEXT(", ")));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSEmoteCheck: %d emotes on the wheel, %s; the chat's only: %s"), OnWheel.Num(), Missing == 0 ? TEXT("every clip there: yes") : TEXT("clips missing: NO"),
		*FString::Join(ChatOnly, TEXT(", ")));
}

// ---------------------------------------------------------------------------------------------- the cursor

void UBSUIEmoteCheats::BSCursorOn(const FString& What)
{
	UBSUISubsystem* Subsystem = GetSubsystem();
	const APlayerController* Controller = GetPlayerController();
	const ACharacter* Hero = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
	if (!Subsystem || !Hero)
	{
		return;
	}
	if (What.Equals(TEXT("off"), ESearchCase::IgnoreCase))
	{
		Subsystem->SetPointerOverride(false, FVector2f::ZeroVector);
		UE_LOG(LogBrokenSky, Display, TEXT("BSCursorOn: the pointer is the mouse again"));
		return;
	}
	FVector Point = FVector::ZeroVector;
	FString Name = What;
	bool bFound = false;
	const bool bFoe = What.Equals(TEXT("foe"), ESearchCase::IgnoreCase);
	const bool bDead = What.Equals(TEXT("dead"), ESearchCase::IgnoreCase);
	if (bFoe || bDead)
	{
		const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
		const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
		TArray<UBSCombatComponent*> Units;
		if (Combat)
		{
			Combat->GetUnits(Units);
		}
		double Best = TNumericLimits<double>::Max();
		for (const UBSCombatComponent* Unit : Units)
		{
			if (!Unit || Unit == Player || Unit->IsDead() != bDead || (bFoe && Player && !Player->IsHostileTo(Unit)))
			{
				continue;
			}
			const double Distance = FVector::DistSquared(Unit->GetUnitLocation(), Hero->GetActorLocation());
			if (Distance < Best)
			{
				Best = Distance;
				Point = Unit->GetUnitLocation();
				Name = Unit->GetUnitName();
				bFound = true;
			}
		}
	}
	else if (What.Equals(TEXT("ground"), ESearchCase::IgnoreCase))
	{
		// The ground before him where no body stands in the picture: the first of a few places at his feet's height
		// (ahead, then ahead to the left and to the right) whose point on the screen lies outside every other body's
		// box there. 8 m straight ahead alone was behind the villager he faced, so the "ground" was her.
		TArray<FBox2f> Bodies;
		for (TActorIterator<APawn> It(Hero->GetWorld()); It; ++It)
		{
			if (*It == Hero)
			{
				continue;
			}
			FVector Origin;
			FVector Extent;
			It->GetActorBounds(false, Origin, Extent);
			FBox2f Box(ForceInit);
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				const FVector Sign((Corner & 1) ? 1.0 : -1.0, (Corner & 2) ? 1.0 : -1.0, (Corner & 4) ? 1.0 : -1.0);
				FVector2f On;
				if (WorldToAbsolute(Origin + Extent * Sign, On))
				{
					Box += On;
				}
			}
			if (Box.bIsValid)
			{
				Bodies.Add(Box.ExpandBy(12.f));
			}
		}
		const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
		const FVector Ahead = Hero->GetActorForwardVector();
		const FVector Side = Hero->GetActorRightVector();
		const FVector Tries[] = { Ahead * 800.0, Ahead * 500.0 - Side * 350.0, Ahead * 500.0 + Side * 350.0,
			Ahead * 300.0 - Side * 500.0, Ahead * 300.0 + Side * 500.0, Ahead * 1200.0 - Side * 700.0, Ahead * 1200.0 + Side * 700.0 };
		for (const FVector& Try : Tries)
		{
			FVector2f On;
			if (!WorldToAbsolute(Feet + Try, On) || Bodies.ContainsByPredicate([&On](const FBox2f& Body) { return Body.IsInside(On); }))
			{
				continue;
			}
			Point = Feet + Try;
			Name = FString::Printf(TEXT("the ground %.0f m ahead and %.0f m to the %s, where no body stands in the picture"),
				FVector::DotProduct(Try, Ahead) / 100.0, FMath::Abs(FVector::DotProduct(Try, Side)) / 100.0, FVector::DotProduct(Try, Side) < 0.0 ? TEXT("left") : TEXT("right"));
			bFound = true;
			break;
		}
	}
	else if (const AActor* Somebody = Subsystem->FindUnitByName(What))
	{
		Point = Somebody->GetActorLocation();
		bFound = true;
	}
	FVector2f At;
	if (!bFound || !WorldToAbsolute(Point, At))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCursorOn %s: NO (nothing of that kind in sight)"), *What);
		return;
	}
	Subsystem->SetPointerOverride(true, At);
	UE_LOG(LogBrokenSky, Display, TEXT("BSCursorOn %s: the pointer is on %s"), *What, *Name);
}

void UBSUIEmoteCheats::BSCursorExpect(FName Shape)
{
	const UBSUISubsystem* Subsystem = GetSubsystem();
	if (!Subsystem || !Subsystem->GetRoot().IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCursorExpect %s: NO (no HUD)"), *Shape.ToString());
		return;
	}
	const FBSCursorLook& Look = Subsystem->GetCursorLook();
	const APlayerController* Controller = GetPlayerController();
	const FVector2f Pixel = Subsystem->GetRoot()->AbsoluteToPicture(Subsystem->GetPointerAbsolute());
	const FVector2f Size = Subsystem->GetModel().ViewportSize;
	const FString Where = FString::Printf(TEXT("at %.4f %.4f of the picture (%.0f x %.0f)"), Size.X > 0.f ? Pixel.X / Size.X : 0.f, Size.Y > 0.f ? Pixel.Y / Size.Y : 0.f, Size.X, Size.Y);
	const int32 Engine = Controller ? static_cast<int32>(Controller->CurrentMouseCursor.GetValue()) : -1;
	// Not only the interface's own decision: the shape the controller hands the viewport (and the viewport Windows)
	// must be the one the cursor's picture was given to (UBSUISubsystem::ApplySwordCursor: the sword is Crosshairs).
	const bool bSwordWanted = Shape == FName(TEXT("sword"));
	const int32 Want = static_cast<int32>(bSwordWanted ? EMouseCursor::Crosshairs : EMouseCursor::Default);
	if (Shape == Look.Shown && Engine == Want && (!bSwordWanted || Look.bSwordReady))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCursorExpect %s: yes, %s (%s; the controller's shape %d, the hardware cursor %s)"), *Shape.ToString(), *Where, *Look.Why, Engine,
			bSwordWanted ? TEXT("made from Sword.png") : TEXT("the gauntlet"));
		return;
	}
	if (Shape == Look.Shown)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCursorExpect %s: NO (the interface chose it, %s, but the controller's shape is %d, not %d%s)"), *Shape.ToString(), *Where, Engine, Want,
			bSwordWanted && !Look.bSwordReady ? TEXT(", and the engine made no cursor of Sword.png") : TEXT(""));
		return;
	}
	const TCHAR* Note = (Look.Wanted == Shape && !Look.bSwordReady) ? TEXT("; the sword was wanted but its pictures are not there") : TEXT("");
	UE_LOG(LogBrokenSky, Error, TEXT("BSCursorExpect %s: NO (it is %s, %s: %s%s)"), *Shape.ToString(), *Look.Shown.ToString(), *Where, *Look.Why, Note);
}
