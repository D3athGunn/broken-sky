#include "BSEffectsData.h"
#include "BrokenSky.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	const TCHAR* const MomentWords[] = { TEXT("cast"), TEXT("swing"), TEXT("release"), TEXT("travel"), TEXT("impact"), TEXT("tell"), TEXT("rush"), TEXT("begin"), TEXT("ground"), TEXT("stand") };

	/** A number, or the first of a pair. */
	float ReadNumber(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key, float Fallback)
	{
		const TSharedPtr<FJsonValue> Value = Object->TryGetField(Key);
		if (!Value.IsValid())
		{
			return Fallback;
		}
		if (Value->Type == EJson::Array)
		{
			const TArray<TSharedPtr<FJsonValue>>& List = Value->AsArray();
			return List.Num() > 0 ? static_cast<float>(List[0]->AsNumber()) : Fallback;
		}
		double Number = 0.0;
		return Value->TryGetNumber(Number) ? static_cast<float>(Number) : Fallback;
	}

	/** A pair [a, b]; a single number is both. */
	FVector2f ReadPair(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key, const FVector2f& Fallback)
	{
		const TSharedPtr<FJsonValue> Value = Object->TryGetField(Key);
		if (!Value.IsValid())
		{
			return Fallback;
		}
		if (Value->Type == EJson::Array)
		{
			const TArray<TSharedPtr<FJsonValue>>& List = Value->AsArray();
			if (List.Num() >= 2)
			{
				return FVector2f(static_cast<float>(List[0]->AsNumber()), static_cast<float>(List[1]->AsNumber()));
			}
			if (List.Num() == 1)
			{
				const float One = static_cast<float>(List[0]->AsNumber());
				return FVector2f(One, One);
			}
			return Fallback;
		}
		double Number = 0.0;
		if (Value->TryGetNumber(Number))
		{
			return FVector2f(static_cast<float>(Number), static_cast<float>(Number));
		}
		return Fallback;
	}

	bool ReadBool(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key, bool bFallback)
	{
		bool bValue = bFallback;
		return Object->TryGetBoolField(Key, bValue) ? bValue : bFallback;
	}

	bool ParseHex(const FString& Text, FLinearColor& OutColour)
	{
		if (!Text.StartsWith(TEXT("#")) || Text.Len() != 7)
		{
			return false;
		}
		// The table's colours are what a painter would pick on a screen: sRGB in, linear out.
		OutColour = FLinearColor::FromSRGBColor(FColor::FromHex(Text));
		OutColour.A = 1.f;
		return true;
	}
}

const TCHAR* FBSEffectsData::MomentWord(EBSFxMoment Moment)
{
	const int32 Index = static_cast<int32>(Moment);
	return Index >= 0 && Index < static_cast<int32>(EBSFxMoment::Count) ? MomentWords[Index] : TEXT("?");
}

bool FBSEffectsData::ParseMoment(const FString& Word, EBSFxMoment& OutMoment)
{
	for (int32 Index = 0; Index < static_cast<int32>(EBSFxMoment::Count); ++Index)
	{
		if (Word.Equals(MomentWords[Index], ESearchCase::IgnoreCase))
		{
			OutMoment = static_cast<EBSFxMoment>(Index);
			return true;
		}
	}
	return false;
}

bool FBSEffectsData::IsLasting(EBSFxMoment Moment)
{
	return Moment == EBSFxMoment::Cast || Moment == EBSFxMoment::Travel || Moment == EBSFxMoment::Tell || Moment == EBSFxMoment::Rush || Moment == EBSFxMoment::Ground
		|| Moment == EBSFxMoment::Stand;
}

EBSFxShake FBSEffectsData::ParseShake(const FString& Word)
{
	if (Word.StartsWith(TEXT("light"), ESearchCase::IgnoreCase))
	{
		return EBSFxShake::Light;
	}
	if (Word.StartsWith(TEXT("medium"), ESearchCase::IgnoreCase))
	{
		return EBSFxShake::Medium;
	}
	if (Word.StartsWith(TEXT("heavy"), ESearchCase::IgnoreCase))
	{
		return EBSFxShake::Heavy;
	}
	return EBSFxShake::None;
}

FLinearColor FBSFxRow::Colour(FName Key) const
{
	if (const FLinearColor* Found = Colours.Find(Key))
	{
		return *Found;
	}
	static const FName Main(TEXT("main"));
	if (const FLinearColor* Found = Colours.Find(Main))
	{
		return *Found;
	}
	return FLinearColor::White;
}

bool FBSEffectsData::ReadAnchor(const FString& Text, FBSFxAnchor& OutAnchor, const FString& Where)
{
	FString Who;
	FString Point;
	if (!Text.Split(TEXT("."), &Who, &Point))
	{
		Who = TEXT("source");
		Point = Text;
	}
	if (Who == TEXT("source"))
	{
		OutAnchor.Who = EBSFxWho::Source;
	}
	else if (Who == TEXT("target"))
	{
		OutAnchor.Who = EBSFxWho::Target;
	}
	else if (Who == TEXT("mover"))
	{
		OutAnchor.Who = EBSFxWho::Mover;
	}
	else
	{
		Problems.Add(FString::Printf(TEXT("%s: anchor '%s' begins with neither source, target nor mover"), *Where, *Text));
		return false;
	}
	static const TMap<FString, EBSFxPoint> Points = {
		{ TEXT("body"), EBSFxPoint::Body }, { TEXT("feet"), EBSFxPoint::Feet }, { TEXT("head"), EBSFxPoint::Head }, { TEXT("front"), EBSFxPoint::Front }, { TEXT("struck"), EBSFxPoint::Struck },
		{ TEXT("main_tip"), EBSFxPoint::MainTip }, { TEXT("main_top"), EBSFxPoint::MainTop }, { TEXT("main_grip"), EBSFxPoint::MainGrip },
		{ TEXT("off_tip"), EBSFxPoint::OffTip }, { TEXT("off_grip"), EBSFxPoint::OffGrip }, { TEXT("off_face"), EBSFxPoint::OffFace } };
	if (Point.StartsWith(TEXT("socket:")))
	{
		OutAnchor.Point = EBSFxPoint::Socket;
		OutAnchor.Socket = FName(*Point.Mid(7));
		return true;
	}
	if (const EBSFxPoint* Found = Points.Find(Point))
	{
		OutAnchor.Point = *Found;
		return true;
	}
	Problems.Add(FString::Printf(TEXT("%s: anchor '%s' names no point this code knows"), *Where, *Text));
	return false;
}

bool FBSEffectsData::ReadLayer(const TSharedPtr<FJsonObject>& Object, FBSFxLayer& Layer, const FString& Where, bool bLasting)
{
	static const TMap<FString, EBSFxKind> Kinds = {
		{ TEXT("sprite"), EBSFxKind::Sprite }, { TEXT("ground"), EBSFxKind::Ground }, { TEXT("crumbs"), EBSFxKind::Crumbs },
		{ TEXT("trail"), EBSFxKind::Trail }, { TEXT("shaft"), EBSFxKind::Shaft }, { TEXT("tail"), EBSFxKind::Tail }, { TEXT("span"), EBSFxKind::Span } };
	static const TMap<FString, EBSFxThrow> Throws = {
		{ TEXT("out"), EBSFxThrow::Out }, { TEXT("up"), EBSFxThrow::Up }, { TEXT("away"), EBSFxThrow::Away }, { TEXT("back"), EBSFxThrow::Back },
		{ TEXT("ring"), EBSFxThrow::Ring }, { TEXT("behind"), EBSFxThrow::Behind } };

	const FString KindWord = Object->GetStringField(TEXT("kind"));
	const EBSFxKind* Kind = Kinds.Find(KindWord);
	if (!Kind)
	{
		Problems.Add(FString::Printf(TEXT("%s: kind '%s' is none this code knows"), *Where, *KindWord));
		return false;
	}
	Layer.Kind = *Kind;
	// What lasts with its part goes with its anchor unless told otherwise; a one-shot stays where it began.
	Layer.bFollow = bLasting || Layer.Kind == EBSFxKind::Trail;
	if (Layer.Kind == EBSFxKind::Tail || Layer.Kind == EBSFxKind::Shaft)
	{
		Layer.Anchor.Who = EBSFxWho::Mover;
		Layer.Cell = Layer.Kind == EBSFxKind::Tail ? FName(TEXT("streak")) : FName(TEXT("arrow"));
	}
	if (Layer.Kind == EBSFxKind::Span)
	{
		Layer.Cell = TEXT("line");
		Layer.To.Who = EBSFxWho::Target;
	}
	if (Layer.Kind == EBSFxKind::Trail)
	{
		Layer.Cell = TEXT("slash");
		Layer.Anchor.Point = EBSFxPoint::MainGrip;
		Layer.To.Point = EBSFxPoint::MainTip;
		Layer.Life = 0.14f;
	}

	FString Text;
	if (Object->TryGetStringField(TEXT("cell"), Text))
	{
		Layer.Cell = FName(*Text);
	}
	if (Object->TryGetStringField(TEXT("tint"), Text))
	{
		Layer.bOwnTint = ParseHex(Text, Layer.OwnTint);
		Layer.TintKey = FName(*Text);
	}
	Layer.Glow = ReadNumber(Object, TEXT("glow"), Layer.Glow);
	Layer.Core = ReadNumber(Object, TEXT("core"), Layer.Core);
	Layer.Solid = ReadNumber(Object, TEXT("solid"), Layer.Solid);
	Layer.Shade = ReadNumber(Object, TEXT("shade"), Layer.Shade);
	Layer.At = ReadNumber(Object, TEXT("at"), Layer.At);
	const FVector2f Life = ReadPair(Object, TEXT("life"), FVector2f(Layer.Life, Layer.Life));
	Layer.Life = FMath::Max(Life.X, 0.01f);
	Layer.LifeMax = FMath::Max(Life.Y, Layer.Life);
	Layer.FadeIn = ReadNumber(Object, TEXT("fade_in"), bLasting ? 0.12f : Layer.FadeIn);
	Layer.FadeOut = ReadNumber(Object, TEXT("fade_out"), bLasting ? 0.12f : Layer.FadeOut);
	Layer.Size = ReadPair(Object, TEXT("size"), Layer.Size);
	Layer.Aspect = ReadNumber(Object, TEXT("aspect"), Layer.Aspect);
	Layer.Erode = ReadPair(Object, TEXT("erode"), Layer.Erode);
	if (Object->TryGetStringField(TEXT("anchor"), Text))
	{
		ReadAnchor(Text, Layer.Anchor, Where);
	}
	if (Object->TryGetStringField(TEXT("to"), Text))
	{
		ReadAnchor(Text, Layer.To, Where);
	}
	const TArray<TSharedPtr<FJsonValue>>* Offset = nullptr;
	if (Object->TryGetArrayField(TEXT("offset"), Offset) && Offset->Num() >= 3)
	{
		Layer.Anchor.Offset = FVector((*Offset)[0]->AsNumber(), (*Offset)[1]->AsNumber(), (*Offset)[2]->AsNumber());
	}
	Layer.bFollow = ReadBool(Object, TEXT("follow"), Layer.bFollow);
	Layer.Roll = ReadNumber(Object, TEXT("roll"), Layer.Roll);
	Layer.bRollRandom = ReadBool(Object, TEXT("roll_random"), Layer.bRollRandom);
	Layer.Spin = ReadNumber(Object, TEXT("spin"), Layer.Spin);
	Layer.Pulse = ReadPair(Object, TEXT("pulse"), Layer.Pulse);
	Layer.bAlongBlow = ReadBool(Object, TEXT("along_blow"), Layer.bAlongBlow);
	Layer.bOnScreen = ReadBool(Object, TEXT("on_screen"), Layer.bOnScreen);
	Layer.bHasLift = Object->HasField(TEXT("lift"));
	Layer.Lift = ReadPair(Object, TEXT("lift"), Layer.Lift);
	Layer.bLiftFall = ReadBool(Object, TEXT("lift_fall"), Layer.bLiftFall);
	Layer.RollStep = ReadNumber(Object, TEXT("roll_step"), Layer.RollStep);
	Layer.bFlat = ReadBool(Object, TEXT("flat"), Layer.bFlat);
	Layer.Cross = FMath::RoundToInt(ReadNumber(Object, TEXT("cross"), 0.f));
	Layer.Wind = ReadNumber(Object, TEXT("wind"), Layer.Wind);
	Layer.Carry = ReadNumber(Object, TEXT("carry"), Layer.Carry);
	Layer.bLit = ReadBool(Object, TEXT("lit"), Layer.bLit);
	Layer.bHeading = ReadBool(Object, TEXT("heading"), Layer.bHeading);
	Layer.bUpright = ReadBool(Object, TEXT("upright"), Layer.bUpright);
	Layer.Foot = ReadNumber(Object, TEXT("foot"), Layer.Foot);
	Layer.Chance = ReadNumber(Object, TEXT("chance"), Layer.Chance);
	Layer.FarGrow = ReadNumber(Object, TEXT("far_grow"), Layer.FarGrow);
	Layer.FarFrom = ReadNumber(Object, TEXT("far_from"), Layer.FarFrom);
	Layer.Spokes = FMath::RoundToInt(ReadNumber(Object, TEXT("spokes"), 0.f));

	// Small life.
	if (Object->TryGetStringField(TEXT("fly"), Text))
	{
		static const TMap<FString, EBSFxFly> Flies = {
			{ TEXT("flutter"), EBSFxFly::Flutter }, { TEXT("circle"), EBSFxFly::Circle }, { TEXT("cross"), EBSFxFly::Cross }, { TEXT("flush"), EBSFxFly::Flush },
			{ TEXT("walk"), EBSFxFly::Walk }, { TEXT("drift"), EBSFxFly::Drift }, { TEXT("hover"), EBSFxFly::Hover }, { TEXT("dart"), EBSFxFly::Dart } };
		if (const EBSFxFly* Fly = Flies.Find(Text))
		{
			Layer.Fly = *Fly;
		}
		else
		{
			Problems.Add(FString::Printf(TEXT("%s: fly '%s' is none this code knows"), *Where, *Text));
		}
	}
	if (Object->TryGetStringField(TEXT("body"), Text))
	{
		Layer.Body = FName(*Text);
	}
	if (Object->TryGetStringField(TEXT("sit"), Text))
	{
		Layer.Sit = FName(*Text);
	}
	Layer.Flap = ReadPair(Object, TEXT("flap"), Layer.Flap);
	Layer.FlapDegrees = ReadNumber(Object, TEXT("flap_deg"), Layer.FlapDegrees);
	Layer.Height = ReadPair(Object, TEXT("height"), Layer.Height);
	Layer.Roam = ReadPair(Object, TEXT("roam"), Layer.Roam);
	Layer.Flee = ReadNumber(Object, TEXT("flee"), Layer.Flee);
	Layer.Sway = ReadNumber(Object, TEXT("sway"), Layer.Sway);
	Layer.Most = FMath::Max(FMath::RoundToInt(ReadNumber(Object, TEXT("most"), 0.f)), 0);
	Layer.Blink = ReadPair(Object, TEXT("blink"), Layer.Blink);
	Layer.LeastPixels = FMath::Max(ReadNumber(Object, TEXT("least_px"), 0.f), 0.f);
	if (Object->TryGetStringField(TEXT("needs"), Text))
	{
		Layer.Needs = Text == TEXT("sun") ? EBSFxNeeds::Sun : Text == TEXT("shade") ? EBSFxNeeds::Shade : EBSFxNeeds::Any;
	}
	const TArray<TSharedPtr<FJsonValue>>* Tints = nullptr;
	if (Object->TryGetArrayField(TEXT("tints"), Tints))
	{
		for (const TSharedPtr<FJsonValue>& Each : *Tints)
		{
			FLinearColor Parsed;
			if (Each.IsValid() && ParseHex(Each->AsString(), Parsed))
			{
				Layer.Tints.Add(Parsed);
			}
		}
	}

	Layer.Count = FMath::Max(FMath::RoundToInt(ReadNumber(Object, TEXT("count"), static_cast<float>(Layer.Count))), 1);
	Layer.Every = ReadNumber(Object, TEXT("every"), Layer.Every);
	Layer.Speed = ReadPair(Object, TEXT("speed"), Layer.Speed);
	if (Object->TryGetStringField(TEXT("throw"), Text))
	{
		if (const EBSFxThrow* Throw = Throws.Find(Text))
		{
			Layer.Throw = *Throw;
		}
		else
		{
			Problems.Add(FString::Printf(TEXT("%s: throw '%s' is none this code knows"), *Where, *Text));
		}
	}
	Layer.Spread = ReadNumber(Object, TEXT("spread"), Layer.Spread);
	Layer.Gravity = ReadNumber(Object, TEXT("gravity"), Layer.Gravity);
	Layer.Drag = ReadNumber(Object, TEXT("drag"), Layer.Drag);
	Layer.Stretch = ReadNumber(Object, TEXT("stretch"), Layer.Stretch);
	Layer.Radius = ReadNumber(Object, TEXT("radius"), Layer.Radius);
	Layer.bInward = ReadBool(Object, TEXT("inward"), Layer.bInward);

	Layer.Window = ReadPair(Object, TEXT("window"), Layer.Window);
	Layer.Inner = ReadNumber(Object, TEXT("inner"), Layer.Inner);
	Layer.Reach = ReadNumber(Object, TEXT("reach"), Layer.Reach);
	Layer.Length = ReadNumber(Object, TEXT("length"), Layer.Length);
	Layer.Width = ReadNumber(Object, TEXT("width"), Layer.Width);
	Layer.LengthSeconds = ReadNumber(Object, TEXT("length_s"), Layer.LengthSeconds);
	return true;
}

void FBSEffectsData::Load()
{
	bLoaded = true;
	Rows.Reset();
	Problems.Reset();
	NumLayers = 0;
	const FString Path = FPaths::ProjectContentDir() / TEXT("BrokenSky/Data/effects.json");
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Effects: no %s (python Tools/Effects/make_effects.py writes it): skills will show nothing"), *Path);
		return;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Effects: %s is not JSON"), *Path);
		return;
	}

	TMap<FName, TMap<FName, FLinearColor>> Palettes;
	const TSharedPtr<FJsonObject>* PalettesObject = nullptr;
	if (Root->TryGetObjectField(TEXT("palettes"), PalettesObject))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Palette : (*PalettesObject)->Values)
		{
			const TSharedPtr<FJsonObject>* Colours = nullptr;
			if (!Palette.Value.IsValid() || !Palette.Value->TryGetObject(Colours))
			{
				continue;
			}
			TMap<FName, FLinearColor>& Made = Palettes.Add(FName(*Palette.Key));
			for (const TPair<FString, TSharedPtr<FJsonValue>> Colour : (*Colours)->Values)
			{
				FLinearColor Parsed;
				if (Colour.Value.IsValid() && ParseHex(Colour.Value->AsString(), Parsed))
				{
					Made.Add(FName(*Colour.Key), Parsed);
				}
			}
		}
	}

	const TSharedPtr<FJsonObject>* RowsObject = nullptr;
	if (!Root->TryGetObjectField(TEXT("rows"), RowsObject))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Effects: %s has no rows"), *Path);
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>> Pair : (*RowsObject)->Values)
	{
		const TSharedPtr<FJsonObject>* RowObject = nullptr;
		if (!Pair.Value.IsValid() || !Pair.Value->TryGetObject(RowObject))
		{
			continue;
		}
		FBSFxRow& Row = Rows.Add(FName(*Pair.Key));
		Row.Id = FName(*Pair.Key);
		(*RowObject)->TryGetStringField(TEXT("name"), Row.Name);
		(*RowObject)->TryGetStringField(TEXT("look"), Row.Look);
		FString Word;
		if ((*RowObject)->TryGetStringField(TEXT("palette"), Word))
		{
			Row.Palette = FName(*Word);
			if (const TMap<FName, FLinearColor>* Palette = Palettes.Find(Row.Palette))
			{
				Row.Colours = *Palette;
			}
			else
			{
				Problems.Add(FString::Printf(TEXT("%s: no palette '%s'"), *Pair.Key, *Word));
			}
		}
		Row.HoldSeconds = ReadNumber(*RowObject, TEXT("hit_stop_ms"), 0.f) / 1000.f;
		if ((*RowObject)->TryGetStringField(TEXT("shake"), Word))
		{
			Row.Shake = ParseShake(Word);
		}
		Row.bShakeOnLastHitOnly = ReadBool(*RowObject, TEXT("shake_last_hit_only"), false);
		Row.TravelFrom.Point = EBSFxPoint::MainGrip;
		if ((*RowObject)->TryGetStringField(TEXT("travel_from"), Word))
		{
			ReadAnchor(Word, Row.TravelFrom, Pair.Key);
		}
		Row.TravelArc = ReadNumber(*RowObject, TEXT("travel_arc"), 0.f);
		Row.TravelBlend = ReadNumber(*RowObject, TEXT("travel_blend"), Row.TravelBlend);
		Row.FanCount = FMath::RoundToInt(ReadNumber(*RowObject, TEXT("fan_count"), 0.f));
		Row.FanDegrees = ReadNumber(*RowObject, TEXT("fan_degrees"), Row.FanDegrees);
		Row.FanRange = ReadNumber(*RowObject, TEXT("fan_range"), Row.FanRange);
		Row.FanSpeed = ReadNumber(*RowObject, TEXT("fan_speed"), Row.FanSpeed);
		for (int32 Index = 0; Index < static_cast<int32>(EBSFxMoment::Count); ++Index)
		{
			const EBSFxMoment Moment = static_cast<EBSFxMoment>(Index);
			const bool bLasting = IsLasting(Moment);
			const TArray<TSharedPtr<FJsonValue>>* Layers = nullptr;
			if (!(*RowObject)->TryGetArrayField(MomentWords[Index], Layers))
			{
				continue;
			}
			for (int32 LayerIndex = 0; LayerIndex < Layers->Num(); ++LayerIndex)
			{
				const TSharedPtr<FJsonObject>* LayerObject = nullptr;
				if (!(*Layers)[LayerIndex].IsValid() || !(*Layers)[LayerIndex]->TryGetObject(LayerObject))
				{
					continue;
				}
				FBSFxLayer Layer;
				if (ReadLayer(*LayerObject, Layer, FString::Printf(TEXT("%s.%s[%d]"), *Pair.Key, MomentWords[Index], LayerIndex), bLasting))
				{
					Row.Parts[Index].Layers.Add(Layer);
					++NumLayers;
				}
			}
		}
	}
	for (const FString& Problem : Problems)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Effects data: %s"), *Problem);
	}
}
