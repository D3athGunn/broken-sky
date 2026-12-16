#include "BSNetRequests.h"
#include "BSNet.h"
#include "BSNetCheater.h"
#include "BSHeroPawn.h"
#include "BSNetPlayerComponent.h"
#include "BSNetTools.h"
#include "BSNetSettings.h"
#include "BrokenSky.h"
#include "Engine/World.h"
#include "UObject/CoreNet.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

int32 FBSNetRequests::Taken = 0;
int32 FBSNetRequests::Dropped = 0;
int32 FBSNetRequests::Unknown = 0;
TMap<FString, int32> FBSNetRequests::Counts;
TSet<FString> FBSNetRequests::Countable = {TEXT("requests.kept_order_given"), TEXT("requests.kept_order_lost"), TEXT("requests.kept_orders_other_hero")};
TSet<FString> FBSNetRequests::CountableForHero;
float FBSNetRequests::TestRequestsPerSecond = 0.f;
int64 FBSNetRequests::Refused = 0;
int64 FBSNetRequests::Dealt = 0;

namespace
{
	/** The player from afar whose hero this is, on the server: his part, or none. */
	UBSNetPlayerComponent* PlayerOf(const AActor* Hero)
	{
		const APawn* Pawn = Cast<APawn>(Hero);
		const APlayerController* Player = Pawn ? Cast<APlayerController>(Pawn->GetController()) : Cast<APlayerController>(Hero);
		return Player && Player->GetNetConnection() ? Player->FindComponentByClass<UBSNetPlayerComponent>() : nullptr;
	}
}

void FBSNetRequests::Refuse(const AActor* Hero, FName Kind, const TCHAR* Why, bool bEveryday)
{
	UBSNetPlayerComponent* Player = PlayerOf(Hero);
	if (!Player)
	{
		return;   // nobody from afar asked: an AI player, or the one hero of single player
	}
	++Refused;
	Count(*(TEXT("refused.") + Kind.ToString()));
	int32 LeftOut = 0;
	if (Player->NoteRefusal(Kind, Why, bEveryday, LeftOut))
	{
		const APlayerController* Controller = Cast<APlayerController>(Hero);
		const AActor* Body = Controller ? Controller->GetPawn() : Hero;
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetRefused: %s's %s: %s%s"), Body ? *IBSHeroPawn::NameOf(Body) : TEXT("a player"), *Kind.ToString(), Why,
			LeftOut > 0 ? *FString::Printf(TEXT(" (and %d refusals of his since the last line)"), LeftOut) : TEXT(""));
	}
}

void FBSNetRequests::NoteTime(const AActor* Hero, FName What, double Seconds, TFunctionRef<FString()> Detail)
{
	static double NextLine = 0.0;
	static int32 LeftOut = 0;
	if (Seconds < 0.02)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (Now < NextLine)
	{
		++LeftOut;
		return;
	}
	NextLine = Now + 1.0;
	const APlayerController* Controller = Cast<APlayerController>(Hero);
	const AActor* Body = Controller ? Controller->GetPawn() : Hero;
	UE_LOG(LogBrokenSky, Display, TEXT("BSNetSlow: %s's %s took the server %.1f ms%s%s"), Body ? *IBSHeroPawn::NameOf(Body) : TEXT("a player"), *What.ToString(), Seconds * 1000.0, *Detail(),
		LeftOut > 0 ? *FString::Printf(TEXT(" (and %d more since the last line)"), LeftOut) : TEXT(""));
	LeftOut = 0;
}

FBSNetRequests::FLines::FLines(const AActor* HeroOrPlayer)
{
#if !NO_LOGGING
	UBSNetPlayerComponent* Player = PlayerOf(HeroOrPlayer);
	if (Player && !Player->TakeLineCredit() && LogBrokenSky.GetVerbosity() > ELogVerbosity::Warning)
	{
		bQuiet = true;
		Was = static_cast<uint8>(LogBrokenSky.GetVerbosity());
		LogBrokenSky.SetVerbosity(ELogVerbosity::Warning);
	}
#endif
}

FBSNetRequests::FLines::~FLines()
{
#if !NO_LOGGING
	if (bQuiet)
	{
		LogBrokenSky.SetVerbosity(static_cast<ELogVerbosity::Type>(Was));
	}
#endif
}

bool FBSNetRequests::TakeCall(const AActor* Hero, FName Call)
{
	UBSNetPlayerComponent* Player = PlayerOf(Hero);
	if (!Player || Player->TakeCallCredit())
	{
		return true;
	}
	Count(TEXT("net.calls_dropped"));
	Refuse(Hero, Call, TEXT("too many calls a second"));
	return false;
}

FString FBSNetRequests::HeroCountName(const AActor* Hero)
{
	return Hero ? IBSHeroPawn::NameOf(Hero).Replace(TEXT(" "), TEXT("_")) : FString();
}

void FBSNetRequests::CountFor(const TCHAR* What, const AActor* Hero)
{
	Count(What);
	if (FBSNetTools::TestsAllowed())
	{
		const FString Name = HeroCountName(Hero);
		if (!Name.IsEmpty())
		{
			Count(*(FString(What) + TEXT("_") + Name));
		}
	}
}

namespace
{
	TMap<FName, FBSNetRequests::FHandler>& Handlers()
	{
		static TMap<FName, FBSNetRequests::FHandler> Map;
		return Map;
	}

	TMap<FName, FBSNetRequests::FHandler>& OverLimitHandlers()
	{
		static TMap<FName, FBSNetRequests::FHandler> Map;
		return Map;
	}

	TMap<FName, FBSNetRequests::FIntent>& KeptKinds()
	{
		static TMap<FName, FBSNetRequests::FIntent> Map;
		return Map;
	}

	TMap<FName, FBSNetRequests::FNoticeHandler>& NoticeHandlers()
	{
		static TMap<FName, FBSNetRequests::FNoticeHandler> Map;
		return Map;
	}
}

namespace
{
	/** A list's length: written to its ceiling (the rest is not sent, with a warning); read, at most the ceiling by the
	 *  number's own width. False if the archive is broken. */
	bool SerializeCount(FArchive& Ar, int32& Num, int32 Most, const TCHAR* What)
	{
		if (Ar.IsSaving() && Num > Most)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetArgs: %d %s, more than the %d a request or notice carries: the first %d are sent"), Num, What, Most, Most);
		}
		uint32 Value = static_cast<uint32>(FMath::Clamp(Num, 0, Most));
		Ar.SerializeInt(Value, static_cast<uint32>(Most) + 1);
		Num = static_cast<int32>(FMath::Min(Value, static_cast<uint32>(Most)));
		return !Ar.IsError();
	}

	/** Text as UTF-8 to a ceiling of bytes: written cut at a letter's start; read into Out. False if the archive broke. */
	bool SerializeText(FArchive& Ar, FString& Text, int32 MostBytes, const TCHAR* What)
	{
		if (Ar.IsLoading())
		{
			int32 Bytes = 0;
			if (!SerializeCount(Ar, Bytes, MostBytes, What))
			{
				return false;
			}
			TArray<uint8, TInlineAllocator<256>> Buffer;
			Buffer.SetNumUninitialized(Bytes);
			if (Bytes > 0)
			{
				Ar.Serialize(Buffer.GetData(), Bytes);
			}
			if (Ar.IsError())
			{
				return false;
			}
			const auto Wide = StringCast<TCHAR>(reinterpret_cast<const UTF8CHAR*>(Buffer.GetData()), Bytes);
			Text = FString::ConstructFromPtrSize(Wide.Get(), Wide.Length());
			return true;
		}
		const auto Utf8 = StringCast<UTF8CHAR>(*Text, Text.Len());
		int32 Bytes = Utf8.Length();
		if (Bytes > MostBytes)
		{
			// Cut at the ceiling, back to the start of a letter (a letter of UTF-8 is not split).
			Bytes = MostBytes;
			while (Bytes > 0 && (static_cast<uint8>(Utf8.Get()[Bytes]) & 0xC0) == 0x80)
			{
				--Bytes;
			}
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetArgs: %d bytes of %s, more than the %d a request or notice carries: cut"), Utf8.Length(), What, MostBytes);
		}
		SerializeCount(Ar, Bytes, MostBytes, What);
		if (Bytes > 0)
		{
			Ar.Serialize(const_cast<UTF8CHAR*>(Utf8.Get()), Bytes);
		}
		return !Ar.IsError();
	}
}

bool FBSNetArgs::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	bOutSuccess = false;
	const bool bLoading = Ar.IsLoading();

	int32 Num = Names.Num();
	if (!SerializeCount(Ar, Num, MostNames, TEXT("names")))
	{
		return true;
	}
	if (bLoading)
	{
		Names.SetNum(Num);
	}
	for (int32 Index = 0; Index < Num; ++Index)
	{
		if (!FBSNetName::SerializeName(Ar, Names[Index]))
		{
			return true;
		}
	}

	Num = Ints.Num();
	if (!SerializeCount(Ar, Num, MostInts, TEXT("whole numbers")))
	{
		return true;
	}
	if (bLoading)
	{
		Ints.SetNum(Num);
	}
	for (int32 Index = 0; Index < Num; ++Index)
	{
		Ar << Ints[Index];
	}

	Num = Floats.Num();
	if (!SerializeCount(Ar, Num, MostFloats, TEXT("decimals")))
	{
		return true;
	}
	if (bLoading)
	{
		Floats.SetNum(Num);
	}
	for (int32 Index = 0; Index < Num; ++Index)
	{
		Ar << Floats[Index];
		if (bLoading && !FMath::IsFinite(Floats[Index]))
		{
			Floats[Index] = 0.f;   // no handler is asked to deal with what is no number
		}
	}

	// Actors need the connection's map of objects; without one none are sent, and one that says it has some fails.
	Num = Map ? Actors.Num() : 0;
	if (!SerializeCount(Ar, Num, MostActors, TEXT("actors")))
	{
		return true;
	}
	if (bLoading && Num > 0 && !Map)
	{
		Ar.SetError();
		return true;
	}
	if (bLoading)
	{
		Actors.SetNum(Num);
	}
	for (int32 Index = 0; Index < Num; ++Index)
	{
		// One this machine does not know (gone, or not yet sent to it) arrives as none.
		UObject* Object = bLoading ? nullptr : Actors[Index].Get();
		if (Map)
		{
			Map->SerializeObject(Ar, AActor::StaticClass(), Object);
		}
		if (bLoading)
		{
			Actors[Index] = Cast<AActor>(Object);
		}
	}

	if (!SerializeText(Ar, Text, MostTextBytes, TEXT("text")))
	{
		return true;
	}
	bOutSuccess = !Ar.IsError();
	return true;
}

bool FBSNetName::SerializeName(FArchive& Ar, FName& Name)
{
	if (Ar.IsLoading())
	{
		FString Word;
		if (!SerializeText(Ar, Word, FBSNetArgs::MostNameBytes, TEXT("a name")))
		{
			return false;
		}
		// (A nul inside it would end the name early: another name.)
		const bool bNul = FCString::Strlen(*Word) != Word.Len();
		Name = Word.IsEmpty() || bNul ? FName() : FName(*Word, FNAME_Find);
		return true;
	}
	FString Word = Name.IsNone() ? FString() : Name.ToString();
	if (FPlatformString::ConvertedLength<UTF8CHAR>(*Word, Word.Len()) > FBSNetArgs::MostNameBytes)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSNetName: '%s' is longer than the %d bytes a name carries: none is sent"), *Word.Left(64), FBSNetArgs::MostNameBytes);
		Word.Reset();
	}
	return SerializeText(Ar, Word, FBSNetArgs::MostNameBytes, TEXT("a name"));
}

bool FBSNetName::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	bOutSuccess = SerializeName(Ar, Value) && !Ar.IsError();
	return true;
}

FString FBSNetArgs::Describe() const
{
	TArray<FString> Parts;
	for (const FName Each : Names)
	{
		Parts.Add(Each.ToString());
	}
	for (const int32 Each : Ints)
	{
		Parts.Add(FString::FromInt(Each));
	}
	for (const float Each : Floats)
	{
		Parts.Add(FString::SanitizeFloat(Each));
	}
	for (const TObjectPtr<AActor>& Each : Actors)
	{
		Parts.Add(GetNameSafe(Each.Get()));
	}
	if (!Text.IsEmpty())
	{
		// A text's words (a player's chat) go to a log only in a game started for tests; else only how long it is. There,
		// a control character, a break of the line or paragraph, a mark that turns the writing's direction and each
		// half of a pair are written as <U+XXXX>: a text must never start a log line of its own (a test's reading takes
		// its verdicts from the log), nor turn the rest of its line around for a person reading it.
		if (FBSNetTools::TestsAllowed())
		{
			FString Shown;
			for (const TCHAR Letter : Text.Left(80))
			{
				const uint32 Code = static_cast<uint32>(Letter);
				const bool bEscape = Code < 0x20 || (Code >= 0x7F && Code <= 0x9F) || Code == 0x2028 || Code == 0x2029
					|| Code == 0x061C || Code == 0x200E || Code == 0x200F || (Code >= 0x202A && Code <= 0x202E)
					|| (Code >= 0x2066 && Code <= 0x2069) || (Code >= 0xD800 && Code <= 0xDFFF);
				Shown += bEscape ? FString::Printf(TEXT("<U+%04X>"), Code) : FString(1, &Letter);
			}
			Parts.Add(FString::Printf(TEXT("\"%s\""), *Shown));
		}
		else
		{
			Parts.Add(FString::Printf(TEXT("(a text of %d characters)"), Text.Len()));
		}
	}
	return FString::Join(Parts, TEXT(" "));
}

void FBSNetRequests::Handle(FName Kind, FHandler Handler)
{
	Handlers().Add(Kind, MoveTemp(Handler));
}

void FBSNetRequests::GetKinds(TArray<FName>& Out)
{
	Handlers().GetKeys(Out);
}

void FBSNetRequests::HandleOverLimit(FName Kind, FHandler Handler)
{
	OverLimitHandlers().Add(Kind, MoveTemp(Handler));
}

void FBSNetRequests::KeepOverLimit(FName Kind, FIntent Intent)
{
	KeptKinds().Add(Kind, MoveTemp(Intent));
}

bool FBSNetRequests::IsKeptOverLimit(FName Kind, const FBSNetArgs& Args, FName& OutIntent)
{
	OutIntent = NAME_None;
	const FIntent* Intent = KeptKinds().Find(Kind);
	if (!Intent)
	{
		return false;
	}
	if (*Intent)
	{
		OutIntent = (*Intent)(Args);
	}
	return true;
}

void FBSNetRequests::ReceiveOverLimit(APlayerController* From, FName Kind, const FBSNetArgs& Args)
{
	if (const FHandler* Handler = OverLimitHandlers().Find(Kind))
	{
		(*Handler)(From, From ? From->GetPawn() : nullptr, Args);
	}
}

float FBSNetRequests::RequestsPerSecond()
{
	return FMath::Max(TestRequestsPerSecond > 0.f ? TestRequestsPerSecond : UBSNetSettings::Get()->RequestsPerSecond, 0.1f);
}

void FBSNetRequests::HandleNotice(FName Kind, FNoticeHandler Handler)
{
	NoticeHandlers().Add(Kind, MoveTemp(Handler));
}

bool FBSNetRequests::Send(const UWorld* World, FName Kind, const FBSNetArgs& Args)
{
	if (!FBSNet::IsJoinedClient(World))
	{
		return false;
	}
	if (UBSNetPlayerComponent* Own = UBSNetPlayerComponent::Local(World))
	{
		Own->ServerRequest(Kind, Args);
		Count(*(TEXT("sent.") + Kind.ToString()));
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetRequest: %s not sent (no controller of this player yet): %s"), *Kind.ToString(), *Args.Describe());
	}
	// Sent or not, a joined client never acts for the server.
	return true;
}

bool FBSNetRequests::CanSend(const UWorld* World)
{
	return FBSNet::IsJoinedClient(World) && UBSNetPlayerComponent::Local(World) != nullptr;
}

void FBSNetRequests::Notify(APlayerController* To, FName Kind, const FBSNetArgs& Args)
{
	if (!To || !FBSNet::IsDedicatedServer(To->GetWorld()) || To->IsLocalController())
	{
		return;
	}
	if (UBSNetPlayerComponent* Theirs = To->FindComponentByClass<UBSNetPlayerComponent>())
	{
		Theirs->ClientNotice(Kind, Args);
	}
}

void FBSNetRequests::NotifyHero(const AActor* Hero, FName Kind, const FBSNetArgs& Args)
{
	const APawn* Pawn = Cast<APawn>(Hero);
	Notify(Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr, Kind, Args);
}

void FBSNetRequests::Receive(APlayerController* From, FName Kind, const FBSNetArgs& Args)
{
	const double Began = FPlatformTime::Seconds();
	const FLines Lines(From);
	const FBSNetAudit::FScope Audit(From ? From->GetPawn() : nullptr, Kind, &Args);   // (a test's eye: nothing in a game)
	const FHandler* Handler = Handlers().Find(Kind);
	if (!Handler)
	{
		CountOne(Unknown);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetRequest: %s from %s is no kind this server knows: dropped"), *Kind.ToString(), *GetNameSafe(From));
		return;
	}
	CountOne(Taken);
	(*Handler)(From, From ? From->GetPawn() : nullptr, Args);
	NoteTime(From, Kind, FPlatformTime::Seconds() - Began, []() { return FString(); });
}

void FBSNetRequests::ReceiveNotice(UWorld* World, FName Kind, const FBSNetArgs& Args)
{
	if (const FNoticeHandler* Handler = NoticeHandlers().Find(Kind))
	{
		(*Handler)(World, Args);
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetNotice: %s is no kind this client knows: %s"), *Kind.ToString(), *Args.Describe());
	}
}
