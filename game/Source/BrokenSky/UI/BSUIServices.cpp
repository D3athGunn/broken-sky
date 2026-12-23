// What a person offers besides quests, as the interface shows it.
//
//   Over the head      a quest's marker comes first. A person with a service and no quest's marker carries the
//                      service's own marker instead: smaller and calmer (no glow; UBSUISettings "Services").
//   In the name line   a person with both: the quest's marker over the head and the service's glyph at the start
//                      of the line under the name.
//   Under the title    a person with a service's marker: one short line for the hero when near ("Sells food and
//                      drink.", "Next: Stand Fast at level 4.").
//   Minimap and map    every service has its mark in the same picture; a quest's mark wins the place. The map's
//                      tooltip names the service (its second line when a quest has the mark).
//   His window         the trainer's says the same at its top (SBSHudTrade.cpp).
//
// The services are the ones the game really does when the hero talks to someone: a trader (npcs.json "sells"), a
// trainer ("teaches") and the guild book ("service": guild). UBSNpcSubsystem::HasService answers for each.

#include "BSUISubsystem.h"
#include "BSActionSubsystem.h"
#include "BSItemSubsystem.h"
#include "BSNet.h"
#include "BSNpcSubsystem.h"
#include "BSNpcTypes.h"
#include "BSText.h"
#include "BSUISettings.h"
#include "BrokenSky.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	const FName UIServiceTrader(TEXT("trader"));
	const FName UIServiceTrainer(TEXT("trainer"));
	const FName UIServiceGuild(TEXT("guild"));
	/** The rune stones' marks on the map (BSUIRunes.cpp): no person offers it. */
	const FName UIServiceRunestone(TEXT("runestone"));
	const FName UIServiceTravel(TEXT("travel"));

	/** A cell of the listing's Markdown table: no bar, no line break. */
	FString ServiceCell(const FString& Text)
	{
		FString Cell = Text.Replace(TEXT("|"), TEXT("/")).Replace(TEXT("\n"), TEXT(" "));
		return Cell.IsEmpty() ? FString(TEXT("-")) : Cell;
	}
}

bool UBSUISubsystem::MakeService(FName NpcId, FBSUIService& Out) const
{
	Out = FBSUIService();
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	const UBSUISettings* Config = UBSUISettings::Get();
	if (!People || !Config || NpcId.IsNone())
	{
		return false;
	}
	// The first of his services that has a piece (a person with two would show the trainer's, then the trader's).
	TArray<FName> Kinds;
	People->GetServices(NpcId, Kinds);
	for (const FName& Kind : Kinds)
	{
		if (const FName* Piece = Config->ServiceMarkerPieces.Find(Kind))
		{
			Out.Service = Kind;
			Out.Piece = *Piece;
			break;
		}
	}
	const FBSNpcSpec* Spec = People->GetData().FindNpc(NpcId);
	if (Out.Service.IsNone() || !Spec)
	{
		return false;
	}
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (Out.Service == UIServiceTrainer)
	{
		// What a trainer gives is his class's tree (UBSItemSubsystem::GetTrainerOffers): the four skills free, each at its
		// level, and the tree's nodes for silver (task skills-001). The line for the hero says what is next for him.
		const FString Class = ClassDisplayName(Spec->Teaches);
		Out.Line = Class.IsEmpty() ? FBSText::Tr(BSLOC("Teaches a class's skills.")) : BSFMT("Teaches the {Class}'s skills.", { TEXT("Class"), Class });
		TArray<FBSTrainerOffer> Offers;
		const EBSItemResult Answer = Items ? Items->GetTrainerOffers(NpcId, Offers) : EBSItemResult::NotATrainer;
		if (Answer == EBSItemResult::OtherClass)
		{
			Out.ForYou = UBSActionSubsystem::IsOnIn(this) ? FString(TEXT("Your skills come from your weapons: press P.")) : FBSText::Tr(BSLOC("Not your class."));
		}
		else if (Answer == EBSItemResult::Done)
		{
			TArray<const FBSTrainerOffer*> Ready;
			const FBSTrainerOffer* Next = nullptr;
			for (const FBSTrainerOffer& Offer : Offers)
			{
				if (Offer.State == EBSTrainState::CanLearn)
				{
					Ready.Add(&Offer);
				}
				else if (Offer.State == EBSTrainState::LevelTooLow && (!Next || Offer.Level < Next->Level))
				{
					Next = &Offer;
				}
			}
			if (Ready.Num() == 1)
			{
				Out.ForYou = BSFMT("Ready to learn: {Skill}.", { TEXT("Skill"), Ready[0]->Name });
			}
			else if (Ready.Num() == 2)
			{
				Out.ForYou = BSFMT("Ready to learn: {First} and {Second}.", { TEXT("First"), Ready[0]->Name }, { TEXT("Second"), Ready[1]->Name });
			}
			else if (Ready.Num() > 2)
			{
				Out.ForYou = BSFMT("Ready to learn: {Skill} and {Count} more.", { TEXT("Skill"), Ready[0]->Name }, { TEXT("Count"), Ready.Num() - 1 });
			}
			else if (Next)
			{
				Out.ForYou = BSFMT("Next: {Skill} at level {Level}.", { TEXT("Skill"), Next->Name }, { TEXT("Level"), Next->Level });
			}
			else if (Offers.Num() > 0)
			{
				Out.ForYou = FBSText::Tr(BSLOC("Nothing more to learn here."));
			}
			Out.bReady = Ready.Num() > 0;
		}
	}
	else if (Out.Service == UIServiceTrader)
	{
		// The kinds of his wares in words, each once, in the order of his stock: at most two, else the first two "and more"
		// (a smith who sells weapons first says so, weapons-001).
		TArray<FString> Groups;
		for (const FName& ItemId : Spec->Sells)
		{
			const FBSItemSpec* Item = Items ? Items->FindItem(ItemId) : nullptr;
			// Armour for the other hand is a shield, and says so (shields-001).
			static const FName ShieldWord(TEXT("shield"));
			const FName Kind = Item && Item->EquipSlot == EBSEquipSlot::OffHand && Item->Kind == FName(TEXT("armour")) ? ShieldWord
				: Item ? Item->Kind : NAME_None;
			const FString* Words = Item ? Config->TraderWordsByKind.Find(Kind) : nullptr;
			if (Words && !Words->IsEmpty())
			{
				Groups.AddUnique(*Words);
			}
		}
		if (Groups.Num() == 0)
		{
			Out.Line = FBSText::Tr(BSLOC("Sells goods."));
		}
		else if (Groups.Num() == 1)
		{
			Out.Line = BSFMT("Sells {Goods}.", { TEXT("Goods"), Groups[0] });
		}
		else if (Groups.Num() == 2)
		{
			// "food and drink, and supplies": a comma where one of the two has an "and" of its own.
			const bool bComma = Groups[0].Contains(TEXT(" and ")) || Groups[1].Contains(TEXT(" and "));
			Out.Line = bComma ? BSFMT("Sells {First}, and {Second}.", { TEXT("First"), Groups[0] }, { TEXT("Second"), Groups[1] })
				: BSFMT("Sells {First} and {Second}.", { TEXT("First"), Groups[0] }, { TEXT("Second"), Groups[1] });
		}
		else
		{
			const bool bComma = Groups[0].Contains(TEXT(" and ")) || Groups[1].Contains(TEXT(" and "));
			Out.Line = bComma ? BSFMT("Sells {First}, {Second}, and more.", { TEXT("First"), Groups[0] }, { TEXT("Second"), Groups[1] })
				: BSFMT("Sells {First}, {Second} and more.", { TEXT("First"), Groups[0] }, { TEXT("Second"), Groups[1] });
		}
	}
	else if (Out.Service == UIServiceGuild)
	{
		// The guild book in her window (UBSQuestSettings::GuildBookService): joining and founding a guild.
		Out.Line = FBSText::Tr(BSLOC("Keeps the guild book: join or found a guild."));
	}
	return true;
}

void UBSUISubsystem::GatherServices()
{
	Services.Reset();
	// The people and their trades: a joined client has them too (online, stage 3, part 3), and what it asks of a trader
	// or a trainer goes to the server. A server draws no interface.
	if (FBSNet::IsDedicatedServer(GetWorld()))
	{
		return;
	}
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	if (!People)
	{
		return;
	}
	for (const FBSNpcSpec& Spec : People->GetData().Npcs)
	{
		FBSUIService Service;
		if (MakeService(Spec.Id, Service))
		{
			Services.Add(Spec.Id, MoveTemp(Service));
		}
	}
}

bool UBSUISubsystem::GetService(FName NpcId, FBSUIService& Out) const
{
	if (const FBSUIService* Found = NpcId.IsNone() ? nullptr : Services.Find(NpcId))
	{
		Out = *Found;
		return true;
	}
	return false;
}

void UBSUISubsystem::AddServiceToPlate(FName PersonId, FBSUIPlate& Plate) const
{
	const FBSUIService* Service = PersonId.IsNone() ? nullptr : Services.Find(PersonId);
	if (!Service || Service->Piece.IsNone())
	{
		return;
	}
	if (!Plate.Info.Marker.IsNone())
	{
		// A quest's marker comes first: the service goes small into the name line.
		Plate.ServiceGlyph = Service->Piece;
		return;
	}
	Plate.Info.Marker = Service->Piece;
	Plate.bServiceSign = true;
	Plate.bServiceBright = Service->bReady;
	// Under the title, what it means for the hero (a trainer's line for him), else what the person does.
	Plate.ServiceLine = Service->ForYou.IsEmpty() ? Service->Line : Service->ForYou;
}

FString UBSUISubsystem::ServiceLegendWords(FName Service)
{
	if (Service == UIServiceTrader)
	{
		return BSLOC("A trader");
	}
	if (Service == UIServiceTrainer)
	{
		return BSLOC("A trainer");
	}
	if (Service == UIServiceGuild)
	{
		return BSLOC("The guild book");
	}
	if (Service == UIServiceRunestone)
	{
		return BSLOC("A rune stone");
	}
	if (Service == UIServiceTravel)
	{
		return BSLOC("A signpost");
	}
	return FString();
}

void UBSUISubsystem::WriteServiceList() const
{
	UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (!People)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSServiceList: there are no people on this level"));
		return;
	}
	FBSNpcSpec Unused;
	People->GetNpcSpec(NAME_None, Unused);   // (reads the design's people if nothing has yet)
	TMap<FName, FBSNpcPoint> InLevel;
	{
		TArray<FBSNpcPoint> Points;
		People->GetPeoplePoints(Points);
		for (FBSNpcPoint& Point : Points)
		{
			// A role of several bodies (two gate guards) is one row: the first body that has one.
			FBSNpcPoint* Kept = InLevel.Find(Point.Id);
			if (!Kept || (!Kept->Body && Point.Body))
			{
				InLevel.Add(Point.Id, Point);
			}
		}
	}
	auto Piece = [](FName Name) { return Name.IsNone() ? FString(TEXT("none")) : Name.ToString(); };

	FString Rows;
	FString WordsOnly;
	int32 Count = 0, Bodies = 0, Quests = 0, WithService = 0, Both = 0, HeadChanged = 0, MiniChanged = 0;
	for (const FBSNpcSpec& Spec : People->GetData().Npcs)
	{
		++Count;
		const FBSNpcPoint* Point = InLevel.Find(Spec.Id);
		Bodies += Point && Point->Body ? 1 : 0;
		const FName Quest = Point ? Point->Marker : (People->MarkerQuery.IsBound() ? People->MarkerQuery.Execute(Spec.Id) : FName());
		FBSUIService Service;
		const bool bService = MakeService(Spec.Id, Service);
		Quests += Quest.IsNone() ? 0 : 1;
		WithService += bService ? 1 : 0;
		Both += bService && !Quest.IsNone() ? 1 : 0;

		// Now: the quest's marker, else the service's; the service's glyph in the name line under a quest's marker.
		const FString Head = !Quest.IsNone() ? (bService ? FString::Printf(TEXT("%s, with %s in the name line"), *Quest.ToString(), *Service.Piece.ToString()) : Quest.ToString())
			: bService ? Service.Piece.ToString() : FString(TEXT("none"));
		const FString Mini = !Point ? FString(TEXT("none (not in this level)")) : !Quest.IsNone() ? Quest.ToString() : bService ? Service.Piece.ToString() : FString(TEXT("none"));
		// The rule until 3 Dec 2026 (BSUISubsystem.cpp and BSUIQuests.cpp before task items-001): the quest's marker, else
		// the trainer's sign over the head of the trainer of the hero's class while he had a lesson for him; on the maps
		// a vendor's disc and that trainer's sign whether he had a lesson or not; nothing for anyone else.
		const bool bOwnTrainer = Items && Items->IsTrainer(Spec.Id) && CanTradeWith(Spec.Id);
		const FName OldHead = !Quest.IsNone() ? Quest : (bOwnTrainer && LastTeachable > 0) ? FName(TEXT("icon_ui_trainer")) : FName();
		const FName OldMini = !Quest.IsNone() ? Quest : (Items && Items->IsVendor(Spec.Id)) ? FName(TEXT("pip_service")) : bOwnTrainer ? FName(TEXT("icon_ui_trainer")) : FName();
		const FName NewHead = !Quest.IsNone() ? Quest : bService ? Service.Piece : FName();
		const FName NewMini = !Quest.IsNone() ? Quest : bService ? Service.Piece : FName();
		const bool bHeadChanged = OldHead != NewHead;
		const bool bMiniChanged = Point && OldMini != NewMini;
		HeadChanged += bHeadChanged ? 1 : 0;
		MiniChanged += bMiniChanged ? 1 : 0;

		FVector PlaceAt;
		FString PlaceName;
		People->GetPlaceLocation(Spec.PlaceId, PlaceAt, PlaceName);
		const FString Line = Service.ForYou.IsEmpty() ? Service.Line : Service.Line + TEXT(" ") + Service.ForYou;
		Rows += FString::Printf(TEXT("| %s | %s | %s | %s | %s | %s | %s | %s | %s | %s / %s | %s |\n"), *Spec.Id.ToString(), *ServiceCell(Spec.Name), *ServiceCell(Spec.Title),
			*ServiceCell(PlaceName.IsEmpty() ? Spec.PlaceId.ToString() : PlaceName), *Piece(Quest), bService ? *Service.Service.ToString() : TEXT("none"), *ServiceCell(Head), *ServiceCell(Mini),
			*ServiceCell(Line), *Piece(OldHead), Point ? *Piece(OldMini) : TEXT("-"), bHeadChanged || bMiniChanged ? *FString::Printf(TEXT("%s%s%s"), bHeadChanged ? TEXT("over the head") : TEXT(""),
			bHeadChanged && bMiniChanged ? TEXT(", ") : TEXT(""), bMiniChanged ? TEXT("minimap") : TEXT("")) : TEXT("no"));

		// The design's words for what else they do, and whether the game does it.
		if (Spec.Services.Num() > 0)
		{
			WordsOnly += FString::Printf(TEXT("- %s (%s): \"%s\": %s\n"), *Spec.Name, *Spec.Id.ToString(), *FString::Join(Spec.Services, TEXT("\", \"")),
				Spec.GameServices.Num() > 0 ? *FString::Printf(TEXT("the game does it (service: %s)"), *FString::JoinBy(Spec.GameServices, TEXT(", "), [](const FName& Each) { return Each.ToString(); }))
				: TEXT("words only: nothing happens in the game when the hero talks to them about it, and no marker shows it"));
		}
	}

	FString Text;
	Text += TEXT("# Every person of the zone and the marker each one shows\n\n");
	Text += FString::Printf(TEXT("Written by the game's command BSServiceList (task items-001, point 5) for a level %d %s hero, at game second %.0f.\n\n"),
		Model.Player.Level, Model.Player.ClassName.IsEmpty() ? TEXT("(no class)") : *Model.Player.ClassName, Model.Now);
	Text += TEXT("A quest's marker comes first. A person with a service and no quest's marker shows the service's marker over the head and on the minimap; with both, the quest's marker shows over the head and on the minimap, and the service's glyph at the start of the line under the name. ");
	Text += TEXT("\"Old rule\" is what showed before: the quest's marker, else the trainer's sign over the hero's own class trainer while he had a lesson; on the maps a vendor's disc and the hero's own trainer's sign.\n\n");
	Text += FString::Printf(TEXT("%d people: %d in this level, %d with a body now; %d with a quest's marker, %d with a service, %d with both. Changed against the old rule: %d over the head, %d on the minimap.\n\n"),
		Count, InLevel.Num(), Bodies, Quests, WithService, Both, HeadChanged, MiniChanged);
	Text += TEXT("| Id | Name | Title | Where | Quest marker now | Service | Over the head | Minimap | Service line | Old rule (head / minimap) | Changed |\n");
	Text += TEXT("|---|---|---|---|---|---|---|---|---|---|---|\n");
	Text += Rows;
	Text += TEXT("\n## The design's other services\n\n");
	Text += WordsOnly.IsEmpty() ? FString(TEXT("None.\n")) : WordsOnly;

	const FString Folder = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Rounds"));
	IFileManager::Get().MakeDirectory(*Folder, true);
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::Combine(Folder, TEXT("npc_markers.md")));
	const bool bWritten = FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogBrokenSky, Display, TEXT("BSServiceList: %d people of the design, %d in this level, %d with a body now; %d with a quest's marker, %d with a service, %d with both (the glyph in the name line); changed against the old rule: %d over the head, %d on the minimap; %s %s"),
		Count, InLevel.Num(), Bodies, Quests, WithService, Both, HeadChanged, MiniChanged, bWritten ? TEXT("written to") : TEXT("NOT written to"), *Path);
	if (!bWritten)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSServiceList: the file could not be written"));
	}
}
