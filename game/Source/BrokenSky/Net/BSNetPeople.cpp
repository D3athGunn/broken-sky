#include "BSNetPeople.h"
#include "BSNet.h"
#include "BSNetPlayerComponent.h"
#include "BSNetRequests.h"
#include "BSNetTools.h"
#include "BSNpcCharacter.h"
#include "BSNpcSettings.h"
#include "BSNpcSubsystem.h"
#include "BSPlayerKeys.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Crc.h"

namespace BSNetPeopleRules
{
	/** At most so many pairs after the tag, so many letters in all (a client runs a word of at most 400, with its own
	 *  verb in front), and so many in a tag, a word or an id. */
	constexpr int32 MostPairs = 24;
	constexpr int32 MostLetters = 360;
	constexpr int32 MostWord = 48;

	/** The line's words, and those a server cannot say (it makes no bodies). A person's own pair is body:<id>. */
	const TCHAR* const LineWords[] = { TEXT("people"), TEXT("design"), TEXT("unknown"), TEXT("twice"), TEXT("wrong_count"), TEXT("places"), TEXT("away"), TEXT("riders"), TEXT("riders_off"),
		TEXT("riders_seen"), TEXT("riders_held"), TEXT("riders_jumped"),
		TEXT("bodies"), TEXT("noground"), TEXT("noground_near"), TEXT("bodies_off"), TEXT("floorless"), TEXT("near"), TEXT("missing"), TEXT("far") };
	const TCHAR* const ClientWords[] = { TEXT("riders_seen"), TEXT("riders_held"), TEXT("riders_jumped"), TEXT("noground"), TEXT("noground_near"), TEXT("bodies_off"), TEXT("floorless"), TEXT("near"), TEXT("missing"), TEXT("far") };
	const TCHAR* const BodyKey = TEXT("body:");

	template <SIZE_T N>
	bool IsOneOf(const FString& Word, const TCHAR* const (&Words)[N])
	{
		for (const TCHAR* Known : Words)
		{
			if (Word.Equals(Known, ESearchCase::CaseSensitive))
			{
				return true;
			}
		}
		return false;
	}

	/** Letters, digits and _ (ASCII), 1 to MostWord of them. */
	bool IsPlainWord(const FString& Text)
	{
		if (Text.IsEmpty() || Text.Len() > MostWord)
		{
			return false;
		}
		for (const TCHAR Letter : Text)
		{
			if (!(Letter < 128 && (FChar::IsAlnum(Letter) || Letter == TEXT('_'))))
			{
				return false;
			}
		}
		return true;
	}

	/** A whole number of at most nine digits, with a minus in front if it is below 0. */
	bool IsWhole(const FString& Text)
	{
		const int32 From = Text.StartsWith(TEXT("-")) ? 1 : 0;
		if (Text.Len() <= From || Text.Len() - From > 9)
		{
			return false;
		}
		for (int32 Index = From; Index < Text.Len(); ++Index)
		{
			if (!FChar::IsDigit(Text[Index]))
			{
				return false;
			}
		}
		return true;
	}
}

bool FBSNetPeople::Check(const FString& TagAndExpectations, FString& OutWhy)
{
	using namespace BSNetPeopleRules;
	if (TagAndExpectations.Len() > MostLetters)
	{
		OutWhy = FString::Printf(TEXT("more than %d letters"), MostLetters);
		return false;
	}
	TArray<FString> Words;
	TagAndExpectations.ParseIntoArrayWS(Words);
	if (Words.Num() < 1 || !IsPlainWord(Words[0]))
	{
		OutWhy = FString::Printf(TEXT("no tag of 1 to %d letters, digits or _ first"), MostWord);
		return false;
	}
	if (Words.Num() - 1 > MostPairs)
	{
		OutWhy = FString::Printf(TEXT("more than %d pairs"), MostPairs);
		return false;
	}
	for (int32 Index = 1; Index < Words.Num(); ++Index)
	{
		FString Key;
		FString Value;
		if (!Words[Index].Split(TEXT("="), &Key, &Value) || Key.IsEmpty() || Value.IsEmpty())
		{
			OutWhy = FString::Printf(TEXT("pair %d is not key=value"), Index);
			return false;
		}
		if (Key.StartsWith(BodyKey, ESearchCase::CaseSensitive))
		{
			if (!IsPlainWord(Key.Mid(FCString::Strlen(BodyKey))) || !IsWhole(Value))
			{
				OutWhy = FString::Printf(TEXT("pair %d is not body:<a person's id>=<a whole number>"), Index);
				return false;
			}
			continue;
		}
		const bool bCompared = Key.RemoveFromEnd(TEXT("_over"), ESearchCase::CaseSensitive) || Key.RemoveFromEnd(TEXT("_under"), ESearchCase::CaseSensitive);
		if (!IsOneOf(Key, LineWords))
		{
			OutWhy = FString::Printf(TEXT("pair %d names no word of the line"), Index);
			return false;
		}
		if (bCompared ? (Key == TEXT("places") || !IsWhole(Value)) : !IsPlainWord(Value))
		{
			OutWhy = FString::Printf(TEXT("pair %d: %s"), Index, bCompared ? TEXT("a number of the line against a whole number only") : TEXT("a value of letters, digits or _ only"));
			return false;
		}
	}
	return true;
}

bool FBSNetPeople::Write(const UWorld* World, const FString& TagAndExpectations)
{
	using namespace BSNetPeopleRules;
	FString Why;
	if (!World || !Check(TagAndExpectations, Why))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSNetPeople: want <tag> [key=value ...] (%s)"), World ? *Why : TEXT("no world"));
		return false;
	}
	TArray<FString> Words;
	TagAndExpectations.ParseIntoArrayWS(Words);
	const FString& Tag = Words[0];
	const FString Here = FBSNetTools::Side(World);
	const bool bServer = FBSNet::IsDedicatedServer(World);
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(World);
	if (!People)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s people: NO (this world has no people's subsystem)"), *Tag, *Here);
		return false;
	}
	const UBSNpcSettings* Settings = UBSNpcSettings::Get();
	const double NearRadius = Settings->BodyRadius;
	const double FarRadius = NearRadius * FMath::Max(Settings->BodyRadiusSlack, 1.f);
	const APlayerController* Controller = bServer ? nullptr : World->GetFirstPlayerController();
	const APawn* Own = Controller ? Controller->GetPawn() : nullptr;

	// Each person by his id, which of several, his place across the ground to the whole decimetre and his floor, in one
	// order: every machine that has everyone at the same place makes the same fingerprint of it.
	const FBSNpcData& Data = People->GetData();
	int32 Design = 0;   // (the bodies the design gives: each person's count, as the people's start places them)
	for (const FBSNpcSpec& Spec : Data.Npcs)
	{
		Design += Spec.Count;
	}
	TArray<FString> Places;
	TSet<FString> Seen;
	TMap<FName, int32> AtPlace;
	TArray<int32> Copies;   // (each person of the design: how many copies of them there are here)
	Copies.SetNumZeroed(Data.Npcs.Num());
	int32 WrongCount = 0;   // (copies whose number the design does not give, and people of the design with too few or too many)
	int32 Unknown = 0;
	int32 Twice = 0;
	int32 Away = 0;
	int32 Riders = 0;
	int32 Bodies = 0;
	int32 NoGround = 0;
	int32 NoGroundNear = 0;
	int32 Off = 0;
	int32 Floorless = 0;
	int32 Near = 0;
	int32 Missing = 0;
	int32 Far = 0;
	for (const FBSNpcPerson& Person : People->GetPeople())
	{
		const FName Id = Data.Npcs.IsValidIndex(Person.Spec) ? Data.Npcs[Person.Spec].Id : FName();
		if (Id.IsNone())
		{
			++Unknown;
			continue;
		}
		++Copies[Person.Spec];
		WrongCount += Person.Copy < 0 || Person.Copy >= Data.Npcs[Person.Spec].Count ? 1 : 0;
		const FString Who = FString::Printf(TEXT("%s#%d"), *Id.ToString(), Person.Copy);
		bool bAgain = false;
		Seen.Add(Who, &bAgain);
		Twice += bAgain ? 1 : 0;
		const FString Floor = Person.bHasHeight ? FString::Printf(TEXT("%lld"), FMath::RoundToInt64(Person.Height / 10.0)) : FString(TEXT("-"));
		// (A rider of a patrol is on his road, by the server's clock: his post stands for him here, and riders_off says
		// whether he is where the clock has him.)
		const FVector2D Place = Person.bPatrols ? Person.StartPos : FVector2D(Person.Pos.X, Person.Pos.Y);
		Places.Add(FString::Printf(TEXT("%s:%lld,%lld,%s"), *Who, FMath::RoundToInt64(Place.X / 10.0), FMath::RoundToInt64(Place.Y / 10.0), *Floor));
		Away += FVector2D::Distance(Place, Person.StartPos) > 1.0 ? 1 : 0;
		Riders += Person.bPatrols ? 1 : 0;
		NoGround += Person.bNoGround ? 1 : 0;
		const ABSNpcCharacter* Body = Person.Body.Get();
		if (Body)
		{
			++Bodies;
			// At his place: across, and his feet on the ground found under it (the body stands on its capsule's foot).
			const FVector At = Body->GetActorLocation();
			const UCapsuleComponent* Capsule = Body->GetCapsuleComponent();
			const double Feet = At.Z - (Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 0.0);
			const bool bAtPlace = FVector::Dist2D(At, Person.Pos) <= 50.0 && Person.bGrounded && FMath::Abs(Feet - Person.Pos.Z) <= 30.0;
			Off += bAtPlace ? 0 : 1;
			// And ground under the body now, by a fresh look (bodies_off holds it to the ground found when it was made; a
			// body over a floor that has gone would keep its place, with no ground and not missing either).
			// The body's movement's own floor check where it stands (a sweep of its capsule): a floor it may walk on, at
			// most 30 cm under its feet (as bodies_off allows), or into the capsule's round foot no deeper than that floor's
			// own slope puts it there, when its feet stand on the ground found under its middle (radius x (1 / the floor's
			// normal z - 1), and a centimetre); what is higher, or further below, does not count.
			const UCharacterMovementComponent* Moves = Body->GetCharacterMovement();
			FFindFloorResult Under;
			if (Moves && Moves->UpdatedComponent)
			{
				Moves->FindFloor(At, Under, false);
			}
			const float Round = Capsule ? Capsule->GetScaledCapsuleRadius() : 0.f;
			const float FloorZ = FMath::Clamp(static_cast<float>(Under.HitResult.ImpactNormal.Z), 0.1f, 1.f);
			const float Into = Round * (1.f / FloorZ - 1.f) + 1.f;
			const float Gap = Under.GetDistanceToFloor();
			Floorless += Under.IsWalkableFloor() && Gap >= -Into && Gap <= 30.f ? 0 : 1;
			if (bAtPlace)
			{
				++AtPlace.FindOrAdd(Id);
			}
		}
		if (Own)
		{
			const double Distance = FVector::Dist2D(Person.Pos, Own->GetActorLocation());
			Near += Body && Distance <= NearRadius ? 1 : 0;
			Missing += !Body && !Person.bNoGround && Distance <= NearRadius ? 1 : 0;
			// (Those near with no ground under them are no body and not missing either: counted on their own, so that a
			// test can hold them to 0 where it stands.)
			NoGroundNear += Person.bNoGround && Distance <= NearRadius ? 1 : 0;
			Far += Body && Distance > FarRadius ? 1 : 0;
		}
	}
	for (int32 Spec = 0; Spec < Data.Npcs.Num(); ++Spec)
	{
		WrongCount += Copies[Spec] != Data.Npcs[Spec].Count ? 1 : 0;
	}
	Places.Sort();
	const uint32 Print = FCrc::StrCrc32(*FString::Join(Places, TEXT(";")));

	TArray<TPair<FString, FString>> Fields;
	auto ClientsOnly = [bServer](int32 Number) { return bServer ? FString(TEXT("na")) : FString::FromInt(Number); };
	Fields.Emplace(TEXT("people"), FString::FromInt(People->GetPeople().Num()));
	Fields.Emplace(TEXT("design"), FString::FromInt(Design));
	Fields.Emplace(TEXT("unknown"), FString::FromInt(Unknown));
	Fields.Emplace(TEXT("twice"), FString::FromInt(Twice));
	Fields.Emplace(TEXT("wrong_count"), FString::FromInt(WrongCount));
	Fields.Emplace(TEXT("places"), FString::Printf(TEXT("%08x"), Print));
	Fields.Emplace(TEXT("away"), FString::FromInt(Away));
	Fields.Emplace(TEXT("riders"), FString::FromInt(Riders));
	UBSNpcSubsystem::FRidersHere RidersHere;
	const FString RidersAt = People->DescribeRiders(RidersHere);
	Fields.Emplace(TEXT("riders_off"), FString::FromInt(RidersHere.Off));
	Fields.Emplace(TEXT("riders_seen"), ClientsOnly(RidersHere.Seen));
	Fields.Emplace(TEXT("riders_held"), ClientsOnly(RidersHere.Held));
	Fields.Emplace(TEXT("riders_jumped"), ClientsOnly(RidersHere.Jumps));
	Fields.Emplace(TEXT("bodies"), FString::FromInt(Bodies));
	Fields.Emplace(TEXT("noground"), ClientsOnly(NoGround));
	Fields.Emplace(TEXT("noground_near"), Own || bServer ? ClientsOnly(NoGroundNear) : FString(TEXT("nohero")));
	Fields.Emplace(TEXT("bodies_off"), ClientsOnly(Off));
	Fields.Emplace(TEXT("floorless"), ClientsOnly(Floorless));
	Fields.Emplace(TEXT("near"), Own || bServer ? ClientsOnly(Near) : FString(TEXT("nohero")));
	Fields.Emplace(TEXT("missing"), Own || bServer ? ClientsOnly(Missing) : FString(TEXT("nohero")));
	Fields.Emplace(TEXT("far"), Own || bServer ? ClientsOnly(Far) : FString(TEXT("nohero")));
	FString Line;
	for (const TPair<FString, FString>& Field : Fields)
	{
		Line += FString::Printf(TEXT(" %s=%s"), *Field.Key, *Field.Value);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSNetPeople %s %s%s"), *Tag, *Here, *Line);
	UE_LOG(LogBrokenSky, Display, TEXT("BSNetRiders %s %s: %s"), *Tag, *Here, RidersAt.IsEmpty() ? TEXT("nobody rides") : *RidersAt);

	// Always: as many people as the design gives, everyone named once by a person of the design, each person of the
	// design as many times as it gives (a missing villager and an extra trader would leave the sum right); and a
	// server has no bodies.
	bool bAllHold = true;
	auto Always = [&](const TCHAR* Key, int32 Is)
	{
		const bool bYes = Is == 0;
		bAllHold &= bYes;
		if (bYes)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s people always %s=0: yes"), *Tag, *Here, Key);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s people always %s=0: NO (it is %d)"), *Tag, *Here, Key, Is);
		}
	};
	if (People->GetPeople().Num() == Design)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s people always people=design (%d): yes"), *Tag, *Here, Design);
	}
	else
	{
		bAllHold = false;
		UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s people always people=design: NO (%d people, the design gives %d)"), *Tag, *Here,
			People->GetPeople().Num(), Design);
	}
	Always(TEXT("unknown"), Unknown);
	Always(TEXT("twice"), Twice);
	Always(TEXT("wrong_count"), WrongCount);
	if (bServer)
	{
		Always(TEXT("bodies"), Bodies);
	}

	for (int32 Index = 1; Index < Words.Num(); ++Index)
	{
		const FString& Pair = Words[Index];
		FString Key;
		FString Value;
		Pair.Split(TEXT("="), &Key, &Value);
		FString Is;
		bool bYes = false;
		FString Note;
		if (Key.StartsWith(BodyKey, ESearchCase::CaseSensitive))
		{
			// body:<id>=n: how many bodies of that person stand at their place here. An id the design has not is a fault.
			// (Looked up, never added to the name table: a name no person of the design has is not one at all.)
			const FName Id(*Key.Mid(FCString::Strlen(BodyKey)), FNAME_Find);
			if (Id.IsNone() || !Data.Npcs.ContainsByPredicate([&Id](const FBSNpcSpec& Spec) { return Spec.Id == Id; }))
			{
				Is = TEXT("no such person in the design");
			}
			else if (bServer)
			{
				bYes = true;
				Note = TEXT(" (a server makes no bodies: its own check is that it has none)");
			}
			else
			{
				Is = FString::FromInt(AtPlace.FindRef(Id));
				bYes = Is == Value;
			}
		}
		else
		{
			const int32 How = Key.RemoveFromEnd(TEXT("_over")) ? 1 : Key.RemoveFromEnd(TEXT("_under")) ? -1 : 0;
			const TPair<FString, FString>* Field = Fields.FindByPredicate([&Key](const TPair<FString, FString>& Each) { return Each.Key == Key; });
			Is = Field ? Field->Value : FString(TEXT("not a word of the line"));
			if (Field && bServer && (Key == TEXT("bodies") || IsOneOf(Key, ClientWords)))
			{
				bYes = true;
				Note = TEXT(" (a client's word: a server makes no bodies, and its own check is that it has none)");
			}
			else if (Field && How != 0)
			{
				// (Check let only whole numbers through; the line's own words here are whole numbers, or nohero: no.)
				bYes = IsWhole(Field->Value) && (How > 0 ? FCString::Atoi64(*Field->Value) > FCString::Atoi64(*Value) : FCString::Atoi64(*Field->Value) < FCString::Atoi64(*Value));
			}
			else if (Field)
			{
				bYes = Field->Value == Value;
			}
		}
		bAllHold &= bYes;
		if (bYes)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s people %s: yes%s"), *Tag, *Here, *Pair, *Note);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s people %s: NO (it is %s)"), *Tag, *Here, *Pair, *Is);
		}
	}
	return bAllHold;
}

void FBSNetPeople::ServerAsk(UWorld* World, const FString& TagAndExpectations)
{
	if (!World)
	{
		return;
	}
	FString Why;
	if (!Check(TagAndExpectations, Why))
	{
		// (A word from a client of a server started for tests (the only one that hears it: ServerTest). Counted, and said
		// the first few times and then ever more seldom; the words themselves never reach the log or another machine.)
		static int32 Refused = 0;
		++Refused;
		FBSNetRequests::Count(TEXT("net.people_refused"));
		if (Refused <= 8 || FMath::IsPowerOfTwo(Refused))
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetPeople: a word this test does not take (%s): nothing written, no client asked (%d such words so far)"), *Why, Refused);
		}
		return;
	}
	Write(World, TagAndExpectations);
	TArray<FString> Words;
	TagAndExpectations.ParseIntoArrayWS(Words);
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		if (UBSNetPlayerComponent* Part = Controller ? Controller->FindComponentByClass<UBSNetPlayerComponent>() : nullptr)
		{
			Part->ClientRun(TEXT("BSNetPeopleHere ") + TagAndExpectations);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s server people: NO (a player's controller has no network part: its client cannot be asked)"), *Words[0]);
		}
	}
}

#if !UE_BUILD_SHIPPING && !BS_PUBLIC_BUILD // piece L: no test words in a public build
namespace BSNetPeopleLocal
{
	void CommandPeople(const TArray<FString>& Args, UWorld* World)
	{
		const FString Text = FString::Join(Args, TEXT(" "));
		if (FBSNet::IsJoinedClient(World))
		{
			// The server writes its line and asks every client for its own.
			if (UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World))
			{
				Part->ServerTest(TEXT("people"), Text);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s people: NO (this client has no network part of its player: the server cannot be asked)"),
					Args.Num() > 0 ? *Args[0].Left(BSNetPeopleRules::MostWord) : TEXT("?"), *FBSNetTools::Side(World));
			}
			return;
		}
		if (FBSNet::IsDedicatedServer(World))
		{
			FBSNetPeople::ServerAsk(World, Text);
			return;
		}
		FBSNetPeople::Write(World, Text);
	}

	void CommandPeopleHere(const TArray<FString>& Args, UWorld* World)
	{
		FBSNetPeople::Write(World, FString::Join(Args, TEXT(" ")));
	}

	/** A rider of a patrol is somewhere else at every start: the hero is put beside the place he comes by in a moment. */
	void CommandMeetRider(const TArray<FString>& Args, UWorld* World)
	{
		const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(World);
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		FVector At;
		FVector Heading;
		bool bRests = false;
		if (Args.Num() != 4 || !People || !Part || !People->FindRider(FName(*Args[0]), FCString::Atoi(*Args[1]), FCString::Atof(*Args[2]), At, Heading, bRests))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetMeetRider %s: NO (want <npc id> <copy> <seconds ahead> <cm beside his way>, a rider of a patrol, on a client joined to a server)"), *FString::Join(Args, TEXT(" ")));
			return;
		}
		// At his right hand for a distance over 0; looking back to where he comes from, and across his way.
		const FVector Right(-Heading.Y, Heading.X, 0.0);
		const FVector Stand = At + Right * FCString::Atod(*Args[3]);
		const FVector Look = At - Heading * 600.0 - Stand;
		const FString Words = FString::Printf(TEXT("%.0f %.0f ground %.1f"), Stand.X, Stand.Y, Look.Rotation().Yaw);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetMeetRider %s: he comes by x=%.0f y=%.0f; the hero stands at %s"), *FString::Join(Args, TEXT(" ")), At.X, At.Y, *Words);
		Part->ServerTest(TEXT("place"), Words);
	}

	/** The script waits until that rider has so many seconds of road before his next rest. */
	void CommandWaitRider(const TArray<FString>& Args, UWorld* World)
	{
		IBSPlayerKeys* Keys = World ? Cast<IBSPlayerKeys>(World->GetFirstPlayerController()) : nullptr;
		const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(World);
		FVector At;
		FVector Heading;
		bool bRests = false;
		if (Args.Num() != 3 || !Keys || !People || !People->FindRider(FName(*Args[0]), FCString::Atoi(*Args[1]), 0.f, At, Heading, bRests))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetWaitRider %s: NO (want <npc id> <copy> <seconds>, a rider of a patrol, in a test's script)"), *FString::Join(Args, TEXT(" ")));
			return;
		}
		const FName Id(*Args[0]);
		const int32 Copy = FCString::Atoi(*Args[1]);
		const float Seconds = FCString::Atof(*Args[2]);
		const TWeakObjectPtr<const UBSNpcSubsystem> Weak(People);
		Keys->HoldTestUntil([Weak, Id, Copy, Seconds]()
		{
			const UBSNpcSubsystem* Them = Weak.Get();
			if (!Them)
			{
				return false;
			}
			for (float Ahead = 0.f; Ahead <= Seconds; Ahead += 1.f)
			{
				FVector Where;
				FVector Looks;
				bool bStands = false;
				if (!Them->FindRider(Id, Copy, Ahead, Where, Looks, bStands) || bStands)
				{
					return false;
				}
			}
			return true;
		}, 0.01f, Seconds + 40.f, FString::Printf(TEXT("%s#%d to have %.0f s of road before him"), *Args[0], Copy, Seconds),
			[]() { UE_LOG(LogBrokenSky, Error, TEXT("BSNetWaitRider: NO (he did not)")); });
	}

	void CommandRidersRule(const TArray<FString>& Args, UWorld* World)
	{
		const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(World);
		FString What;
		const bool bHolds = People && People->CheckPatrolRule(What);
		const FString Tag = Args.Num() > 0 ? Args[0].Left(BSNetPeopleRules::MostWord) : FString(TEXT("riders_rule"));
		if (bHolds)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetRidersRule %s: PASS, %s"), *Tag, *What);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetRidersRule %s: FAIL, %s"), *Tag, What.IsEmpty() ? TEXT("nobody rides here") : *What);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GBSNetWaitRider(TEXT("BSNetWaitRider"),
		TEXT("BSNetWaitRider <npc id> <copy> <seconds>: the script waits until that rider of a patrol has so many seconds of road before his next rest (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandWaitRider));
	FAutoConsoleCommandWithWorldAndArgs GBSNetRidersRule(TEXT("BSNetRidersRule"),
		TEXT("BSNetRidersRule <tag>: the rule of the patrol riders' places, worked through over two rounds of each on this machine (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandRidersRule));
	FAutoConsoleCommandWithWorldAndArgs GBSNetMeetRider(TEXT("BSNetMeetRider"),
		TEXT("BSNetMeetRider <npc id> <copy> <seconds ahead> <cm beside his way>: the server puts this client's hero where that rider of a patrol comes by in so many seconds (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandMeetRider));
	FAutoConsoleCommandWithWorldAndArgs GBSNetPeople(TEXT("BSNetPeople"),
		TEXT("BSNetPeople <tag> [people=n places=<print> away=0 riders=0 bodies_over=n bodies_off=0 missing=0 far=0 body:<id>=n ...]: the server and every client write their line of the people, and check the pairs (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandPeople));
	FAutoConsoleCommandWithWorldAndArgs GBSNetPeopleHere(TEXT("BSNetPeopleHere"),
		TEXT("BSNetPeopleHere <tag> [key=value ...]: this machine's own line of BSNetPeople (the server asks each client for it; a client's script asks for its own)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandPeopleHere));
}
#endif
