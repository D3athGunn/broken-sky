#include "BSUIIcons.h"
#include "BSBodyTop.h"
#include "BSUIPaint.h"
#include "BSUIProjector.h"
#include "BSUISettings.h"
#include "BSUIStyle.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

UBSUIIconSubsystem* UBSUIIconSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UBSUIIconSubsystem>() : nullptr;
}

namespace
{
	/** The middle of what a plate belongs to, on its top as it stands: its body, else its model. It does not move with an
	 *  animation: the measure's own look, apart from the one that places the icons. */
	bool StandingTopOf(const FBSUIPlate& Plate, FVector& OutTop)
	{
		const AActor* Unit = Plate.Info.BodyOf.IsValid() ? Plate.Info.BodyOf.Get() : Plate.Actor.Get();
		if (!Unit)
		{
			return false;
		}
		OutTop = Unit->GetActorLocation();
		if (FBSBodyTop::Standing(Unit, OutTop.Z))
		{
			return true;
		}
		const UPrimitiveComponent* OwnModel = Plate.Info.OwnModel.Get();
		const FBox Box = OwnModel ? OwnModel->Bounds.GetBox() : Unit->GetComponentsBoundingBox(false);
		if (!Box.IsValid)
		{
			return false;
		}
		OutTop = FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Max.Z);
		return true;
	}
}

// ---------------------------------------------------------------------------------------------- the icons over the world

static TAutoConsoleVariable<float> CVarBSMarkerGlintShare(TEXT("bs.UI.MarkerGlintShare"), -1.f,
	TEXT("0 to 1: every gold marker's glint is held at this share of its life (0.5 its fullest; 1 between glints, none drawn); -1: each glints at its own moment. Tests only."), ECVF_Cheat);

FVector2f UBSUIIconSubsystem::RangeOf(const FBSNameplateInfo& Info, const UBSUISettings& Settings)
{
	const float Hide = FMath::Max(Settings.WorldIconHideDistance, 1.f);
	return Info.VisibleDistance > Hide * 1.5f ? FVector2f(Info.VisibleDistance, Info.VisibleDistance * FMath::Max(Settings.WorldIconOwnHideShare, 1.f))
		: FVector2f(FMath::Min(Settings.WorldIconShowDistance, Hide), Hide);
}

void UBSUIIconSubsystem::Follow(const TArray<FBSUIPlate>& Plates, const UBSUISettings& Settings, double Now)
{
	const float Step = FollowedAt < 0.0 ? 0.f : FMath::Clamp(static_cast<float>(Now - FollowedAt), 0.f, 0.1f) / FMath::Max(Settings.WorldIconFadeSeconds, 0.01f);
	FollowedAt = Now;
	for (const FBSUIPlate& Plate : Plates)
	{
		const bool bHas = !Plate.Info.Marker.IsNone();
		FBSUIWorldIcon* Icon = Icons.Find(Plate.Key);
		if (!Icon && !bHas)
		{
			continue;
		}
		Icon = Icon ? Icon : &Icons.Add(Plate.Key);
		if (bHas)
		{
			Icon->Piece = Plate.Info.Marker;
			Icon->bService = Plate.bServiceSign;
			Icon->bBright = Plate.bServiceBright;
		}
		const FVector2f Range = RangeOf(Plate.Info, Settings);
		Icon->bOn = bHas && Plate.Distance <= (Icon->bOn ? Range.Y : Range.X);
		Icon->Actor = Plate.Actor;
		Icon->Distance = Plate.Distance;
		Icon->Top = Plate.Info.WorldLocation - FVector(0.0, 0.0, Plate.Info.AboveTop);
		Icon->Seen = Now;
	}
	for (auto It = Icons.CreateIterator(); It; ++It)
	{
		FBSUIWorldIcon& Icon = It.Value();
		// What has gone, a shard picked up, leaves its icon to fade where it stood. (One look without its plate is not gone:
		// between the two distances an icon that went would not come back.)
		Icon.bOn &= Now - Icon.Seen < 0.15;
		Icon.Shown = FMath::Clamp(Icon.Shown + (Icon.bOn ? Step : -Step), 0.f, 1.f);
		if (!Icon.bOn && Icon.Shown <= 0.f)
		{
			It.RemoveCurrent();
		}
	}
}

const FBSUIWorldIcon* UBSUIIconSubsystem::Find(uint32 Key) const
{
	const FBSUIWorldIcon* Icon = Icons.Find(Key);
	return Icon && Icon->Shown > 0.f ? Icon : nullptr;
}

void UBSUIIconSubsystem::LayOut(const FBSUIModel& Model, const UBSUISettings& Settings, const APlayerController& Controller, const FBSUIProjector& Project, float PixelsToLocal)
{
	const FVector2f Screen = Model.DesignSize;
	const float Span = FMath::Max(Settings.NameplateShrinkEnd - Settings.NameplateShrinkStart, 1.f);
	FVector Eye;
	FRotator View;
	Controller.GetPlayerViewPoint(Eye, View);
	const FVector Forward = View.Vector();
	for (TPair<uint32, FBSUIWorldIcon>& Each : Icons)
	{
		FBSUIWorldIcon& Icon = Each.Value;
		Icon.bInPicture = false;
		FVector2D Pixel;
		if (Icon.Shown <= 0.f || !Project.ToScreen(Icon.Top + FVector(0.0, 0.0, Settings.WorldIconOverTop), Pixel))
		{
			continue;
		}
		// Larger near, smaller far, by the hero's distance; never on a whole pixel or a whole size: what moves slowly would
		// go in steps.
		const float Far = FMath::Clamp((Icon.Distance - Settings.NameplateShrinkStart) / Span, 0.f, 1.f);
		Icon.Size = Icon.bService ? FMath::Lerp(Settings.ServiceMarkerSize, Settings.ServiceMarkerFarSize, Far) : FMath::Lerp(Settings.MarkerSize, Settings.MarkerFarSize, Far);
		Icon.Centre = FVector2f(Pixel) * PixelsToLocal - FVector2f(0.f, Settings.WorldIconGap + Icon.Size * 0.5f);
		Icon.Depth = static_cast<float>(FVector::DotProduct(Icon.Top - Eye, Forward));
		const float Room = Icon.Size;
		Icon.bInPicture = Icon.Centre.X > -Room && Icon.Centre.X < Screen.X + Room && Icon.Centre.Y > -Room && Icon.Centre.Y < Screen.Y + Room;
	}
}

void UBSUIIconSubsystem::InOrder(TArray<TPair<uint32, const FBSUIWorldIcon*>>& Out) const
{
	Out.Reset();
	for (const TPair<uint32, FBSUIWorldIcon>& Each : Icons)
	{
		if (Each.Value.bInPicture && Each.Value.Shown > 0.01f)
		{
			Out.Emplace(Each.Key, &Each.Value);
		}
	}
	Out.Sort([](const TPair<uint32, const FBSUIWorldIcon*>& A, const TPair<uint32, const FBSUIWorldIcon*>& B)
	{
		return A.Value->Depth != B.Value->Depth ? A.Value->Depth > B.Value->Depth : A.Key < B.Key;
	});
}

void UBSUIIconSubsystem::Paint(FBSUIPaint& Paint, const FBSUIModel& Model, const UBSUISettings& Settings, TConstArrayView<TPair<uint32, const FBSUIWorldIcon*>> Order)
{
	static const FName StepSign(TEXT("marker_quest_step"));
	static const FName GreyWait(TEXT("marker_quest_inactive"));
	static const FName GreyLater(TEXT("marker_quest_later"));
	FBSUIStyle& Style = Paint.Style;
	for (const TPair<uint32, const FBSUIWorldIcon*>& Each : Order)
	{
		const FBSUIWorldIcon& Icon = *Each.Value;
		const float Alpha = Icon.Shown;
		if (Icon.bService)
		{
			// A service's sign (a trader, a trainer, the guild book; BSUIServices.cpp): calm, with no glow, a little dimmer
			// than its picture unless it is the hero's own trainer with a lesson for him now.
			const float Light = Icon.bBright ? 1.f : Settings.ServiceMarkerDim;
			Paint.PieceRotated(Icon.Piece, Icon.Centre, FVector2f(Icon.Size, Icon.Size), 0.f, FLinearColor(Light, Light, Light, Alpha));
			continue;
		}
		// The gold "!" and "?" carry wings (hero-screen-001, part 2): a larger picture round a plate as large as before,
		// centred where the plain marker's box is (its plate is centred in the picture, so the glow is too).
		const float* PieceScale = Settings.MarkerPieceScale.Find(Icon.Piece);
		const float Across = Icon.Size * (PieceScale && *PieceScale > 0.f ? *PieceScale : 1.f);
		const FVector2f Size(Across, Across);
		if (Icon.Piece != GreyWait && Icon.Piece != GreyLater)
		{
			// Its life is a glow behind it that breathes: gold behind what waits for the player, blue behind a step's, none
			// behind the grey ones. The sign itself is still.
			const double Period = FMath::Max(Settings.MarkerPulseSeconds, 0.2f);
			const float Breath = 0.5f + 0.5f * FMath::Sin(static_cast<float>(FMath::Fmod(Model.Now, Period) / Period) * 2.f * UE_PI);
			const FName Light = Icon.Piece == StepSign ? FName(TEXT("who.party")) : FName(TEXT("rune.amber"));
			const float Reach = Icon.Size * (0.78f + 0.10f * Breath);
			Paint.Glow(Icon.Centre, FVector2f(Reach, Reach), Style.Color(Light, (0.34f + 0.22f * Breath) * Alpha), Style.Color(Light, 0.f));
		}
		Paint.PieceRotated(Icon.Piece, Icon.Centre, Size, 0.f, FLinearColor(1.f, 1.f, 1.f, Alpha));
		// A glint crosses a gold marker's plate now and then, each person's at its own moment: it blooms on the plate's
		// upper left edge, turning a little, and is gone. The moment comes from the plate's key (the person's id, which
		// stays while the plate does), spread by the golden ratio so that people made one after another glint far apart;
		// the clock's remainder is taken in double precision.
		const FVector2D* GlintAt = Settings.MarkerGlintSeconds > 0.f ? Settings.MarkerGlintAt.Find(Icon.Piece) : nullptr;
		if (GlintAt && Style.HasPiece(Settings.MarkerGlintPiece) && Style.Piece(Settings.MarkerGlintPiece).Source != EBSUIPieceSource::Missing)
		{
			const double Life = FMath::Max(Settings.MarkerGlintLife, 0.1f);
			const double Period = FMath::Max(static_cast<double>(Settings.MarkerGlintSeconds), Life + 0.1);
			const double Phase = static_cast<double>((Each.Key * 2654435761u) >> 8) / 16777216.0;
			const float Held = CVarBSMarkerGlintShare.GetValueOnGameThread();
			const double Into = Held >= 0.f ? FMath::Min(static_cast<double>(Held), 1.0) * Life : FMath::Fmod(Model.Now + Period * Phase, Period);
			if (Into < Life)
			{
				const float Share = static_cast<float>(Into / Life);
				const float Bloom = FMath::Sin(Share * UE_PI);
				const float Wide = Across * Settings.MarkerGlintSize * Bloom;
				const FVector2f Where = Icon.Centre + FVector2f(static_cast<float>(GlintAt->X) - 0.5f, static_cast<float>(GlintAt->Y) - 0.5f) * Across;
				Paint.PieceRotated(Settings.MarkerGlintPiece, Where, FVector2f(Wide, Wide), 50.f * Share, FLinearColor(1.f, 1.f, 1.f, Alpha * Bloom));
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------- the quests' colours

FLinearColor UBSUIIconSubsystem::ColourAt(int32 Slot)
{
	// Bright on the map's greens and browns and as words on the list's dark shade, and the first four as far apart as can
	// be: blue, red, lime, violet, orange, sea green, pink, white, yellow, pale blue; then, for a log longer than ten,
	// green, periwinkle, peach, magenta, deep cyan, mustard, salmon, lavender, mint, copper.
	static const TCHAR* const Hexes[] = { TEXT("5AA0FF"), TEXT("FF5A4D"), TEXT("B4F03C"), TEXT("C77DFF"), TEXT("FF9A2E"), TEXT("2FE0C0"), TEXT("FF7AC8"), TEXT("F2F2F2"), TEXT("FFE14A"), TEXT("9ECBFF"),
		TEXT("3CC94F"), TEXT("8C86FF"), TEXT("FFC79A"), TEXT("E8459B"), TEXT("00A7C7"), TEXT("D4B000"), TEXT("FF8A80"), TEXT("D9B8FF"), TEXT("BFF7D2"), TEXT("C9793A") };
	if (Slot >= 0 && Slot < static_cast<int32>(UE_ARRAY_COUNT(Hexes)))
	{
		return FLinearColor::FromSRGBColor(FColor::FromHex(Hexes[Slot]));
	}
	// More quests at once than anybody has had: round the colours by the golden angle, no two alike.
	return FLinearColor(FMath::Fmod(137.508f * static_cast<float>(FMath::Abs(Slot)), 360.f), 0.55f, 1.f).HSVToLinearRGB();
}

void UBSUIIconSubsystem::SetQuests(TConstArrayView<FName> InLog)
{
	for (auto It = QuestSlots.CreateIterator(); It; ++It)
	{
		if (!InLog.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
	for (const FName& Quest : InLog)
	{
		if (QuestSlots.Contains(Quest))
		{
			continue;
		}
		int32 Slot = 0;
		for (bool bTaken = true; bTaken; )
		{
			bTaken = false;
			for (const TPair<FName, int32>& Each : QuestSlots)
			{
				if (Each.Value == Slot)
				{
					bTaken = true;
					++Slot;
					break;
				}
			}
		}
		QuestSlots.Add(Quest, Slot);
	}
}

FLinearColor UBSUIIconSubsystem::QuestColour(FName Quest) const
{
	const int32* Slot = QuestSlots.Find(Quest);
	return Slot ? ColourAt(*Slot) : FLinearColor(1.f, 0.67f, 0.135f);
}

// ---------------------------------------------------------------------------------------------- the measure

void UBSUIIconSubsystem::StartWatch(float Seconds, const FString& Name)
{
	WatchName = Name.IsEmpty() ? TEXT("icons") : Name;
	WatchFrom = GetWorld()->GetTimeSeconds();
	WatchEnd = WatchFrom + FMath::Max(Seconds, 0.1f);
	WatchLast = -1.0;
	WatchFrame = 0;
	Rows = TEXT("frame,t,key,name,marker,service,metres,drawn,alpha,x,y,w,h,top_x,top_y,feet_x,feet_y,eye_x,eye_y,eye_z,yaw,pitch,hero_x,hero_y,screen_w,screen_h\n");
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIIconWatch: %.1f s of '%s'"), Seconds, *WatchName);
}

void UBSUIIconSubsystem::NoteFrame(const FBSUIModel& Model, const APlayerController& Controller, float PixelsToLocal)
{
	if (!IsWatching())
	{
		return;
	}
	if (Model.Now != WatchLast)
	{
		WatchLast = Model.Now;
		++WatchFrame;
		FVector Eye;
		FRotator View;
		Controller.GetPlayerViewPoint(Eye, View);
		const FVector Hero = Model.HeroLocation;
		for (const FBSUIPlate& Plate : Model.Plates)
		{
			const AActor* Unit = Plate.Actor.Get();
			if (Plate.Info.Marker.IsNone() || !Unit)
			{
				continue;
			}
			FVector Top = Plate.Info.WorldLocation;
			const bool bMeasured = StandingTopOf(Plate, Top);
			FVector2D TopAt(-10000.0, -10000.0);
			FVector2D FeetAt(-10000.0, -10000.0);
			const bool bSeen = bMeasured && Controller.ProjectWorldLocationToScreen(Top, TopAt, false)
				&& Controller.ProjectWorldLocationToScreen(FVector(Top.X, Top.Y, Unit->GetActorLocation().Z), FeetAt, false);
			TopAt *= PixelsToLocal;
			FeetAt *= PixelsToLocal;
			const FBSUIWorldIcon* Icon = Find(Plate.Key);
			Icon = Icon && Icon->bInPicture && Icon->Shown > 0.01f ? Icon : nullptr;
			Rows += FString::Printf(TEXT("%d,%.4f,%u,%s,%s,%d,%.2f,%d,%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.1f,%.1f,%.1f,%.3f,%.3f,%.1f,%.1f,%.0f,%.0f\n"),
				WatchFrame, Model.Now - WatchFrom, Plate.Key, *Plate.Info.Name.Replace(TEXT(","), TEXT(" ")), *Plate.Info.Marker.ToString(), Plate.bServiceSign ? 1 : 0,
				FVector::Dist(Hero, Unit->GetActorLocation()) / 100.0, Icon ? 1 : 0, Icon ? Icon->Shown : 0.f, Icon ? Icon->Centre.X : 0.f, Icon ? Icon->Centre.Y : 0.f,
				Icon ? Icon->Size : 0.f, Icon ? Icon->Size : 0.f, bSeen ? TopAt.X : -10000.0, bSeen ? TopAt.Y : -10000.0, FeetAt.X, FeetAt.Y,
				Eye.X, Eye.Y, Eye.Z, View.Yaw, View.Pitch, Hero.X, Hero.Y, Model.DesignSize.X, Model.DesignSize.Y);
		}
	}
	if (Model.Now >= WatchEnd)
	{
		const FString Path = FPaths::ProjectSavedDir() / TEXT("Icons") / (WatchName + TEXT(".csv"));
		const bool bWritten = FFileHelper::SaveStringToFile(Rows, *Path);
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIIconWatch: '%s' is done: %d frames, %s"), *WatchName, WatchFrame, bWritten ? *FPaths::ConvertRelativePathToFull(Path) : TEXT("NOT WRITTEN"));
		WatchEnd = 0.0;
		Rows.Reset();
	}
}
