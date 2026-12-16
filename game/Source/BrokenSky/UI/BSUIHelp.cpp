// First-time help, and the prompt of a hero in the air. A line of help is shown the first time a thing happens
// and never again for that hero: what was shown is the interface's section of the save ("ui_help"). On a realm the
// server keeps the hero and knows nothing of the interface, so there it is kept on the player's machine (HelpReadOnline).
// A falling hero who could open his glider reads "Space: Open the glider" where the F prompt stands.

#include "BSUISubsystem.h"
#include "BSText.h"
#include "BSGameState.h"
#include "BSGlideComponent.h"
#include "BSHeroCharacter.h"
#include "BSMoveSettings.h"
#include "BSSaveSubsystem.h"
#include "BSSwimComponent.h"
#include "BSUISettings.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "BSKeyMap.h"

// ---------------------------------------------------------------------------------------------- a hero in the air

void UBSUISubsystem::UpdateAir(ACharacter* Hero)
{
	Model.AirPromptText.Reset();
	UBSGlideComponent* Glide = Hero ? GetHeroGlide(Hero) : nullptr;
	if (!Glide)
	{
		return;
	}
	// The key itself gives the glider to a player's hero when the settings say he starts with one.
	const bool bHas = Glide->HasGlider() || (UBSMoveSettings::Get()->bPlayerStartsWithGlider && Hero->IsPlayerControlled());
	const bool bGliding = Glide->IsGliding();
	// The glider's slot of the small bar: locked until he has one, lit while he flies.
	Model.GliderSlot.bLocked = !bHas;
	Model.GliderSlot.bActive = bGliding;
	if (bGliding != bWasGliding)
	{
		bWasGliding = bGliding;
		if (bGliding)
		{
			// The first flight: what the keys do, once.
			ShowHelp(TEXT("glide"), BSFMT("{Forward} dives, {Back} slows, {Left} and {Right} turn. {Jump} folds the wing.", UBSKeyMap::Arg(this, TEXT("Forward"), EBSKey::MoveForward), UBSKeyMap::Arg(this, TEXT("Back"), EBSKey::MoveBack), UBSKeyMap::Arg(this, TEXT("Left"), EBSKey::TurnLeft), UBSKeyMap::Arg(this, TEXT("Right"), EBSKey::TurnRight), UBSKeyMap::Arg(this, TEXT("Jump"), EBSKey::Jump)), 10.f);
		}
		else
		{
			GlideClosedAt = Model.Now;
		}
	}
	// The prompt stands from the moment the game would take the key (the rule of UBSGlideComponent::BeginGlide:
	// he has a glider, falls, is on no mount, alive, the wing was not closed a moment ago, and what he would land
	// on is far enough under his feet) until he lands or the wing is open.
	if (Model.bTitle || !bHas || bGliding || Glide->IsWingOpen() || Model.bMounted || Model.Player.bDead || !Hero->GetCharacterMovement()->IsFalling()
		|| Model.Now - GlideClosedAt < Glide->ReopenSeconds)
	{
		return;
	}
	UWorld* World = GetWorld();
	const float Need = Glide->MinOpenHeight;
	const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSUIGlidePrompt), false, Hero);
	FHitResult Hit;
	if (!World || World->LineTraceSingleByChannel(Hit, Feet, Feet - FVector(0.0, 0.0, Need), ECC_Pawn, Params))
	{
		return;
	}
	float Surface = 0.f;
	if (GetHeroSwim(Hero)->GetWaterUnder(Surface) && Feet.Z > Surface && static_cast<float>(Feet.Z) - Surface < Need)
	{
		return;
	}
	Model.AirPromptKey = KeyLabel(EBSKey::Jump);
	Model.AirPromptText = BSLOC("Open the glider");
}

// ---------------------------------------------------------------------------------------------- first-time help

namespace
{
	/**
	 * The name a line read on a realm is kept by on this machine. None in single player (the save has it), and none on a
	 * server without a realm's name, which keeps no heroes: there each visit's hero is a new one.
	 */
	FString GetReadOnlineName(const ACharacter* Hero, FName Id)
	{
		const UWorld* World = Hero ? Hero->GetWorld() : nullptr;
		const ABSGameState* State = World && World->GetNetMode() == NM_Client ? World->GetGameState<ABSGameState>() : nullptr;
		const IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(Hero);
		if (!State || !Pawn || Pawn->GetIdentity().Name.IsEmpty() || State->RealmName.IsEmpty() || State->RealmName == TEXT("Local"))
		{
			return FString();
		}
		return FString::Printf(TEXT("%s/%s/%s"), *State->RealmName, *Pawn->GetIdentity().Name, *Id.ToString());
	}
}

bool UBSUISubsystem::IsHelpOn() const
{
	return UBSUIUserSettings::Get()->bFirstTimeHelp;
}

bool UBSUISubsystem::ShowHelp(FName Id, const FString& Text, float Seconds)
{
	if (Id.IsNone() || Text.IsEmpty() || HelpSeen.Contains(Id) || !IsHelpOn())
	{
		return false;
	}
	if (UBSUIUserSettings::Get()->HelpReadOnline.Contains(GetReadOnlineName(GetHero(), Id)))
	{
		return false;
	}
	// A save being read, or a hero being made, puts things back that are no news.
	const UBSSaveSubsystem* Saving = UBSSaveSubsystem::Get(this);
	if (Saving && Saving->IsLoading())
	{
		return false;
	}
	HelpSeen.Add(Id);
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: help, the first time (%s): '%s'"), *Id.ToString(), *Text);
	// One line at a time: a second first thing in the same moment waits for the line that stands.
	HelpQueue.Add({ Id, Text, FMath::Max(Seconds, 2.f) });
	UpdateHelp();
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		Save->RequestSave(TEXT("a line of help was shown"));
	}
	return true;
}

void UBSUISubsystem::UpdateHelp()
{
	const bool bStands = !Model.HelpText.IsEmpty() && Model.Now - Model.HelpStart < Model.HelpSeconds + 0.5;
	if (bStands || HelpQueue.Num() == 0)
	{
		return;
	}
	const FQueuedHelp Next = HelpQueue[0];
	HelpQueue.RemoveAt(0);
	Model.HelpId = Next.Id;
	Model.HelpText = Next.Text;
	Model.HelpStart = Model.Now;
	Model.HelpSeconds = Next.Seconds;
	// (Kept when it stands on the screen, not when it waits: help switched off meanwhile drops the waiting ones.)
	const FString ReadOnline = GetReadOnlineName(GetHero(), Next.Id);
	if (!ReadOnline.IsEmpty())
	{
		UBSUIUserSettings* User = UBSUIUserSettings::Get();
		User->HelpReadOnline.AddUnique(ReadOnline);
		User->SaveConfig();
	}
}

void UBSUISubsystem::ForgetHelp()
{
	HelpSeen.Reset();
	HelpQueue.Reset();
	Model.HelpText.Reset();
	Model.HelpId = NAME_None;
}

FName UBSUISubsystem::GetHelpShowing() const
{
	return !Model.HelpText.IsEmpty() && Model.Now - Model.HelpStart < Model.HelpSeconds ? Model.HelpId : FName();
}

// ---------------------------------------------------------------------------------------------- the section "ui_help"

void UBSUISubsystem::WriteSave(FJsonObject& Out) const
{
	TArray<TSharedPtr<FJsonValue>> Seen;
	for (const FName& Id : HelpSeen)
	{
		Seen.Add(MakeShared<FJsonValueString>(Id.ToString()));
	}
	Out.SetArrayField(TEXT("seen"), Seen);
}

void UBSUISubsystem::ReadSave(const FJsonObject& In, int32 SavedVersion)
{
	ResetSave();
	const TArray<TSharedPtr<FJsonValue>>* Seen = nullptr;
	if (In.TryGetArrayField(TEXT("seen"), Seen) && Seen)
	{
		for (const TSharedPtr<FJsonValue>& Value : *Seen)
		{
			FString Text;
			if (Value.IsValid() && Value->TryGetString(Text) && !Text.IsEmpty())
			{
				HelpSeen.AddUnique(FName(*Text));
			}
		}
	}
}

void UBSUISubsystem::ResetSave()
{
	// A hero read back or made anew: no news of the one before him, no window of his, and help from the beginning.
	Bag.Clear();
	ToastQueue.Reset();
	HeldLevelBanner = FWaitingBanner();
	BannerAfterHold = FWaitingBanner();
	BannerHeld.Reset();
	Model.bBagOpen = Model.bCharacterOpen = Model.bLogOpen = Model.bMapOpen = false;
	PinnedMapMark = NAME_None;   // the map closed here without SetWindowOpen: no note stays pinned
	ResetMapView();              // and it opens next at the whole zone
	ForgetHelp();
	// No level-up banner for a level that was only read back.
	if (const ACharacter* Hero = GetHero())
	{
		LastKnownLevel = Cast<IBSHeroPawn>(Hero)->GetIdentity().Level;
	}
}

void UBSUISubsystem::LogHelpState() const
{
	FString Seen;
	for (const FName& Id : HelpSeen)
	{
		Seen += (Seen.IsEmpty() ? TEXT("") : TEXT(", ")) + Id.ToString();
	}
	const FName Showing = GetHelpShowing();
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: help %s: the line %s; %d wait; shown so far: %s"), IsHelpOn() ? TEXT("on") : TEXT("off"),
		Showing.IsNone() ? TEXT("none") : *FString::Printf(TEXT("'%s' (%s, %.0f s left)"), *Model.HelpText, *Showing.ToString(), Model.HelpSeconds - (Model.Now - Model.HelpStart)),
		HelpQueue.Num(), Seen.IsEmpty() ? TEXT("nothing") : *Seen);
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: in the air: the prompt %s; the glider's slot %s"),
		Model.AirPromptText.IsEmpty() ? TEXT("none") : *FString::Printf(TEXT("'%s: %s'"), *Model.AirPromptKey, *Model.AirPromptText),
		Model.GliderSlot.bLocked ? TEXT("locked") : Model.GliderSlot.bActive ? TEXT("lit (he flies)") : TEXT("open (he has a glider)"));
}
