// The crowd as different people (piece E, 21 Nov 2026): nobody the hero's twin, no two neighbours twins, faces and
// not backs. What makes two AI players the same to the eye is their body (a mesh by race, sex and, where a row
// names it, class) and their class's gear; this file counts that, chooses who is online and where each stands by
// it, gives each his own height and colours, and turns those who stand about to each other.

#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerCheats.h"
#include "BSAIPlayerController.h"
#include "BSAIPlayerSettings.h"
#include "BSGameSettings.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "Gear/BSWornComponent.h"
#include "Gear/BSGearSettings.h"
#include "Misc/Crc.h"
#include "BrokenSky.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/UObjectIterator.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Crc.h"
#include "Misc/PackageName.h"

namespace
{
	const FName CrowdKindIdle(TEXT("idle"));

	float CrowdYawOf(const FVector& Flat)
	{
		return static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Flat.Y, Flat.X)));
	}

	FString PlainWord(const FString& Text)
	{
		return Text.ToLower().Replace(TEXT("_"), TEXT(" "));
	}

	/** A number from 0 to 1 that is this id's own, the same in every run (the roster's id, a salt for what it is for). */
	float ShareOfId(FName DesignId, const TCHAR* Salt)
	{
		const FString Key = DesignId.ToString().ToLower() + Salt;
		return static_cast<float>(FCrc::StrCrc32(*Key) % 10007u) / 10006.f;
	}

	/** A spot that looks at a thing keeps its own facing: a rail, a parapet, a fire, a dummy, a queue, the fountain's rim (which looks out). */
	bool SpotKeepsFacing(FName Kind)
	{
		static const TCHAR* Words[] = { TEXT("rail"), TEXT("parapet"), TEXT("edge"), TEXT("glass"), TEXT("rim"), TEXT("fire"), TEXT("hearth"),
			TEXT("brazier"), TEXT("dummies"), TEXT("queue"), TEXT("vendor"), TEXT("view"), TEXT("stall") };
		const FString Text = Kind.ToString().ToLower();
		for (const TCHAR* Word : Words)
		{
			if (Text.Contains(Word))
			{
				return true;
			}
		}
		return false;
	}

	FLinearColor Srgb(uint8 R, uint8 G, uint8 B)
	{
		return FLinearColor::FromSRGBColor(FColor(R, G, B));
	}
}

UBSAIPlayerSettings::UBSAIPlayerSettings()
{
	// A few percent round each body's own height; orcs and draconids reach a little higher, dark elves a little lower.
	auto Range = [this](const TCHAR* Race, float Min, float Max)
	{
		FBSAIHeightRange Row;
		Row.Race = Race;
		Row.Min = Min;
		Row.Max = Max;
		HeightRanges.Add(Row);
	};
	Range(TEXT("light elf"), 0.965f, 1.04f);
	Range(TEXT("dark elf"), 0.955f, 1.03f);
	Range(TEXT("human"), 0.95f, 1.04f);
	Range(TEXT("orc"), 0.96f, 1.05f);
	Range(TEXT("draconid"), 0.96f, 1.045f);

	DrawnWords = { FName(TEXT("train")), FName(TEXT("fight")) };

	RiderWalkPlaces = { FName(TEXT("pl_gate_court")), FName(TEXT("pl_dawnglade_square")), FName(TEXT("pl_five_hands_fountain")), FName(TEXT("pl_market_row")) };

	// Gate Street through Gate Court's fountain: the Highcrown lane's points (agents/reports/HIGHCROWN.md, "The routes
	// round the fountain"; Tools/Highcrown/highcrown_layout.json, places.square.ways_round), 11 m out on either side.
	FBSAIRoadRound Court;
	Court.Road = TEXT("high_street");
	Court.Middle = FVector2D(88289.8, -38228.4);
	Court.Radius = 1600.f;
	Court.Leave = FVector2D(86729.9, -37872.6);
	Court.Join = FVector2D(89849.8, -38584.2);
	Court.SideA = { FVector2D(87358.5, -38813.8), FVector2D(87653.5, -39125.6), FVector2D(88045.2, -39300.8), FVector2D(88474.3, -39312.8), FVector2D(88875.2, -39159.7) };
	Court.SideB = { FVector2D(87704.5, -37297.1), FVector2D(88105.4, -37144.0), FVector2D(88534.4, -37155.9), FVector2D(88926.2, -37331.2), FVector2D(89221.1, -37643.0) };
	Court.HalfWidth = 200.f;
	RoadRounds.Add(Court);

	// light-005 (build 3.3, screenshot 69): a shut gate closes the second terrace's stair (Tools/Highcrown/
	// highcrown_layout.json, court.stair_gate, at 99907.7, -40877.8); Gate Street's routes end 2.5 m before it, on the
	// first terrace. The city above is closed in this build.
	FBSAIRoadEnd StairGate;
	StairGate.Road = TEXT("high_street");
	StairGate.At = FVector2D(99664.0, -40822.0);
	RoadEnds.Add(StairGate);

	FBSAIBasin CourtBasin;
	CourtBasin.Name = TEXT("Gate Court's fountain");
	CourtBasin.Middle = Court.Middle;
	CourtBasin.Radius = 310.f;
	Basins.Add(CourtBasin);

	// The towns' public places a viewer sees first (22 Nov 2026): how many are in each at any moment and what they do (BSAIPlayerTown.cpp).
	TownKinds = { FName(TEXT("square_regular")), FName(TEXT("new_arrival")), FName(TEXT("trader")), FName(TEXT("guild_recruiter")), FName(TEXT("afk_veteran")),
		FName(TEXT("sightseer")), FName(TEXT("city_visitor")), FName(TEXT("glider")), FName(TEXT("climber")) };
	auto Town = [this](const TCHAR* Place, float Radius, int32 Least, int32 Most, int32 Sitting, int32 Talking, int32 Crossing, int32 Riding,
		std::initializer_list<const TCHAR*> Through, FVector2D PartyAt, FVector2D At = FVector2D::ZeroVector)
	{
		FBSAITownPlace Row;
		Row.Place = FName(Place);
		Row.Radius = Radius;
		Row.At = At;
		Row.Least = Least;
		Row.Most = Most;
		Row.Sitting = Sitting;
		Row.Talking = Talking;
		Row.Crossing = Crossing;
		Row.Riding = Riding;
		for (const TCHAR* Word : Through)
		{
			Row.Through.Add(FName(Word));
		}
		Row.PartyAt = PartyAt;
		TownPlaces.Add(Row);
	};
	// Gate Court: its benches stand at its edge (28 m out); a party stands inside the gate, south of the gate road.
	Town(TEXT("pl_gate_court"), 3000.f, 9, 14, 3, 3, 2, 1, { TEXT("pl_west_gate"), TEXT("pl_gate_street"), TEXT("pl_open_wing"), TEXT("pl_blue_roof") }, FVector2D(86400.0, -36950.0));
	// Its people nearer its middle: seen from the gate the court looked thin, its people at the circle's edges (e4a).
	TownPlaces.Last().StandShare = 0.45f;
	TownPlaces.Last().TalkShare = 0.4f;
	Town(TEXT("pl_market_row"), 2000.f, 6, 12, 0, 2, 1, 0, { TEXT("pl_dawnglade_square"), TEXT("pl_softhammers_forge"), TEXT("pl_stream_bridge") }, FVector2D::ZeroVector);
	// Dawnglade's square, its fountain and benches in it.
	Town(TEXT("pl_dawnglade_square"), 2200.f, 10, 16, 3, 4, 2, 1, { TEXT("pl_sixth_chair"), TEXT("pl_bannerhouse"), TEXT("pl_stream_bridge"), TEXT("pl_softhammers_forge") }, FVector2D::ZeroVector);
	// The inn's front on the square's north side: before its door, where its keepers stand (npc_spots.json, y 49232),
	// 14 m round (10 m held too few of those before it, e3b).
	Town(TEXT("pl_sixth_chair"), 1400.f, 4, 8, 0, 2, 1, 0, { TEXT("pl_dawnglade_square"), TEXT("pl_market_row") }, FVector2D::ZeroVector, FVector2D(-138150.0, 50150.0));
}

// ------------------------------------------------------------------------------------------------ looks

// What the gear lane's +CrowdWear= rows put on him when his body comes into the world (UBSWornComponent::DressAsCrowd,
// GEAR10), read from the same rows with the same draw: two of one body and class, one in a cloak and one without, or in
// other colours, are not one look. Empty where the crowd is not dressed by the rows.
static FString CrowdWearWord(const FBSHeroIdentity& Who)
{
	const UBSWornSettings* Worn = UBSWornSettings::Get();
	if (!Worn->bDressCrowd || Who.Name.IsEmpty())
	{
		return FString();
	}
	auto Draw01 = [&Who](const FString& Word) { return static_cast<double>(FCrc::StrCrc32(*(Who.Name + TEXT("|") + Word))) / 4294967296.0; };
	const FBSWornColours* Guild = Worn->FindGuildColours(Who.Guild);
	const FBSWornColours* Free = Worn->FreeColours.Num() > 0
		? &Worn->FreeColours[FMath::Min(static_cast<int32>(Draw01(TEXT("colours")) * Worn->FreeColours.Num()), Worn->FreeColours.Num() - 1)] : nullptr;
	TArray<int32, TInlineAllocator<8>> Filled;
	FString Word;
	bool bDyed = false;
	for (const FBSCrowdWear& Row : Worn->CrowdWear)
	{
		const FBSWornLook* Look = Worn->FindLook(Row.ItemId);
		const int32 Slot = Look ? static_cast<int32>(Look->Slot) : INDEX_NONE;
		if (Slot == INDEX_NONE || Filled.Contains(Slot)
			|| (Row.Classes.Num() > 0 && !Row.Classes.Contains(Who.ClassId))
			|| (Row.Guilds.Num() > 0 && !Row.Guilds.Contains(Who.Guild))
			|| (Row.bGuildOnly && Who.Guild.IsEmpty())
			|| Draw01(Row.ItemId.ToString()) >= Row.Share)
		{
			continue;
		}
		Filled.Add(Slot);
		Word += TEXT(" ") + Row.ItemId.ToString();
		bDyed = bDyed || Row.bDye;
	}
	const FBSWornColours* Dye = bDyed ? (Guild ? Guild : Free) : nullptr;
	if (Dye)
	{
		Word += TEXT(" in ") + Dye->Guild;
	}
	return Word;
}

void UBSAIPlayerSubsystem::ReadLooks()
{
	const UBSGameSettings* Game = UBSGameSettings::Get();
	BodyNames.Reset();
	LookKeys.Reset();
	PlayerBodyId = INDEX_NONE;
	PlayerLookId = INDEX_NONE;
	PlayerMeshSeen = nullptr;
	PlayerGearSeen = NAME_None;
	NextPlayerLook = 0.0;
	CrowdBegan = Now;
	RiderWalkPlaceIds.Reset();
	for (const FName PlaceId : Settings->RiderWalkPlaces)
	{
		const int32 PlaceIndex = Graph.FindPlaceIndex(PlaceId);
		if (PlaceIndex != INDEX_NONE)
		{
			RiderWalkPlaceIds.AddUnique(PlaceIndex);
		}
	}
	for (FBSAIPlayer& P : Players)
	{
		const FBSHeroIdentity& Who = P.Entry.Identity;
		// The body the hero's own code will give him: his race's and sex's.
		const FBSHeroBody* Body = Game->FindHeroBody(Who.RaceId, Who.bFemale);
		P.BodyId = BodyNames.AddUnique(Body ? Body->Mesh.GetAssetName() : FString(TEXT("the default body")));
		// The weapon he carries (UBSWornComponent::ArmAsCrowd draws the same one) is part of his look, unless it is his
		// class's own start weapon, which a player holds too.
		const FName Weapon = UBSGearSettings::CrowdWeapon(this, Who);
		const FBSClassGear* Own = Game->FindGear(Who.ClassId);
		const FString WeaponWord = (Weapon.IsNone() || (Own && Own->MainHand.ItemId == Weapon)) ? FString() : TEXT("|") + Weapon.ToString();
		// And his shield (shields-001: ArmAsCrowd draws the same one), unless it is his class's own start shield.
		const FName Shield = UBSGearSettings::CrowdShield(this, Who);
		const FString ShieldWord = (Shield.IsNone() || (Own && Own->OffHand.ItemId == Shield)) ? FString() : TEXT("|") + Shield.ToString();
		P.LookId = LookKeys.AddUnique(TPair<int32, FName>(P.BodyId, FName(Who.ClassId.ToString() + CrowdWearWord(Who) + WeaponWord + ShieldWord)));

		P.Height = HeightFor(P.Entry);
		P.FaceTo = INDEX_NONE;
	}
}

void UBSAIPlayerSubsystem::ReadPlayerLook()
{
	if (Now < NextPlayerLook)
	{
		return;
	}
	NextPlayerLook = Now + 1.0;
	const ACharacter* Hero = PlayerHero.Get();
	const IBSHeroPawn* Body = Cast<IBSHeroPawn>(const_cast<ACharacter*>(Hero));
	if (!Hero || !Body || !Hero->GetMesh())
	{
		return;
	}
	USkeletalMesh* Mesh = Hero->GetMesh()->GetSkeletalMeshAsset();
	const FName Gear = Body->GetGearId();
	if (Mesh == PlayerMeshSeen.Get() && Gear == PlayerGearSeen && PlayerBodyId != INDEX_NONE)
	{
		return;
	}
	PlayerMeshSeen = Mesh;
	PlayerGearSeen = Gear;
	const int32 OldBody = PlayerBodyId;
	PlayerBodyId = BodyNames.AddUnique(Mesh ? Mesh->GetName() : FString(TEXT("the default body")));
	PlayerLookId = LookKeys.AddUnique(TPair<int32, FName>(PlayerBodyId, Gear));
	if (PlayerBodyId == OldBody || !Settings->bVariedCrowd || !bRunning)
	{
		return;
	}

	// The player wears another body than a second ago (the game began, he chose another class): whoever wears it too
	// and is out of his sight goes quietly and another comes in his place; one he can see leaves as anyone leaves.
	TArray<int32, TInlineAllocator<16>> Quiet;
	for (FBSAIPlayer& P : Players)
	{
		if (!P.bOnline || P.BodyId != PlayerBodyId || P.bInPlayerParty || P.Id == PendingInvite || P.Id == PendingGuildInvite || P.Activity == EBSAIActivity::LoggingOut)
		{
			continue;
		}
		if (!P.HasBody() || Now - CrowdBegan < 20.0)
		{
			Quiet.Add(P.Id);
		}
		else
		{
			BeginLogout(P);
			++CrowdTwinsSentHome;
		}
	}
	for (int32 Id : Quiet)
	{
		FinishLogout(Players[Id], true);
		Players[Id].bHasLastPos = false;
		++CrowdTwinsSentHome;
		const int32 Comer = PickLogin();
		if (Comer != INDEX_NONE)
		{
			Login(Players[Comer], true);
		}
	}
	if (Quiet.Num() > 0 || CrowdTwinsSentHome > 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("AI crowd: the player wears %s; %d AI players in that body went and others came (%d quietly, out of his sight)"),
			*BodyNames[PlayerBodyId], CrowdTwinsSentHome, Quiet.Num());
	}
}

void UBSAIPlayerSubsystem::CountInTally(const FBSAIPlayer& P, FBSAICrowdTally& Tally) const
{
	auto Bump = [](TArray<int32>& Counts, int32 Index)
	{
		if (Index >= 0)
		{
			if (!Counts.IsValidIndex(Index))
			{
				Counts.SetNumZeroed(Index + 1);
			}
			++Counts[Index];
		}
	};
	Bump(Tally.Looks, P.LookId);
	Bump(Tally.Bodies, P.BodyId);
	Bump(Tally.LooksByKind.FindOrAdd(P.Entry.Archetype), P.LookId);
	Bump(Tally.BodiesByKind.FindOrAdd(P.Entry.Archetype), P.BodyId);
	++Tally.Peoples.FindOrAdd(GetTypeHash(P.Entry.Identity.RaceId) * 2u + (P.Entry.Identity.bFemale ? 1u : 0u));
	++Tally.Classes.FindOrAdd(P.Entry.Identity.ClassId);
	++Tally.Chosen;
}

float UBSAIPlayerSubsystem::VariedScore(const FBSAIPlayer& P, const FBSAICrowdTally& Tally) const
{
	auto Count = [](const TArray<int32>& Counts, int32 Index) { return Counts.IsValidIndex(Index) ? Counts[Index] : 0; };
	float Score = 0.f;
	// Never the player's body where another of the kind is to be had: more than any count of looks can add (130 heroes
	// at 30 + 8 + 6 + 2 points each stay far below it).
	if (P.BodyId == PlayerBodyId && PlayerBodyId != INDEX_NONE)
	{
		Score += 1.e6f;
	}
	// Those of one kind share their places (a routine is a kind's): there a second of one look weighs most.
	if (const TArray<int32>* Looks = Tally.LooksByKind.Find(P.Entry.Archetype))
	{
		Score += 30.f * Count(*Looks, P.LookId);
	}
	if (const TArray<int32>* Bodies = Tally.BodiesByKind.Find(P.Entry.Archetype))
	{
		Score += 8.f * Count(*Bodies, P.BodyId);
	}
	Score += 6.f * Count(Tally.Looks, P.LookId) + 2.f * Count(Tally.Bodies, P.BodyId);
	// A spread of peoples, sexes and classes over the whole crowd.
	Score += 0.8f * Tally.Peoples.FindRef(GetTypeHash(P.Entry.Identity.RaceId) * 2u + (P.Entry.Identity.bFemale ? 1u : 0u));
	Score += 0.4f * Tally.Classes.FindRef(P.Entry.Identity.ClassId);
	return Score;
}

int32 UBSAIPlayerSubsystem::TakeVaried(TArray<int32>& Candidates, FBSAICrowdTally& Tally)
{
	if (Candidates.Num() == 0)
	{
		return INDEX_NONE;
	}
	int32 Best = 0;
	if (Settings->bVariedCrowd)
	{
		float BestScore = TNumericLimits<float>::Max();
		for (int32 Index = 0; Index < Candidates.Num(); ++Index)
		{
			const float Score = VariedScore(Players[Candidates[Index]], Tally) + Random.FRand();
			if (Score < BestScore)
			{
				BestScore = Score;
				Best = Index;
			}
		}
	}
	else
	{
		Best = Candidates.Num() - 1;   // as before: the list is shuffled
	}
	const int32 Id = Candidates[Best];
	Candidates.RemoveAtSwap(Best, EAllowShrinking::No);
	CountInTally(Players[Id], Tally);
	return Id;
}

FVector UBSAIPlayerSubsystem::StandPointOf(const FBSAIPlayer& P) const
{
	return (P.Phase == 1 && P.Move == EBSAIMove::Path) ? P.Target : P.Pos;
}

bool UBSAIPlayerSubsystem::TwinNear(const FBSAIPlayer& P, const FVector& Point, bool bBodyToo) const
{
	const double Twin = FMath::Square(static_cast<double>(Settings->TwinRadius));
	const double SameBody = FMath::Square(static_cast<double>(Settings->SameBodyRadius));
	// The player counts as one of them: nobody in his body goes to stand near him.
	if (bHasPlayer && P.BodyId == PlayerBodyId && FVector::DistSquared2D(PlayerPos, Point) < FMath::Square(static_cast<double>(Settings->PlayerTwinRadius)))
	{
		return true;
	}
	for (const FBSAIPlayer& Other : Players)
	{
		if (!Other.bOnline || Other.Id == P.Id || Other.BodyId != P.BodyId || Other.Activity == EBSAIActivity::LoggingOut)
		{
			continue;
		}
		const double Distance = FVector::DistSquared2D(StandPointOf(Other), Point);
		if ((Other.LookId == P.LookId && Distance < Twin) || (bBodyToo && Distance < SameBody))
		{
			return true;
		}
	}
	return false;
}

bool UBSAIPlayerSubsystem::LookAmong(const FBSAIPlayer& P, const TArray<int32>& Ids) const
{
	for (int32 Id : Ids)
	{
		if (Players.IsValidIndex(Id) && Id != P.Id && Players[Id].LookId == P.LookId)
		{
			return true;
		}
	}
	return false;
}

int32 UBSAIPlayerSubsystem::FindVariedSpot(const FBSAIPlayer& P, int32& InOutPlace, FName Kind)
{
	if (!Settings->bVariedCrowd || !Graph.Places.IsValidIndex(InOutPlace))
	{
		return Graph.FindFreeSpot(InOutPlace, Kind, Random);
	}
	auto Collect = [this, &P](int32 PlaceIndex, FName WantedKind, TArray<int32, TInlineAllocator<32>>& OutFree, TArray<int32, TInlineAllocator<32>>& OutGood)
	{
		for (int32 SpotIndex : Graph.Places[PlaceIndex].Spots)
		{
			const FBSRouteSpot& Spot = Graph.Spots[SpotIndex];
			if (Spot.IsFree() && (WantedKind.IsNone() || Spot.Kind == WantedKind))
			{
				OutFree.Add(SpotIndex);
				if (!TwinNear(P, Spot.Pos))
				{
					OutGood.Add(SpotIndex);
				}
			}
		}
	};
	TArray<int32, TInlineAllocator<32>> Free;
	TArray<int32, TInlineAllocator<32>> Good;
	Collect(InOutPlace, Kind, Free, Good);
	if (Free.Num() == 0)
	{
		return INDEX_NONE;
	}
	if (Good.Num() > 0)
	{
		CrowdSpotsMoved += (Good.Num() < Free.Num()) ? 1 : 0;
		return Good[Random.RandRange(0, Good.Num() - 1)];
	}

	// Every free point of the place has his twin near: a place near by, its points of the same kind first, then where anyone may stand.
	const FVector Centre = Graph.Places[InOutPlace].Centre;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const FName Wanted = Pass == 0 ? Kind : CrowdKindIdle;
		if (Pass == 1 && Kind == CrowdKindIdle)
		{
			break;
		}
		int32 BestPlace = INDEX_NONE;
		double BestDistance = FMath::Square(static_cast<double>(Settings->TwinOtherPlaceReach));
		TArray<int32, TInlineAllocator<32>> BestGood;
		for (int32 Index = 0; Index < Graph.Places.Num(); ++Index)
		{
			const double Distance = FVector::DistSquared2D(Graph.Places[Index].Centre, Centre);
			if (Index == InOutPlace || Distance >= BestDistance || FMath::Abs(Graph.Places[Index].Centre.Z - Centre.Z) > 600.0)
			{
				continue;
			}
			TArray<int32, TInlineAllocator<32>> OtherFree;
			TArray<int32, TInlineAllocator<32>> OtherGood;
			Collect(Index, Wanted, OtherFree, OtherGood);
			if (OtherGood.Num() > 0)
			{
				BestPlace = Index;
				BestDistance = Distance;
				BestGood = OtherGood;
			}
		}
		if (BestPlace != INDEX_NONE)
		{
			InOutPlace = BestPlace;
			++CrowdSpotsOtherPlace;
			return BestGood[Random.RandRange(0, BestGood.Num() - 1)];
		}
	}

	// No other point is to be had: the one of this place furthest from anyone of his look.
	int32 Furthest = Free[0];
	double FurthestDistance = -1.0;
	for (int32 SpotIndex : Free)
	{
		double Nearest = TNumericLimits<double>::Max();
		// (One in the player's body keeps away from the player too.)
		if (bHasPlayer && P.BodyId == PlayerBodyId && PlayerBodyId != INDEX_NONE)
		{
			Nearest = FVector::DistSquared2D(PlayerPos, Graph.Spots[SpotIndex].Pos);
		}
		for (const FBSAIPlayer& Other : Players)
		{
			if (Other.bOnline && Other.Id != P.Id && Other.LookId == P.LookId)
			{
				Nearest = FMath::Min(Nearest, FVector::DistSquared2D(StandPointOf(Other), Graph.Spots[SpotIndex].Pos));
			}
		}
		if (Nearest > FurthestDistance)
		{
			FurthestDistance = Nearest;
			Furthest = SpotIndex;
		}
	}
	++CrowdSpotsNoChoice;
	return Furthest;
}

FString UBSAIPlayerSubsystem::DoingText(const FBSAIPlayer& P) const
{
	const FName SpotKind = Graph.Spots.IsValidIndex(P.Spot) ? Graph.Spots[P.Spot].Kind : NAME_None;
	return FString::Printf(TEXT("%s %s%s%s%s%s"), *P.Entry.Archetype.ToString(), P.Word.IsNone() ? *UEnum::GetValueAsString(P.Activity).RightChop(15) : *P.Word.ToString(),
		SpotKind.IsNone() ? TEXT("") : TEXT(" at "), SpotKind.IsNone() ? TEXT("") : *SpotKind.ToString(),
		LevelSeats.IsValidIndex(P.Seat) ? TEXT(", on a seat") : (P.Gathering != INDEX_NONE ? TEXT(", in a circle") : TEXT("")),
		Parties.IsValidIndex(P.Party) ? (Parties[P.Party].Leader == P.Id ? TEXT(", leads a party") : TEXT(", in a party")) : TEXT(""));
}

// His travel reaches the point he claimed: a way to it (his point no further from it than a push off a wall), or he is
// there at once. Not when no way leads there or the way ends short of it at a wall (the reviewer's read of E4, finding 2).
static bool TravelReaches(const FBSAIPlayer& P, const FVector& Claimed, float ArriveRadius)
{
	// Where his way really ends, with its height, against the point as it was claimed (a way cut short at a wall ends
	// there, and can move a spot to where it ends; a point on another level, a deck over it, is not this one); or he is
	// there already (the reviewer's read of E5, finding 4: the way's kind and his point were taken on trust).
	if (P.Move == EBSAIMove::Path && P.Path.IsValid())
	{
		const FVector& End = P.Path.Points.Last().Pos;
		return FVector::DistSquared2D(End, Claimed) <= FMath::Square(3.0 * ArriveRadius) && FMath::Abs(End.Z - Claimed.Z) <= 300.0;
	}
	// (One who stands there already: at the claim's height as well, as a way's end is; the reviewer's read of E6,
	// finding 4: he passed at any height.)
	return P.Move == EBSAIMove::None && FVector::DistSquared2D(P.Pos, Claimed) < FMath::Square(static_cast<double>(ArriveRadius)) && FMath::Abs(P.Pos.Z - Claimed.Z) <= 300.0;
}

bool UBSAIPlayerSubsystem::MoveFromTwin(FBSAIPlayer& P)
{
	// One who comes to stand at a point of a place (not a seat, a circle, a follower, a roam point, a glide).
	static const FName KindIdleHere(TEXT("idle"));
	if (!Settings->bVariedCrowd || P.TwinMoves > 0 || P.bGliding || P.bInPlayerParty || P.Gathering != INDEX_NONE || LevelSeats.IsValidIndex(P.Seat)
		|| P.Activity == EBSAIActivity::Roam || P.Activity == EBSAIActivity::Follow || P.Activity == EBSAIActivity::LoggingOut || !Graph.Places.IsValidIndex(P.Area))
	{
		return false;
	}
	// The one of his look who stands, or will stand, nearest within the twin radius of where he stands now.
	const FBSAIPlayer* Twin = nullptr;
	double Nearest = FMath::Square(static_cast<double>(Settings->TwinRadius));
	for (const FBSAIPlayer& Other : Players)
	{
		if (Other.bOnline && Other.Id != P.Id && Other.LookId == P.LookId && Other.Activity != EBSAIActivity::LoggingOut)
		{
			const double Distance = FVector::DistSquared2D(StandPointOf(Other), P.Pos);
			if (Distance < Nearest)
			{
				Nearest = Distance;
				Twin = &Other;
			}
		}
	}
	if (!Twin)
	{
		return false;
	}
	// Another point of the same kind clear of him, at this place or one near by; his own is held while he chooses.
	P.TwinMoves = 1;
	const int32 Old = P.Spot;
	const FName Kind = Graph.Spots.IsValidIndex(Old) ? Graph.Spots[Old].Kind : KindIdleHere;
	int32 Place = P.Area;
	const int32 New = FindVariedSpot(P, Place, Kind);
	// (A point of another kind, the search's last offer, is no place for what he does.)
	if (New == INDEX_NONE || New == Old || Graph.Spots[New].Kind != Kind || TwinNear(P, Graph.Spots[New].Pos))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("AI crowd: %s (%s) stands %.1f m from %s of his look (%s); no point clear of him is free, he stays"),
			*P.Entry.Identity.Name, *DoingText(P), FMath::Sqrt(Nearest) / 100.0, *Twin->Entry.Identity.Name, *DoingText(*Twin));
		return false;
	}
	// The new point is his once a way reaches it: his old one, his place, his facing and his point are kept until then.
	const int32 OldArea = P.Area;
	const float OldYaw = P.SpotYaw;
	const FVector OldTarget = P.Target;
	const uint8 OldPhase = P.Phase;
	const bool bOldArrived = P.bArrived;
	const bool bHeldOld = Graph.Spots.IsValidIndex(Old) && Graph.Spots[Old].User == P.Id;
	FBSRouteSpot& Spot = Graph.Spots[New];
	// (The point as it was: a way cut short moves a spot to where it ends.)
	const FVector Claimed = Spot.Pos;
	Spot.User = P.Id;
	P.Spot = New;
	P.Area = Place;
	P.SpotYaw = Spot.Yaw;
	P.TrialClaimed = Claimed;
	P.TrialSpot = New;
	P.TrialOldSpot = Old;
	P.TrialOldArea = OldArea;
	P.TrialOldYaw = OldYaw;
	P.TrialOldTarget = OldTarget;
	P.TrialOldPhase = OldPhase;
	P.bTrialOldArrived = bOldArrived;
	P.bTrialHeldOld = bHeldOld;
	P.TrialTwin = Twin->Id;
	P.TrialTwinDistance = FMath::Sqrt(Nearest);
	// Whether a way reaches it decides the move. While the thinking is spread, a search for that way may go on over frames:
	// then the choice waits with him, and EndTwinMove decides it when the way is known (fx-next-10dec).
	StartTravel(P, Claimed, true);
	if (P.bWayPending)
	{
		P.TrialKind = 1;
		++TrialsWaited;
		return true;
	}
	return EndTwinMove(P);
}

bool UBSAIPlayerSubsystem::EndTwinMove(FBSAIPlayer& P, bool bQuiet)
{
	P.TrialKind = 0;
	const FString TwinName = Players.IsValidIndex(P.TrialTwin) ? Players[P.TrialTwin].Entry.Identity.Name : FString();
	const FString TwinDoing = Players.IsValidIndex(P.TrialTwin) ? DoingText(Players[P.TrialTwin]) : FString();
	// (The move is his only while the new spot is still his current one and still his: one given him, or taken from him,
	// while his way was searched over frames, makes it none of his, whatever way leads there; the judge's fourth read. At
	// once both always hold.)
	const bool bStill = P.Spot == P.TrialSpot;
	const bool bSpotHis = Graph.Spots.IsValidIndex(P.TrialSpot) && Graph.Spots[P.TrialSpot].User == P.Id;
	if (!bStill || !bSpotHis || !TravelReaches(P, P.TrialClaimed, Settings->ArriveRadius))
	{
		// All of it as it was, his way and his phase with it (the reviewer's read of E5, finding 4): the spot where it was,
		// his own point, place and facing, and he is where he arrived.
		// (Only a spot still his: one that is not, he never changed.)
		if (bSpotHis)
		{
			// (Put back where it was when claimed, if a way cut short moved it: as that move, it is looked at when free where its place has a
			// flood; the judge's sixth read.)
			if (!Graph.Spots[P.TrialSpot].Pos.Equals(P.TrialClaimed, 0.1))
			{
				MoveHeldSpot(P.TrialSpot, P.TrialClaimed);
			}
			Graph.Spots[P.TrialSpot].User = INDEX_NONE;
		}
		// Only what still belongs to the choice is put back (the judge's third read): a spot he has had since is his, and
		// stays. His old spot again if it is still his; or, when he never held it, if nobody has taken it meanwhile. One
		// that went to another while his way was searched over frames stays that one's, and he has none. With another
		// spot since, the old one he held for the choice is let go (the judge's fourth read).
		if (bStill)
		{
			const bool bOld = Graph.Spots.IsValidIndex(P.TrialOldSpot);
			const int32 OldUser = bOld ? Graph.Spots[P.TrialOldSpot].User : INDEX_NONE;
			const bool bOldStillHis = bOld && (OldUser == P.Id || (!P.bTrialHeldOld && OldUser == INDEX_NONE && !Graph.Spots[P.TrialOldSpot].bWaits));
			P.Spot = bOldStillHis ? P.TrialOldSpot : INDEX_NONE;
		}
		else if (P.bTrialHeldOld && Graph.Spots.IsValidIndex(P.TrialOldSpot) && P.Spot != P.TrialOldSpot && Graph.Spots[P.TrialOldSpot].User == P.Id)
		{
			Graph.Spots[P.TrialOldSpot].User = INDEX_NONE;
		}
		if (bStill && !bQuiet)
		{
			P.Area = P.TrialOldArea;
			P.SpotYaw = P.TrialOldYaw;
			P.Target = P.TrialOldTarget;
			P.Path.Reset();
			P.Move = EBSAIMove::None;
			P.Phase = P.TrialOldPhase;
			P.bArrived = P.bTrialOldArrived;
		}
		else
		{
			TurnFromRejectedWay(P);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("AI crowd: %s (%s) stands %.1f m from %s of his look (%s); no way leads to the point clear of him, he stays"),
			*P.Entry.Identity.Name, *DoingText(P), P.TrialTwinDistance / 100.0, *TwinName, *TwinDoing);
		return false;
	}
	if (P.bTrialHeldOld && Graph.Spots.IsValidIndex(P.TrialOldSpot) && Graph.Spots[P.TrialOldSpot].User == P.Id)
	{
		Graph.Spots[P.TrialOldSpot].User = INDEX_NONE;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("AI crowd: %s (%s) came to stand %.1f m from %s of his look (%s): he goes on to another point of %s"),
		*P.Entry.Identity.Name, *DoingText(P), P.TrialTwinDistance / 100.0, *TwinName, *TwinDoing,
		Graph.Places.IsValidIndex(P.Area) ? *Graph.Places[P.Area].Id.ToString() : TEXT("?"));
	++CrowdTwinMoves;
	return true;
}

void UBSAIPlayerSubsystem::TurnFromRejectedWay(FBSAIPlayer& P)
{
	// Only after a wait (at once a choice is never quiet, and its spot is always his current one): the way the wake set him
	// on leads to no spot of his, so he does not walk it. He stops where he stands, and turns from it as the town turns one
	// from his way, to his doing's next step (the judge's fourth read).
	P.Path.Reset();
	P.Move = EBSAIMove::None;
	P.Target = P.Pos;
	P.bArrived = false;
	if (P.Phase == 1)
	{
		P.Phase = 0;
	}
}

// The places a viewer looks at first, where two of one look standing near each other are seen (the check counts them there).
static const TCHAR* const CrowdNamedPlaces[] = { TEXT("pl_five_hands_fountain"), TEXT("pl_dawnglade_square"), TEXT("pl_market_row"), TEXT("pl_gate_court"), TEXT("pl_sixth_chair"), TEXT("pl_rimside_camp") };

// Two of one look who stand within the twin radius of each other at a named place are sent apart (piece E4). Points,
// circles and seats are chosen clear of a twin when they are chosen, but each choice sees only where the others stand at
// that moment, and the town's circles drew those who stood about together afterwards (e3b: two archer women of one look
// 12 and 13 m apart, each in a circle, at the square and at the inn). One of the two goes elsewhere: never one on a seat,
// in a party or with the player; one asked by the town before one on his own day (the town asks another, of another look first).
void UBSAIPlayerSubsystem::SendTwinsApart()
{
	if (!Settings->bVariedCrowd)
	{
		return;
	}
	TArray<int32, TInlineAllocator<8>> Named;
	for (const TCHAR* PlaceName : CrowdNamedPlaces)
	{
		const int32 PlaceIndex = Graph.FindPlaceIndex(FName(PlaceName));
		if (PlaceIndex != INDEX_NONE)
		{
			Named.Add(PlaceIndex);
		}
	}
	auto Stands = [](const FBSAIPlayer& P) { return P.bOnline && P.Activity != EBSAIActivity::LoggingOut && P.Phase == 2 && P.Move == EBSAIMove::None; };
	auto MayGo = [this](const FBSAIPlayer& P)
	{
		return P.Party == INDEX_NONE && !P.bInPlayerParty && !P.bGliding && !LevelSeats.IsValidIndex(P.Seat) && P.Pose != EBSAIPose::Sitting && !IsHeldByTest(P.Id);
	};
	TArray<int32, TInlineAllocator<96>> Standing;
	for (const FBSAIPlayer& P : Players)
	{
		if (Stands(P))
		{
			Standing.Add(P.Id);
		}
	}
	const double Twin = FMath::Square(static_cast<double>(Settings->TwinRadius));
	for (int32 A = 0; A < Standing.Num(); ++A)
	{
		for (int32 B = A + 1; B < Standing.Num(); ++B)
		{
			FBSAIPlayer& First = Players[Standing[A]];
			FBSAIPlayer& Second = Players[Standing[B]];
			if (First.LookId != Second.LookId || !Stands(First) || !Stands(Second) || (!Named.Contains(First.Area) && !Named.Contains(Second.Area)))
			{
				continue;
			}
			const double Distance = FVector::DistSquared2D(First.Pos, Second.Pos);
			const bool bFirst = MayGo(First);
			const bool bSecond = MayGo(Second);
			if (Distance >= Twin || (!bFirst && !bSecond))
			{
				continue;   // both sit or are in parties: seats and parties are chosen clear of a twin, and he goes on when it ends
			}
			FBSAIPlayer& Goes = (bFirst && (!bSecond || (First.Town != INDEX_NONE && Second.Town == INDEX_NONE))) ? First : Second;
			const FBSAIPlayer& Stays = (&Goes == &First) ? Second : First;
			UE_LOG(LogBrokenSky, Display, TEXT("AI crowd: %s (%s) stood %.1f m from %s of his look (%s) at %s: he goes elsewhere"),
				*Goes.Entry.Identity.Name, *DoingText(Goes), FMath::Sqrt(Distance) / 100.0, *Stays.Entry.Identity.Name, *DoingText(Stays),
				Graph.Places.IsValidIndex(Goes.Area) ? *Graph.Places[Goes.Area].Id.ToString() : TEXT("?"));
			if (Goes.Town != INDEX_NONE)
			{
				Goes.TownUntil = Now;   // his while at the place is over; it asks another
			}
			++CrowdTwinsSentApart;
			NextStep(Goes);
		}
	}
}

// ------------------------------------------------------------------------------------------------ faces, not backs

void UBSAIPlayerSubsystem::ChooseFacing(FBSAIPlayer& P)
{
	P.FaceTo = INDEX_NONE;
	if (!Settings->bFaces || P.Pose != EBSAIPose::Standing || P.Gathering != INDEX_NONE || LevelSeats.IsValidIndex(P.Seat) || P.Activity == EBSAIActivity::LoggingOut)
	{
		return;
	}
	const FName SpotKind = Graph.Spots.IsValidIndex(P.Spot) ? Graph.Spots[P.Spot].Kind : NAME_None;
	static const FName WordSell(TEXT("sell"));
	if (SpotKeepsFacing(SpotKind) || P.Word == WordSell)
	{
		return;
	}

	// Somebody who stands near: he turns to him, and that one to him if he is turned to nobody. A third looks at the two.
	auto StandsAbout = [this](const FBSAIPlayer& Other)
	{
		return Other.bOnline && Other.Phase == 2 && Other.Move == EBSAIMove::None && Other.Pose == EBSAIPose::Standing && Other.Gathering == INDEX_NONE
			&& !LevelSeats.IsValidIndex(Other.Seat) && Other.Activity != EBSAIActivity::LoggingOut && Other.Activity != EBSAIActivity::Follow;
	};
	int32 Best = INDEX_NONE;
	double BestDistance = FMath::Square(static_cast<double>(Settings->GroupReach));
	for (const FBSAIPlayer& Other : Players)
	{
		if (Other.Id == P.Id || !StandsAbout(Other) || FMath::Abs(Other.Pos.Z - P.Pos.Z) > 150.0)
		{
			continue;
		}
		const double Distance = FVector::DistSquared2D(Other.Pos, P.Pos);
		if (Distance >= BestDistance || Distance < FMath::Square(60.0))
		{
			continue;
		}
		// How many are turned to each other with him already.
		int32 Group = 1 + (Other.FaceTo != INDEX_NONE ? 1 : 0);
		for (const FBSAIPlayer& Third : Players)
		{
			Group += (Third.bOnline && Third.Id != P.Id && Third.Id != Other.FaceTo && Third.FaceTo == Other.Id) ? 1 : 0;
		}
		if (Group >= Settings->GroupMost)
		{
			continue;
		}
		Best = Other.Id;
		BestDistance = Distance;
	}
	if (Best != INDEX_NONE)
	{
		FBSAIPlayer& Other = Players[Best];
		FVector Middle = Other.Pos;
		if (Players.IsValidIndex(Other.FaceTo) && Other.FaceTo != P.Id && StandsAbout(Players[Other.FaceTo]))
		{
			Middle = (Other.Pos + Players[Other.FaceTo].Pos) * 0.5;
		}
		P.FaceTo = Other.Id;
		P.SpotYaw = CrowdYawOf(Middle - P.Pos);
		P.TargetYaw = P.SpotYaw;
		const FName OtherKind = Graph.Spots.IsValidIndex(Other.Spot) ? Graph.Spots[Other.Spot].Kind : NAME_None;
		if (Other.FaceTo == INDEX_NONE && !SpotKeepsFacing(OtherKind) && Other.Word != WordSell && !Other.bStayMounted)
		{
			Other.FaceTo = P.Id;
			Other.SpotYaw = CrowdYawOf(P.Pos - Other.Pos);
			Other.TargetYaw = Other.SpotYaw;
			Other.NextFidget = Now + Random.FRandRange(5.f, 14.f);
		}
		++CrowdFacePairs;
		return;
	}

	// Alone at a landmark's foot (the fountain): most look out over the square, the rest at the landmark.
	static const FName KindLandmark(TEXT("landmark"));
	if (Graph.Places.IsValidIndex(P.Area) && Graph.Places[P.Area].Kind == KindLandmark)
	{
		const FVector Out = P.Pos - Graph.Places[P.Area].Centre;
		if (Out.SizeSquared2D() > FMath::Square(80.0))
		{
			const bool bLookOut = ShareOfId(P.Entry.DesignId, TEXT("lookout")) < Settings->LookOutShare;
			P.SpotYaw = FRotator::NormalizeAxis(CrowdYawOf(Out) + (bLookOut ? 0.f : 180.f) + Random.FRandRange(-35.f, 35.f));
			P.TargetYaw = P.SpotYaw;
		}
	}
	TurnFromBack(P);
}

bool UBSAIPlayerSubsystem::TurnFromBack(FBSAIPlayer& P)
{
	if (!Settings->bFaces || !bHasPlayer || P.FaceTo != INDEX_NONE || P.Pose != EBSAIPose::Standing || P.bInPlayerParty || P.Gathering != INDEX_NONE
		|| LevelSeats.IsValidIndex(P.Seat) || SpotKeepsFacing(Graph.Spots.IsValidIndex(P.Spot) ? Graph.Spots[P.Spot].Kind : NAME_None))
	{
		return false;
	}
	const FVector ToPlayer = PlayerPos - P.Pos;
	const double Distance = ToPlayer.Size2D();
	if (Distance > Settings->FaceTurnReach || Distance < 150.0)
	{
		return false;
	}
	const float Way = CrowdYawOf(ToPlayer);
	const float Off = FRotator::NormalizeAxis(P.SpotYaw - Way);
	if (FMath::Abs(Off) <= 120.f || Random.FRand() > Settings->FaceTurnChance)
	{
		return false;
	}
	// A profile or three quarters of a face, on the side he is turned to already (the shorter turn).
	P.SpotYaw = FRotator::NormalizeAxis(Way + (Off > 0.f ? 1.f : -1.f) * Random.FRandRange(35.f, 95.f));
	P.TargetYaw = P.SpotYaw;
	++CrowdFaceTurns;
	return true;
}

void UBSAIPlayerSubsystem::FaceListener(FBSAIPlayer& P)
{
	if (!Settings->bFaces || !P.HasBody() || P.Phase != 2 || P.Move != EBSAIMove::None || P.Gathering != INDEX_NONE || Now < P.LookUntil)
	{
		return;
	}
	int32 Best = INDEX_NONE;
	double BestDistance = FMath::Square(static_cast<double>(Settings->TalkReach));
	for (const FBSAIPlayer& Other : Players)
	{
		if (!Other.bOnline || Other.Id == P.Id || !Other.HasBody() || Other.Move != EBSAIMove::None || FMath::Abs(Other.Pos.Z - P.Pos.Z) > 150.0)
		{
			continue;
		}
		// Whom he is turned to already hears him first.
		const double Distance = FVector::DistSquared2D(Other.Pos, P.Pos) * (Other.Id == P.FaceTo ? 0.25 : 1.0);
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = Other.Id;
		}
	}
	if (Best == INDEX_NONE)
	{
		return;
	}
	FBSAIPlayer& Other = Players[Best];
	P.LookAt = Other.Pos + FVector(0.f, 0.f, 160.f);
	P.LookUntil = Now + Settings->TalkTurnSeconds;
	P.bFaceLook = (P.Pose == EBSAIPose::Standing && !P.bStayMounted);
	if (ABSHeroCharacter* Hero = P.Hero.Get())
	{
		Hero->SetLookAt(P.LookAt);
	}
	if (Now >= Other.LookUntil)
	{
		// The listener's head turns; his body stays as it stands.
		Other.LookAt = P.Pos + FVector(0.f, 0.f, 160.f);
		Other.LookUntil = Now + Settings->TalkTurnSeconds;
		Other.bFaceLook = false;
		if (ABSHeroCharacter* Hero = Other.Hero.Get())
		{
			Hero->SetLookAt(Other.LookAt);
		}
	}
	++CrowdTalkTurns;
}

// ------------------------------------------------------------------------------------------------ a body's own height and colours

float UBSAIPlayerSubsystem::HeightFor(const FBSAIRosterEntry& Entry) const
{
	float Min = 1.f - Settings->HeightSpread;
	float Max = 1.f + Settings->HeightSpread;
	const FString Race = PlainWord(Entry.Identity.RaceId.ToString());
	for (const FBSAIHeightRange& Row : Settings->HeightRanges)
	{
		if (PlainWord(Row.Race) == Race)
		{
			Min = Row.Min;
			Max = FMath::Max(Row.Max, Row.Min);
		}
	}
	return FMath::Lerp(Min, Max, ShareOfId(Entry.DesignId, TEXT("height")));
}

void UBSAIPlayerSubsystem::DressBody(FBSAIPlayer& P, ABSHeroCharacter* Hero)
{
	USkeletalMeshComponent* Mesh = Hero ? Hero->GetMesh() : nullptr;
	if (!Mesh || !Settings->bVariedCrowd)
	{
		return;
	}
	++CrowdDressed;

	// His own height: the mesh alone, about its feet (the capsule, the camera and the mount under him keep their size).
	if (ABSAIPlayerController* Controller = P.Controller.Get())
	{
		Controller->BodyHeight = P.Height;
	}
	DressMesh(Mesh, P.Entry, P.Height);

	// What he wears over the body (a tabard, a cloak, gloves) and in which colours is the gear lane's: its +CrowdWear=
	// rows dress every AI player when his body comes into the world (UBSWornComponent::DressAsCrowd, GEAR10).
}

void UBSAIPlayerSubsystem::DressMesh(USkeletalMeshComponent* Mesh, const FBSAIRosterEntry& Entry, float Height) const
{
	// (Also a joined client's, for a body the server sent: the same data and the same draws, BSAIPlayerOnline.cpp.)
	if (!FMath::IsNearlyEqual(Height, 1.f))
	{
		Mesh->SetRelativeScale3D(FVector(UBSGameSettings::Get()->HeroMeshScale * Height));
	}

	// His own colours as primitive data on the body: nothing is made for him, and a material that reads none of it draws as before.
	const int32 At = Settings->PersonDataIndex;
	if (At >= 0)
	{
		const FName Id = Entry.DesignId;
		const float Spread = Settings->PersonTintSpread;
		const float Value = 1.f + Spread * (ShareOfId(Id, TEXT("value")) * 2.f - 1.f);
		const float Warm = Spread * 0.6f * (ShareOfId(Id, TEXT("warm")) * 2.f - 1.f);
		Mesh->SetCustomPrimitiveDataVector4(At, FVector4(Value * (1.f + Warm), Value, Value * (1.f - Warm), 1.0));

		// Hair: a natural colour of his people's range; skin: a tone round his body's own.
		static const FLinearColor Hair[] = {
			Srgb(236, 222, 170), Srgb(214, 178, 96), Srgb(168, 108, 52), Srgb(112, 70, 38), Srgb(62, 42, 30), Srgb(28, 26, 30),
			Srgb(164, 60, 34), Srgb(196, 196, 204), Srgb(240, 240, 244), Srgb(92, 96, 128) };
		const FString Race = PlainWord(Entry.Identity.RaceId.ToString());
		int32 First = 0;
		int32 Count = 8;   // humans: anything natural
		if (Race.Contains(TEXT("light"))) { First = 0; Count = 4; }          // fair to chestnut
		else if (Race.Contains(TEXT("dark"))) { First = 7; Count = 3; }      // silver, white, slate
		else if (Race.Contains(TEXT("orc"))) { First = 3; Count = 4; }       // brown, black, red
		else if (Race.Contains(TEXT("draconid"))) { First = 5; Count = 5; }  // crest: black, rust, grey, white, slate
		const FLinearColor Lock = Hair[First + FMath::Min(static_cast<int32>(ShareOfId(Id, TEXT("hair")) * Count), Count - 1)];
		Mesh->SetCustomPrimitiveDataVector4(At + 4, FVector4(Lock.R, Lock.G, Lock.B, 1.0));
		const float Tone = FMath::Lerp(0.82f, 1.1f, ShareOfId(Id, TEXT("skin")));
		const float Blush = 0.05f * (ShareOfId(Id, TEXT("blush")) * 2.f - 1.f);
		Mesh->SetCustomPrimitiveDataVector4(At + 8, FVector4(Tone * (1.f + Blush), Tone, Tone * (1.f - Blush), 1.0));
	}
}

// ------------------------------------------------------------------------------------------------ the counts and the checks

int32 UBSAIPlayerSubsystem::LogCrowdLooks(bool bExpect, const FString& Label)
{
	const auto& Named = CrowdNamedPlaces;
	const double Twin = FMath::Square(static_cast<double>(Settings->TwinRadius));
	const double SameBody = FMath::Square(static_cast<double>(Settings->SameBodyRadius));
	auto Stands = [](const FBSAIPlayer& P) { return P.Phase == 2 && P.Move == EBSAIMove::None; };
	auto LookText = [this](const FBSAIPlayer& P)
	{
		const FString Wears = CrowdWearWord(P.Entry.Identity);
		return FString::Printf(TEXT("%s %s %s in %s, over it%s"), *P.Entry.Identity.RaceId.ToString(), P.Entry.Identity.bFemale ? TEXT("woman") : TEXT("man"),
			*P.Entry.Identity.ClassId.ToString(), BodyNames.IsValidIndex(P.BodyId) ? *BodyNames[P.BodyId] : TEXT("?"), Wears.IsEmpty() ? TEXT(" nothing") : *Wears);
	};

	TArray<const FBSAIPlayer*> Online;
	TSet<int32> Looks;
	TSet<int32> Bodies;
	for (const FBSAIPlayer& P : Players)
	{
		if (P.bOnline && P.Activity != EBSAIActivity::LoggingOut)
		{
			Online.Add(&P);
			Looks.Add(P.LookId);
			Bodies.Add(P.BodyId);
		}
	}
	TSet<int32> WithTwin;
	TSet<int32> WithTwinStanding;
	TSet<int32> WithBodyNear;
	TMap<int32, TArray<FString>> PairsByPlace;
	TArray<FString> RoadPairs;
	int32 StandingPairs = 0;
	for (int32 A = 0; A < Online.Num(); ++A)
	{
		for (int32 B = A + 1; B < Online.Num(); ++B)
		{
			const FBSAIPlayer& First = *Online[A];
			const FBSAIPlayer& Second = *Online[B];
			if (First.BodyId != Second.BodyId)
			{
				continue;
			}
			const double Distance = FVector::DistSquared2D(First.Pos, Second.Pos);
			if (Distance < SameBody)
			{
				WithBodyNear.Add(First.Id);
				WithBodyNear.Add(Second.Id);
			}
			if (First.LookId != Second.LookId || Distance >= Twin)
			{
				continue;
			}
			WithTwin.Add(First.Id);
			WithTwin.Add(Second.Id);
			const FString Text = FString::Printf(TEXT("%s and %s (%s, %.1f m apart; %s, %s)"), *First.Entry.Identity.Name, *Second.Entry.Identity.Name, *LookText(First),
				FMath::Sqrt(Distance) / 100.0, *DoingText(First), *DoingText(Second));
			if (Stands(First) && Stands(Second))
			{
				++StandingPairs;
				WithTwinStanding.Add(First.Id);
				WithTwinStanding.Add(Second.Id);
				PairsByPlace.FindOrAdd(First.Area).Add(Text);
			}
			else
			{
				RoadPairs.Add(Text);
			}
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAICrowd %s: %d online in %d looks on %d bodies (mends %s); %d of them have a twin (the same body, the same class's gear, what the gear's rows put on him in the same colours) within %.0f m: %d who stand at a place, %d on their way; %d stand within %.0f m of another in their body"),
		*Label, Online.Num(), Looks.Num(), Bodies.Num(), Settings->bVariedCrowd ? TEXT("on") : TEXT("OFF"), WithTwin.Num(), Settings->TwinRadius / 100.f,
		WithTwinStanding.Num(), WithTwin.Num() - WithTwinStanding.Num(), WithBodyNear.Num(), Settings->SameBodyRadius / 100.f);

	int32 NamedPairs = 0;
	int32 NamedPeople = 0;
	FString NamedList;
	for (const TCHAR* PlaceName : Named)
	{
		const int32 PlaceIndex = Graph.FindPlaceIndex(FName(PlaceName));
		if (PlaceIndex == INDEX_NONE)
		{
			continue;
		}
		int32 People = 0;
		TSet<int32> PlaceLooks;
		TMap<FString, int32> ByPeople;
		for (const FBSAIPlayer* P : Online)
		{
			if (Stands(*P) && P->Area == PlaceIndex)
			{
				++People;
				PlaceLooks.Add(P->LookId);
				++ByPeople.FindOrAdd(FString::Printf(TEXT("%s %s"), *P->Entry.Identity.RaceId.ToString(), P->Entry.Identity.bFemale ? TEXT("f") : TEXT("m")));
			}
		}
		FString Mix;
		for (const TPair<FString, int32>& Pair : ByPeople)
		{
			Mix += FString::Printf(TEXT("%s%s %d"), Mix.IsEmpty() ? TEXT("") : TEXT(", "), *Pair.Key, Pair.Value);
		}
		const TArray<FString>* Pairs = PairsByPlace.Find(PlaceIndex);
		NamedPairs += Pairs ? Pairs->Num() : 0;
		NamedPeople += People;
		NamedList += FString::Printf(TEXT("%s%s"), NamedList.IsEmpty() ? TEXT("") : TEXT(", "), PlaceName);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAICrowd %s at %s: %d stand there in %d looks (%s); twin pairs: %s"), *Label, PlaceName, People, PlaceLooks.Num(),
			*Mix, Pairs ? *FString::Join(*Pairs, TEXT("; ")) : TEXT("none"));
	}
	int32 OtherPairs = 0;
	for (const TPair<int32, TArray<FString>>& Pair : PairsByPlace)
	{
		bool bNamed = false;
		for (const TCHAR* PlaceName : Named)
		{
			bNamed |= Graph.FindPlaceIndex(FName(PlaceName)) == Pair.Key;
		}
		if (!bNamed)
		{
			OtherPairs += Pair.Value.Num();
			UE_LOG(LogBrokenSky, Display, TEXT("BSAICrowd %s at %s: twin pairs: %s"), *Label,
				Graph.Places.IsValidIndex(Pair.Key) ? *Graph.Places[Pair.Key].Id.ToString() : TEXT("no place"), *FString::Join(Pair.Value, TEXT("; ")));
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAICrowd %s on their way (one of the two walks or rides): %d twin pairs%s%s"), *Label, RoadPairs.Num(),
		RoadPairs.Num() > 0 ? TEXT(": ") : TEXT(""), *FString::Join(RoadPairs, TEXT("; ")));
	UE_LOG(LogBrokenSky, Display, TEXT("BSAICrowd %s since the start: %d points chosen clear of a twin, %d at a place near by, %d with no choice, %d went on from a twin on arriving, %d sent apart where they stood; %d in the player's body sent home; %d turned to each other, %d turned from a back, %d talkers turned; %d bodies dressed"),
		*Label, CrowdSpotsMoved, CrowdSpotsOtherPlace, CrowdSpotsNoChoice, CrowdTwinMoves, CrowdTwinsSentApart, CrowdTwinsSentHome, CrowdFacePairs, CrowdFaceTurns, CrowdTalkTurns, CrowdDressed);

	// The player's own hero among them.
	TArray<FString> PlayerTwins;
	int32 InHisBodyOnline = 0;
	for (const FBSAIPlayer* P : Online)
	{
		if (P->BodyId == PlayerBodyId && PlayerBodyId != INDEX_NONE)
		{
			++InHisBodyOnline;
			if (bHasPlayer && !P->bInPlayerParty && FVector::DistSquared2D(P->Pos, PlayerPos) < FMath::Square(static_cast<double>(Settings->PlayerTwinRadius)))
			{
				PlayerTwins.Add(FString::Printf(TEXT("%s (%s%s, %.1f m)"), *P->Entry.Identity.Name, *LookText(*P), P->LookId == PlayerLookId ? TEXT(", his gear too") : TEXT(""),
					FVector::Dist2D(P->Pos, PlayerPos) / 100.0));
			}
		}
	}
	const FString PlayerBody = BodyNames.IsValidIndex(PlayerBodyId) ? BodyNames[PlayerBodyId] : FString(TEXT("no body read yet"));

	if (bExpect)
	{
		if (NamedPairs == 0)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAIExpectCrowd %s: yes, no two people of one look stand within %.0f m of each other at %s (%d people stand there; %d pairs at other places)"),
				*Label, Settings->TwinRadius / 100.f, *NamedList, NamedPeople, OtherPairs);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectCrowd %s: NO, %d pairs of one look stand within %.0f m of each other at %s (%d people stand there; %d pairs at other places)"),
				*Label, NamedPairs, Settings->TwinRadius / 100.f, *NamedList, NamedPeople, OtherPairs);
		}
		if (PlayerTwins.Num() == 0)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAIExpectCrowd %s: yes, nobody within %.0f m of the player wears his body (%s); %d in that body are online in the zone"),
				*Label, Settings->PlayerTwinRadius / 100.f, *PlayerBody, InHisBodyOnline);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectCrowd %s: NO, %d within %.0f m of the player wear his body (%s): %s"),
				*Label, PlayerTwins.Num(), Settings->PlayerTwinRadius / 100.f, *PlayerBody, *FString::Join(PlayerTwins, TEXT("; ")));
		}
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAICrowd %s the player: he wears %s; %d in that body are online, %d of them within %.0f m of him%s%s"), *Label, *PlayerBody,
			InHisBodyOnline, PlayerTwins.Num(), Settings->PlayerTwinRadius / 100.f, PlayerTwins.Num() > 0 ? TEXT(": ") : TEXT(""), *FString::Join(PlayerTwins, TEXT("; ")));
	}
	return StandingPairs;
}

bool UBSAIPlayerSubsystem::GetPlayerView(FVector& OutEye, FVector& OutAt, float& OutFieldOfView) const
{
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const APlayerCameraManager* Camera = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
	if (!Camera)
	{
		return false;
	}
	OutEye = Camera->GetCameraLocation();
	OutAt = OutEye + Camera->GetCameraRotation().Vector() * 1000.0;
	OutFieldOfView = Camera->GetFOVAngle();
	return true;
}

void UBSAIPlayerSubsystem::LogFaces(const FVector& Eye, const FVector& At, float FieldOfView, float Reach, bool bExpect, const FString& Label)
{
	const FRotator Look = (At - Eye).Rotation();
	const float HalfAcross = FMath::Clamp(FieldOfView, 10.f, 150.f) * 0.5f;
	const float HalfUp = FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(HalfAcross)) * 9.f / 16.f));
	int32 Faces = 0;
	int32 Profiles = 0;
	int32 Backs = 0;
	int32 Hidden = 0;
	TArray<FString> BackNames;
	TArray<FString> FaceNames;
	for (const FBSAIPlayer& P : Players)
	{
		const ABSHeroCharacter* Hero = P.Hero.Get();
		if (!P.bOnline || !Hero)
		{
			continue;
		}
		const FVector Head = Hero->GetActorLocation() + FVector(0.f, 0.f, 60.f);
		const FVector Way = Head - Eye;
		if (Way.Size() > Reach)
		{
			continue;
		}
		const FVector Local = Look.UnrotateVector(Way);
		if (Local.X <= 10.0 || FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X))) > HalfAcross * 0.96f
			|| FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(Local.Z, Local.X))) > HalfUp * 0.96f)
		{
			continue;
		}
		// Hidden by something solid of the world (a house, a stall, the fountain). Another body before him does not count:
		// in a crowd most are partly behind somebody and still seen.
		if (GetWorld() && GetWorld()->LineTraceTestByObjectType(Eye, Head, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(TEXT("BSAIFaces"), false)))
		{
			++Hidden;
			continue;
		}
		const float Off = FMath::Abs(FRotator::NormalizeAxis(Hero->GetActorRotation().Yaw - CrowdYawOf(Eye - Head)));
		const FString Who = FString::Printf(TEXT("%s %.0f"), *P.Entry.Identity.Name, Off);
		if (Off < 60.f) { ++Faces; FaceNames.Add(Who); }
		else if (Off <= 120.f) { ++Profiles; FaceNames.Add(Who); }
		else { ++Backs; BackNames.Add(Who); }
	}
	const int32 Seen = Faces + Profiles + Backs;
	const float Share = Seen > 0 ? 100.f * (Faces + Profiles) / Seen : 0.f;
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIFaces %s: %d AI players in the picture within %.0f m (%d more hidden behind something): %d faces, %d profiles, %d backs, so %.0f%% show a face or a profile (faces not backs: %s); backs: %s; the others: %s"),
		*Label, Seen, Reach / 100.f, Hidden, Faces, Profiles, Backs, Share, Settings->bFaces ? TEXT("on") : TEXT("OFF"),
		BackNames.Num() > 0 ? *FString::Join(BackNames, TEXT(", ")) : TEXT("none"), FaceNames.Num() > 0 ? *FString::Join(FaceNames, TEXT(", ")) : TEXT("none"));
	if (bExpect)
	{
		if (Seen >= 3 && (Faces + Profiles) * 2 >= Seen)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAIExpectFaces %s: yes, %d of %d in the picture show a face or a profile (half or more)"), *Label, Faces + Profiles, Seen);
		}
		else if (Seen < 3)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectFaces %s: NO, only %d AI players are in the picture (three or more wanted for a verdict)"), *Label, Seen);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectFaces %s: NO, %d of %d in the picture show a face or a profile (half or more wanted); backs: %s"), *Label, Faces + Profiles, Seen, *FString::Join(BackNames, TEXT(", ")));
		}
	}
}

void UBSAIPlayerSubsystem::LogCrowdNear(float Radius) const
{
	int32 Count = 0;
	for (const FBSAIPlayer& P : Players)
	{
		const ABSHeroCharacter* Hero = P.Hero.Get();
		if (!P.bOnline || !Hero || !Hero->GetMesh() || (bHasPlayer && FVector::DistSquared2D(P.Pos, PlayerPos) > FMath::Square(static_cast<double>(Radius))))
		{
			continue;
		}
		++Count;
		const UBSWornComponent* Wears = Hero->FindComponentByClass<UBSWornComponent>();
		const USkeletalMesh* Mesh = Hero->GetMesh()->GetSkeletalMeshAsset();
		UE_LOG(LogBrokenSky, Display, TEXT("BSAICrowdNear: %s, %s %s %s level %d, guild %s | body %s at %.3f of its height (asked %.3f) | weapons %s, %s, %s | turned to %s | wears: %s"),
			*P.Entry.Identity.Name, *P.Entry.Identity.RaceId.ToString(), P.Entry.Identity.bFemale ? TEXT("woman") : TEXT("man"), *P.Entry.Identity.ClassId.ToString(),
			P.Entry.Identity.Level, P.Entry.GuildId.IsNone() ? TEXT("none") : *P.Entry.GuildId.ToString(), *GetNameSafe(Mesh),
			Hero->GetMesh()->GetComponentScale().Z, P.Height, Hero->AreWeaponsDrawn() ? TEXT("drawn") : TEXT("stowed"), P.bMounted ? TEXT("mounted") : TEXT("on foot"),
			P.Pose == EBSAIPose::Sitting ? TEXT("sitting") : (P.Move == EBSAIMove::None ? TEXT("standing") : TEXT("moving")),
			Players.IsValidIndex(P.FaceTo) ? *Players[P.FaceTo].Entry.Identity.Name : TEXT("nobody"), Wears ? *Wears->Describe() : TEXT("no worn component"));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAICrowdNear: %d AI players with a body within %.0f m of the player"), Count, Radius / 100.f);
}

void UBSAIPlayerSubsystem::RestartCrowd(bool bMended)
{
	UBSAIPlayerSettings* Mutable = GetMutableDefault<UBSAIPlayerSettings>();
	Mutable->bVariedCrowd = bMended;
	Mutable->bFaces = bMended;
	const bool bZone = bZoneGraph;
	CrowdSpotsMoved = CrowdSpotsOtherPlace = CrowdSpotsNoChoice = CrowdTwinMoves = CrowdTwinsSentHome = CrowdTwinsSentApart = CrowdFacePairs = CrowdFaceTurns = CrowdTalkTurns = CrowdDressed = 0;
	// The same dice for both crowds: what differs is the mends alone.
	Random.Initialize(20261121);
	StartPopulationOn(-1, bZone);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAICrowdMends %d: the crowd anew, %s"), bMended ? 1 : 0,
		bMended ? TEXT("with a spread of looks, each his own height, turned to each other") : TEXT("as before piece E (who is online and where each stands by the dice alone, a spot's own facing)"));
}

// ------------------------------------------------------------------------------------------------ the new places: stalls, the court's fountain, riders at a walk

void UBSAIPlayerSubsystem::ReadStalls()
{
	StallsFound = 0;
	UWorld* World = GetWorld();
	if (!World || Settings->StallMeshWord.IsEmpty() || Graph.Places.Num() == 0)
	{
		return;
	}
	static const FName StallSpotKind(TEXT("stall"));
	static const FName KindMarket(TEXT("market"));
	TMap<FName, int32> ByPlace;
	auto AddStall = [this, &ByPlace](const FTransform& Where)
	{
		const FVector Middle = Where.GetLocation();
		// The counter's side is the stall's yaw plus 90 degrees (Tools/Village/dawnglade_layout.json and Tools/Highcrown/highcrown_layout.json
		// place them so: the vendor stands on the other side); the customer faces the stall.
		const float Yaw = static_cast<float>(Where.Rotator().Yaw) + 90.f;
		const FVector Front = Middle + FRotator(0.f, Yaw, 0.f).Vector() * Settings->StallFront;
		int32 Best = INDEX_NONE;
		double BestScore = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Graph.Places.Num(); ++Index)
		{
			const FBSRoutePlace& Place = Graph.Places[Index];
			const double Distance = FVector::Dist2D(Place.Centre, Front);
			if (Distance > Place.Radius + 800.0 || FMath::Abs(Place.Centre.Z - Front.Z) > 1500.0)
			{
				continue;
			}
			// A market's stalls are the market's, wherever the square's middle lies.
			const double Score = Distance - (Place.Kind == KindMarket ? 1.e6 : 0.0);
			if (Score < BestScore)
			{
				BestScore = Score;
				Best = Index;
			}
		}
		if (Best != INDEX_NONE)
		{
			Graph.AddSpot(Graph.Places[Best].Id, StallSpotKind, Front, FRotator::NormalizeAxis(Yaw + 180.f));
			++ByPlace.FindOrAdd(Graph.Places[Best].Id);
			++StallsFound;
		}
	};
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		const UStaticMeshComponent* Component = *It;
		if (!Component || Component->GetWorld() != World || !Component->GetStaticMesh() || !Component->IsRegistered())
		{
			continue;
		}
		const FString Name = Component->GetStaticMesh()->GetName();
		if (!Name.Contains(Settings->StallMeshWord, ESearchCase::CaseSensitive) || Name.Contains(TEXT("Cloth")))
		{
			continue;
		}
		if (const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(Component))
		{
			for (int32 Index = 0; Index < Instanced->GetInstanceCount(); ++Index)
			{
				FTransform Where;
				if (Instanced->GetInstanceTransform(Index, Where, true))
				{
					AddStall(Where);
				}
			}
		}
		else
		{
			AddStall(Component->GetComponentTransform());
		}
	}
	FString Text;
	for (const TPair<FName, int32>& Pair : ByPlace)
	{
		Text += FString::Printf(TEXT("%s%d at %s"), Text.IsEmpty() ? TEXT("") : TEXT(", "), Pair.Value, *Pair.Key.ToString());
	}
	UE_LOG(LogBrokenSky, Display, TEXT("AI crowd: %d stalls of the level, a point to browse at %.0f cm before each counter: %s"), StallsFound, Settings->StallFront,
		Text.IsEmpty() ? TEXT("none (no static mesh of the level has the settings' StallMeshWord in its name)") : *Text);
}

void UBSAIPlayerSubsystem::LogStalls() const
{
	static const FName StallSpotKind(TEXT("stall"));
	int32 Taken = 0;
	FString Text;
	for (const FBSRouteSpot& Spot : Graph.Spots)
	{
		if (Spot.Kind == StallSpotKind)
		{
			const bool bTaken = Players.IsValidIndex(Spot.User);
			Taken += bTaken ? 1 : 0;
			Text += FString::Printf(TEXT("%s%s x=%.0f y=%.0f %s"), Text.IsEmpty() ? TEXT("") : TEXT("; "), *Spot.Place.ToString(), Spot.Pos.X, Spot.Pos.Y,
				bTaken ? *Players[Spot.User].Entry.Identity.Name : TEXT("free"));
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIStalls: %d stalls, %d with an AI player before them or on his way; %d visits since the start: %s"), StallsFound, Taken, StallVisits, *Text);
}

bool UBSAIPlayerSubsystem::BrowseStall(FBSAIPlayer& P, int32 NotSpot)
{
	static const FName StallSpotKind(TEXT("stall"));
	if (!Graph.Places.IsValidIndex(P.Area) || Graph.CountSpots(P.Area, StallSpotKind) == 0)
	{
		return false;
	}
	// Not the stall he just stood at: it is held while he chooses. (Only a free one: one waiting to be looked at is offered to nobody as
	// it is; the judge's eighth read.)
	const bool bHold = Graph.Spots.IsValidIndex(NotSpot) && Graph.Spots[NotSpot].Kind == StallSpotKind && Graph.Spots[NotSpot].IsFree();
	if (bHold)
	{
		Graph.Spots[NotSpot].User = P.Id;
	}
	int32 Place = P.Area;
	const int32 SpotIndex = FindVariedSpot(P, Place, StallSpotKind);
	if (bHold)
	{
		Graph.Spots[NotSpot].User = INDEX_NONE;
	}
	// A stall only (the search may offer a point to stand at of a place near by: then he roams as before).
	if (SpotIndex == INDEX_NONE || Graph.Spots[SpotIndex].Kind != StallSpotKind)
	{
		return false;
	}
	const int32 OldArea = P.Area;
	const float OldYaw = P.SpotYaw;
	const float OldSeconds = P.StepSeconds;
	FBSRouteSpot& Spot = Graph.Spots[SpotIndex];
	// (The stall's point as it was: a way cut short moves a spot to where it ends.)
	const FVector Claimed = Spot.Pos;
	Spot.User = P.Id;
	P.Spot = SpotIndex;
	P.Area = Place;
	P.SpotYaw = Spot.Yaw;
	P.StepSeconds = Random.FRandRange(Settings->StallBrowseMin, FMath::Max(Settings->StallBrowseMax, Settings->StallBrowseMin));
	P.TrialClaimed = Claimed;
	P.TrialSpot = SpotIndex;
	P.TrialOldArea = OldArea;
	P.TrialOldYaw = OldYaw;
	P.TrialOldSeconds = OldSeconds;
	// Whether a way reaches it decides the visit. While the thinking is spread, a search for that way may go on over frames:
	// then the choice waits with him, and EndStallVisit decides it when the way is known (fx-next-10dec).
	StartTravel(P, Claimed, true);
	if (P.bWayPending)
	{
		P.TrialKind = 2;
		++TrialsWaited;
		return true;
	}
	return EndStallVisit(P);
}

bool UBSAIPlayerSubsystem::EndStallVisit(FBSAIPlayer& P, bool bQuiet)
{
	P.TrialKind = 0;
	// No way to it, or one that ends short of it at a wall: the stall is let go at once (and stays where it was), his place
	// and his while are as they were, his way is not left aimed at it, and he roams to a point instead. A visit counts when
	// he is at the stall (OnArrive; the reviewer's reads of E4, finding 2, and of E5, finding 4).
	// (The visit is his only while the stall is still his current spot and still his: one given him, or taken from him,
	// while his way was searched over frames, makes it none of his, whatever way leads there; the judge's fourth read. At
	// once both always hold.)
	const bool bStallHis = Graph.Spots.IsValidIndex(P.TrialSpot) && Graph.Spots[P.TrialSpot].User == P.Id;
	const bool bStill = P.Spot == P.TrialSpot;
	if (!bStill || !bStallHis || !TravelReaches(P, P.TrialClaimed, Settings->ArriveRadius))
	{
		// (Only what still belongs to the choice: the stall's claim if it is still his; his place, facing and while, and his
		// way, only while the stall is still his current spot and no other doing came meanwhile; the judges' second and
		// third reads. Otherwise he does not walk the way the wake set him on: TurnFromRejectedWay.)
		if (bStallHis)
		{
			// (Put back where it was when claimed, if a way cut short moved it: as that move, it is looked at when free where its place has a
			// flood; the judge's sixth read.)
			if (!Graph.Spots[P.TrialSpot].Pos.Equals(P.TrialClaimed, 0.1))
			{
				MoveHeldSpot(P.TrialSpot, P.TrialClaimed);
			}
		}
		if (bStill && bStallHis && !bQuiet)
		{
			ReleaseSpot(P);   // (as at once)
		}
		else
		{
			if (bStallHis)
			{
				Graph.Spots[P.TrialSpot].User = INDEX_NONE;
			}
			if (bStill)
			{
				P.Spot = INDEX_NONE;
			}
		}
		if (bStill && !bQuiet)
		{
			P.Area = P.TrialOldArea;
			P.SpotYaw = P.TrialOldYaw;
			P.StepSeconds = P.TrialOldSeconds;
			P.Path.Reset();
			P.Move = EBSAIMove::None;
			P.Target = P.Pos;
		}
		else
		{
			TurnFromRejectedWay(P);
		}
		return false;
	}
	return true;
}

bool UBSAIPlayerSubsystem::InRiderWalkPlace(const FVector& Pos, float Inside) const
{
	for (int32 PlaceIndex : RiderWalkPlaceIds)
	{
		const FBSRoutePlace& Place = Graph.Places[PlaceIndex];
		if (FVector::DistSquared2D(Place.Centre, Pos) < FMath::Square(FMath::Max(static_cast<double>(Place.Radius - Inside), 0.0)))
		{
			return true;
		}
	}
	return false;
}

void UBSAIPlayerSubsystem::StartWaysWatch()
{
	bWaysWatch = true;
	NextWaysWatch = 0.0;
	WaysLooks = WaysBasinLooks = WaysRiderLooks = WaysFastRiderLooks = WaysInBasinUnseen = WaysMountingLooks = 0;
	WaysFastestRider = 0.f;
	WaysInBasin.Reset();
	WaysRidersSeen.Reset();
	WaysFastRiders.Reset();
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIWaysWatch: begun; twice a second, who is inside a fountain's basin and how fast riders go where they are to walk"));
}

void UBSAIPlayerSubsystem::WatchWays()
{
	if (!bWaysWatch || Now < NextWaysWatch)
	{
		return;
	}
	NextWaysWatch = Now + 0.5;
	++WaysLooks;

	// The basins: the settings' rows, and every ring of seats (the water lies inside the seats).
	TArray<TPair<FString, TPair<FVector2D, float>>, TInlineAllocator<4>> Basins;
	TArray<int32, TInlineAllocator<4>> BasinDiscs;   // the ring of seats round each, if it has one
	for (const FBSAIBasin& Row : Settings->Basins)
	{
		Basins.Add(TPair<FString, TPair<FVector2D, float>>(Row.Name, TPair<FVector2D, float>(Row.Middle, Row.Radius)));
		BasinDiscs.Add(INDEX_NONE);
	}
	for (int32 Disc = 0; Disc < SeatDiscs.Num(); ++Disc)
	{
		int32 Seats = 0;
		double Nearest = TNumericLimits<double>::Max();
		for (const FBSAISeat& Seat : LevelSeats)
		{
			if (Seat.Disc == Disc)
			{
				++Seats;
				Nearest = FMath::Min(Nearest, FVector2D::Distance(FVector2D(Seat.Middle), SeatDiscs[Disc].Centre));
			}
		}
		if (Seats >= 6 && Nearest > 120.0)
		{
			Basins.Add(TPair<FString, TPair<FVector2D, float>>(SeatDiscs[Disc].On.ToString(), TPair<FVector2D, float>(SeatDiscs[Disc].Centre, static_cast<float>(Nearest) - 45.f)));
			BasinDiscs.Add(Disc);
		}
	}

	for (const FBSAIPlayer& P : Players)
	{
		if (!P.bOnline || P.bGliding)
		{
			continue;
		}
		for (int32 BasinIndex = 0; BasinIndex < Basins.Num(); ++BasinIndex)
		{
			const TPair<FString, TPair<FVector2D, float>>& Basin = Basins[BasinIndex];
			const double Distance = FVector2D::Distance(FVector2D(P.Pos), Basin.Value.Key);
			// (Only bodies make the verdict: one with no body is seen by nobody.)
			if (Distance < Basin.Value.Value + 2500.0 && P.HasBody())
			{
				++WaysBasinLooks;
			}
			// (One seated on this basin's ring, or going to that seat or rising from it, is on the ring, not in the water. One with no body is counted apart.)
			// (Only a seat of this basin's own ring, and only while he is at it: the reviewer's read of E4, finding 9.)
			const bool bOnThisRing = LevelSeats.IsValidIndex(P.Seat) && BasinDiscs[BasinIndex] != INDEX_NONE && LevelSeats[P.Seat].Disc == BasinDiscs[BasinIndex]
				&& FVector::DistSquared2D(P.Pos, LevelSeats[P.Seat].Stand) < FMath::Square(250.0);
			if (Distance < Basin.Value.Value && !bOnThisRing)
			{
				const FString Who = FString::Printf(TEXT("%s in %s, %.0f cm from its middle (the basin reaches %.0f), %s, %s, activity %d, word %s"), *P.Entry.Identity.Name, *Basin.Key,
					Distance, Basin.Value.Value, P.HasBody() ? TEXT("with a body") : TEXT("no body"), P.Move == EBSAIMove::None ? TEXT("standing") : TEXT("moving"),
					static_cast<int32>(P.Activity), *P.Word.ToString());
				if (P.HasBody())
				{
					++WaysInBasin.FindOrAdd(Who);
				}
				else
				{
					++WaysInBasinUnseen;
				}
			}
		}
		// (Six metres inside the place's rim: a rider who comes in at a gallop has that to rein in. A body counts as a rider
		// in the saddle only: one getting on or off his mount is on his feet, at his own pace, though the mount is there.)
		// (A body without a mount component is on foot; one with no body is no rider seen: the reviewer's read of E4, findings 1 and 9.)
		const ABSHeroCharacter* Body = P.Hero.Get();
		const UBSMountComponent* BodyMount = Body ? Body->GetMountComponent() : nullptr;
		const EBSMountState MountState = BodyMount ? BodyMount->GetState() : EBSMountState::OnFoot;
		if (Body && MountState == EBSMountState::Mounted && P.Move != EBSAIMove::None && InRiderWalkPlace(P.Pos, 600.f))
		{
			++WaysRiderLooks;
			WaysRidersSeen.Add(P.Entry.Identity.Name);
			WaysFastestRider = FMath::Max(WaysFastestRider, P.Speed);
			if (P.Speed > Settings->RiderWalkSpeed * 1.25f * FMath::Max(P.Pace, 1.f))
			{
				++WaysFastRiderLooks;
				WaysFastRiders.Add(FString::Printf(TEXT("%s %.0f cm/s (%s, %s, %s)"), *P.Entry.Identity.Name, P.Speed, Body ? (P.Level == EBSAISimLevel::Full ? TEXT("a body near") : TEXT("a far body")) : TEXT("no body"),
					P.Move == EBSAIMove::Follow ? TEXT("following") : TEXT("on his way"), *DoingText(P)));
			}
		}
		else if (Body && P.bMounted && MountState != EBSMountState::Mounted && P.Move != EBSAIMove::None && InRiderWalkPlace(P.Pos, 600.f))
		{
			++WaysMountingLooks;
		}
	}
}

void UBSAIPlayerSubsystem::ExpectWays()
{
	FString Inside;
	for (const TPair<FString, int32>& Pair : WaysInBasin)
	{
		Inside += FString::Printf(TEXT("%s%s (%d looks)"), Inside.IsEmpty() ? TEXT("") : TEXT(", "), *Pair.Key, Pair.Value);
	}
	if (WaysInBasin.Num() == 0 && WaysBasinLooks > 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIExpectWays: yes, nobody with a body was inside a fountain's basin (%d looks at an AI player within 25 m of one, in %d looks at the zone; %d looks at one with no body whose counted place lay inside)"), WaysBasinLooks, WaysLooks, WaysInBasinUnseen);
	}
	else if (WaysBasinLooks == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectWays: NO verdict on the basins: no AI player came within 25 m of one in %d looks"), WaysLooks);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectWays: NO, inside a fountain's basin: %s (%d looks at an AI player within 25 m of one; %d looks at one with no body whose counted place lay inside)"), *Inside, WaysBasinLooks, WaysInBasinUnseen);
	}
	const FString Riders = FString::Join(WaysRidersSeen.Array(), TEXT(", "));
	if (WaysRiderLooks > 0 && WaysFastRiderLooks == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIExpectWays: yes, riders go at a walk in the court and the square: %d riders seen moving there in %d looks (%s), the fastest at %.0f cm/s (a walk is %.0f); %d looks at one getting on or off his mount, not counted"),
			WaysRidersSeen.Num(), WaysRiderLooks, *Riders, WaysFastestRider, Settings->RiderWalkSpeed, WaysMountingLooks);
	}
	else if (WaysRiderLooks == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectWays: NO verdict on the riders: none was seen moving in a place where riders walk in %d looks"), WaysLooks);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectWays: NO, %d looks at a rider faster than a walk and a quarter in the court or the square: %s (a walk is %.0f cm/s)"),
			WaysFastRiderLooks, *FString::Join(WaysFastRiders.Array(), TEXT(", ")), Settings->RiderWalkSpeed);
	}
}

int32 UBSAIPlayerSubsystem::SendRidersThrough(FName From, FName To, int32 Count)
{
	const int32 FromIndex = Graph.FindPlaceIndex(From);
	const int32 ToIndex = Graph.FindPlaceIndex(To);
	LastRiders.Reset();
	if (FromIndex == INDEX_NONE || ToIndex == INDEX_NONE)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIRideThrough: NO, the routes have no place %s or no place %s"), *From.ToString(), *To.ToString());
		return 0;
	}
	// The nearest to the first place who are free for it and have a mount.
	TArray<TPair<double, int32>> Free;
	for (const FBSAIPlayer& P : Players)
	{
		if (P.bOnline && P.Party == INDEX_NONE && !P.bInPlayerParty && P.Gathering == INDEX_NONE && !P.bGliding && !P.MountId.IsNone()
			&& P.Activity != EBSAIActivity::LoggingOut && P.Activity != EBSAIActivity::Follow && !LevelSeats.IsValidIndex(P.Seat))
		{
			Free.Add(TPair<double, int32>(FVector::DistSquared2D(P.Pos, Graph.Places[FromIndex].Centre), P.Id));
		}
	}
	Free.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
	int32 Sent = 0;
	FString Names;
	for (int32 Index = 0; Index < Free.Num() && Sent < Count; ++Index)
	{
		FBSAIPlayer& P = Players[Free[Index].Value];
		LastRiders.Add(P.Id);
		ReleaseSpot(P);
		ReleaseBody(P);
		P.Level = EBSAISimLevel::Abstract;
		const FBSRoutePlace& Place = Graph.Places[FromIndex];
		const int32 Node = Place.Node;
		P.Pos = (Graph.Nodes.IsValidIndex(Node) ? Graph.Nodes[Node].Pos : Place.Centre) + FVector(Sent * 260.f, Sent * 140.f, 0.f);
		P.bHasGroundZ = false;
		P.Area = FromIndex;
		P.bMounted = false;
		P.Pose = EBSAIPose::Standing;
		FBSAIRoutineStep Step;
		Step.Activity = EBSAIActivity::Travel;
		Step.Place = To;
		Step.MinSeconds = 20.f;
		Step.MaxSeconds = 40.f;
		Step.bMayRide = true;
		P.Routine = INDEX_NONE;
		P.Step = INDEX_NONE;
		BeginStep(P, Step);
		P.bWalk = false;
		P.bMounted = (P.Move == EBSAIMove::Path);   // in the saddle from the first step: a test's rider
		Names += FString::Printf(TEXT("%s%s"), Names.IsEmpty() ? TEXT("") : TEXT(", "), *P.Entry.Identity.Name);
		++Sent;
	}
	NextLevels = 0.0;
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIRideThrough (TEST ONLY): %d AI players put at %s ride to %s: %s"), Sent, *From.ToString(), *To.ToString(), *Names);
	return Sent;
}

// ------------------------------------------------------------------------------------------------ the test commands

void UBSAIPlayerCheats::BSAIWaysWatch()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->StartWaysWatch();
	}
}

void UBSAIPlayerCheats::BSAIExpectWays()
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->ExpectWays();
	}
}

void UBSAIPlayerCheats::BSAIRideThrough(FName From, FName To, int32 Count)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->SendRidersThrough(From, To, Count);
	}
}

void UBSAIPlayerCheats::BSAIStalls()
{
	if (const UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogStalls();
	}
}

void UBSAIPlayerCheats::BSAICrowd(const FString& Label)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogCrowdLooks(false, Label);
	}
}

void UBSAIPlayerCheats::BSAIExpectCrowd(const FString& Label)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogCrowdLooks(true, Label);
	}
}

void UBSAIPlayerCheats::BSAICrowdMends(int32 On)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->RestartCrowd(On != 0);
	}
}

void UBSAIPlayerCheats::BSAIFaces(const FString& Label, float Reach)
{
	UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	FVector Eye;
	FVector At;
	float FieldOfView = 80.f;
	if (Subsystem && Subsystem->GetPlayerView(Eye, At, FieldOfView))
	{
		Subsystem->LogFaces(Eye, At, FieldOfView, Reach, false, Label);
	}
}

void UBSAIPlayerCheats::BSAIExpectFaces(const FString& Label, float Reach)
{
	UBSAIPlayerSubsystem* Subsystem = GetSubsystem();
	FVector Eye;
	FVector At;
	float FieldOfView = 80.f;
	if (Subsystem && Subsystem->GetPlayerView(Eye, At, FieldOfView))
	{
		Subsystem->LogFaces(Eye, At, FieldOfView, Reach, true, Label);
	}
}

void UBSAIPlayerCheats::BSAICrowdNear(float Radius)
{
	if (const UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogCrowdNear(Radius);
	}
}

void UBSAIPlayerCheats::BSAILookFromAbs(float X, float Y, float Z, float AtX, float AtY, float AtZ, float FieldOfView, float Across, float Down)
{
	ViewFrom(FVector(X, Y, Z), FVector(AtX, AtY, AtZ), FieldOfView, Across, Down);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAILookFromAbs: a fixed camera at x=%.0f y=%.0f z=%.0f looks at x=%.0f y=%.0f z=%.0f (%.2f across, %.2f down the picture), field of view %.0f"), X, Y, Z, AtX, AtY, AtZ, Across, Down, FieldOfView);
}
