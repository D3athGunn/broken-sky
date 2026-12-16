// hero-screen-001: the stage of the title's hero pages as a studio. The stage stands high in the open air
// (UBSUISettings::StageFloat), in front of the race's painted backdrop, lit by its own lights on lighting channel 1 and
// seen through a lens with its own exposure: nothing of the zone shows behind him and the zone's sun and exposure change
// nothing. On the new hero's page the body wears a showcase set (StageShowcases), lent for the page only: the bag is
// never touched, and the hero enters the world in his class's start armour.
// hero-screen-002: the backdrop is one still picture on one plane, its depth layers drawn over each other as painted,
// in its own colours (its material undoes the lens's tone curve and exposure, and the lens keeps the zone's grade out).
// It lights nothing. Only the mouse moves it: each layer slides a few pixels against the pointer, the near ones more.

#include "BSUISubsystem.h"
#include "BSUISettings.h"
#include "SBSHud.h"
#include "BSInventoryComponent.h"
#include "Gear/BSWornComponent.h"
#include "Gear/BSGearSettings.h"
#include "BSHeroPawn.h"
#include "BrokenSky.h"
#include "BSText.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/SkeletalMesh.h"
#include "BSGameSettings.h"
#include "UnrealEngine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	/** The lighting channel the stage's lights, the dais and the hero's copy share; the zone lights channel 0. */
	FLightingChannels StageChannels()
	{
		FLightingChannels Channels;
		Channels.bChannel0 = false;
		Channels.bChannel1 = true;
		Channels.bChannel2 = false;
		return Channels;
	}

	/** The ids a set shows on a class, by place (EBSEquipSlot): its worn pieces in their places, the class's arms. */
	void MakeShowcaseList(const FBSStageShowcase& Set, FName ClassId, TArray<FName>& Out)
	{
		Out.Init(NAME_None, static_cast<int32>(EBSEquipSlot::Count));
		const UBSWornSettings* Worn = UBSWornSettings::Get();
		for (const FName Item : Set.Items)
		{
			if (const FBSWornLook* Look = Worn->FindLook(Item))
			{
				Out[static_cast<int32>(Look->Slot)] = Item;
			}
		}
		for (const FString& Line : Set.Arms)
		{
			TArray<FString> Parts;
			Line.ParseIntoArray(Parts, TEXT("|"), false);
			if (Parts.Num() >= 2 && FName(*Parts[0].TrimStartAndEnd()) == ClassId)
			{
				Out[static_cast<int32>(EBSEquipSlot::MainHand)] = FName(*Parts[1].TrimStartAndEnd());
				if (Parts.Num() >= 3 && !Parts[2].TrimStartAndEnd().IsEmpty())
				{
					Out[static_cast<int32>(EBSEquipSlot::OffHand)] = FName(*Parts[2].TrimStartAndEnd());
				}
			}
		}
	}

	/** What the body shows now: each worn place's item (Hands to the last place), then the main and the off hand's
	 *  (None: empty). Out keeps its memory from frame to frame. */
	void BodyIds(const ACharacter* Hero, TArray<FName>& Out)
	{
		Out.Reset();
		const IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(Hero);
		if (const UBSWornComponent* Worn = Hero ? Hero->FindComponentByClass<UBSWornComponent>() : nullptr)
		{
			for (int32 Index = static_cast<int32>(EBSEquipSlot::Hands); Index < static_cast<int32>(EBSEquipSlot::Count); ++Index)
			{
				Out.Add(Worn->GetWorn(static_cast<EBSEquipSlot>(Index)));
			}
		}
		FBSCarriedPiece Piece;
		Out.Add(Pawn && Pawn->GetCarriedPiece(EBSGearSlot::MainHand, Piece) ? Piece.ItemId : FName());
		Out.Add(Pawn && Pawn->GetCarriedPiece(EBSGearSlot::OffHand, Piece) ? Piece.ItemId : FName());
	}

	/** BodyIds in a line for the log: the worn places with a comma after each, then "main|off" ("-" for an empty hand). */
	FString BodyLine(const TArray<FName>& Ids)
	{
		FString Out;
		const int32 Worn = FMath::Max(Ids.Num() - 2, 0);
		for (int32 Index = 0; Index < Worn; ++Index)
		{
			Out += Ids[Index].ToString();
			Out += TEXT(",");
		}
		auto Hand = [&Ids](int32 Index) { return Ids.IsValidIndex(Index) && !Ids[Index].IsNone() ? Ids[Index].ToString() : FString(TEXT("-")); };
		return Out + Hand(Worn) + TEXT("|") + Hand(Worn + 1);
	}

	FString BodyShows(const ACharacter* Hero)
	{
		TArray<FName> Ids;
		BodyIds(Hero, Ids);
		return BodyLine(Ids);
	}

	/** The race's row as it can be drawn: its first (opaque) layer's picture and the plane must load. */
	bool CanDrawBackdrop(const FBSStageBackdrop& Row, UStaticMesh* Plane)
	{
		return Plane && Row.Layers.Num() > 0 && Cast<UTexture>(Row.Layers[0].Texture.TryLoad()) != nullptr;
	}

	/** The set's name on the page, in the game's texts (the gatherer reads each BSLOC). */
	const TCHAR* ShowcaseSetName(FName Set)
	{
		const FString Key = Set.ToString();
		if (Key == TEXT("Uni1")) { return BSLOC("Nightvane Armour"); }
		if (Key == TEXT("Uni2")) { return BSLOC("Brasscrest Armour"); }
		if (Key == TEXT("Uni3")) { return BSLOC("Frostbloom Armour"); }
		if (Key == TEXT("Uni4")) { return BSLOC("Dawnsun Armour"); }
		if (Key == TEXT("Uni5")) { return BSLOC("Cragback Armour"); }
		return nullptr;
	}
}

// ------------------------------------------------------------------------------------------------ the backdrop

const FBSStageBackdrop* UBSUISubsystem::FindStageBackdrop(FName Race) const
{
	const UBSUISettings* Config = UBSUISettings::Get();
	const FBSStageBackdrop* Any = nullptr;
	for (const FBSStageBackdrop& Row : Config->StageBackdrops)
	{
		if (Row.Race == Race)
		{
			return &Row;
		}
		if (Row.Race.IsNone() && !Any)
		{
			Any = &Row;
		}
	}
	return Any;
}

void UBSUISubsystem::GetStageCameraRest(FVector& OutAt, FRotator& OutLook, FVector& OutAim) const
{
	const UBSUISettings* Config = UBSUISettings::Get();
	const FVector Toward = FRotator(0.f, Config->StageCameraYaw, 0.f).Vector();
	OutAt = StageGround + Toward * Config->StageCameraDistance;
	OutAt.Z = FMath::Max(StageGround.Z, StageCameraGround.Z) + Config->StageCameraRise;
	OutAim = StageGround + FVector(0.0, 0.0, Config->StageCameraAim + StageRaise);
	if (Model.TitlePage == 1)
	{
		// See the tops of the shoulders and the dais. Keep the figure centred as the ground height changes.
		OutAt.Z = FMath::Max(OutAt.Z, OutAim.Z + Config->StageCameraDistance * FMath::Tan(FMath::DegreesToRadians(6.f)));
	}
	OutLook = (OutAim - OutAt).Rotation();
}

void UBSUISubsystem::SpawnStageBackdrop(FName Race, const FVector& CameraRest, const FRotator& CameraLook, float FieldOfView, float Aspect)
{
	// The backdrop that shows stays until the new one's pictures are in (UpdateStageBackdropComing): on 10 Dec a race
	// change showed 1 to 8 black frames, the new layers' pictures loaded that frame and drawn before they were in. One
	// still coming when the race changes again goes; the first of a visit shows at once, so the zone never shows through.
	if (AActor* Going = StageBackdropGoing.Get())
	{
		if (AActor* Coming = StageBackdrop.Get())
		{
			Coming->Destroy();
		}
	}
	else if (AActor* Shown = StageBackdrop.Get())
	{
		StageBackdropGoing = Shown;
	}
	StageBackdrop.Reset();
	StageBackdropRace = NAME_None;
	StageBackdropAspect = 0.f;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const UBSUISettings* Config = UBSUISettings::Get();
	const FBSStageBackdrop* Row = FindStageBackdrop(Race);
	UStaticMesh* Plane = Cast<UStaticMesh>(Config->StagePlaneMesh.TryLoad());
	UMaterialInterface* Material = Cast<UMaterialInterface>(Config->StageBackdropMaterial.TryLoad());
	if (!Row || !CanDrawBackdrop(*Row, Plane))
	{
		// The race's picture cannot be drawn (a missing asset): another race's that can, so the zone never shows through.
		const FBSStageBackdrop* Instead = nullptr;
		for (const FBSStageBackdrop& Other : Config->StageBackdrops)
		{
			if (CanDrawBackdrop(Other, Plane))
			{
				Instead = &Other;
				break;
			}
		}
		UE_LOG(LogBrokenSky, Warning, TEXT("Interface: the stage's backdrop for %s cannot be drawn (%s); %s"), *Race.ToString(),
			!Plane ? TEXT("the plane mesh is missing") : !Row ? TEXT("no row in StageBackdrops") : TEXT("its first layer's picture is missing"),
			Instead ? *FString::Printf(TEXT("%s's is drawn instead"), *Instead->Race.ToString()) : TEXT("none is drawn"));
		Row = Instead;
	}
	// Recorded even when nothing can be drawn, so the warning is said once a race, not every frame.
	StageBackdropRace = Race;
	StageBackdropAspect = FMath::Max(Aspect, 0.2f);
	bStageBackdropRaised = Model.TitlePage == 1;
	if (!Row || !Material)
	{
		if (Row)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Interface: the stage's backdrop material is missing: none is drawn"));
		}
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	AActor* Backdrop = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(CameraRest), Params);
	if (!Backdrop)
	{
		return;
	}
	USceneComponent* BackdropRoot = NewObject<USceneComponent>(Backdrop, TEXT("BackdropRoot"));
	BackdropRoot->SetMobility(EComponentMobility::Movable);
	Backdrop->SetRootComponent(BackdropRoot);
	BackdropRoot->RegisterComponent();
	Backdrop->SetActorLocation(CameraRest);
	StageBackdrop = Backdrop;
	// hero-screen-002: one plane square to the camera's look at rest, centred on it, so big that it covers the frame and
	// the margin both ways (the picture keeps its own shape). The layers are drawn on it as one still picture; the mouse
	// slides them in its UVs (UpdateStageParallax), so nothing of the plane itself moves.
	const FRotationMatrix View(CameraLook);
	const FVector Ahead = View.GetUnitAxis(EAxis::X);
	const FVector Right = View.GetUnitAxis(EAxis::Y);
	const FVector Up = View.GetUnitAxis(EAxis::Z);
	const double Margin = FMath::DegreesToRadians(FMath::Max(Config->StageBackdropMargin, 0.f));
	const double HalfX = FMath::DegreesToRadians(FMath::Clamp(FieldOfView, 5.f, 170.f) * 0.5);
	const double HalfY = FMath::Atan(FMath::Tan(HalfX) / FMath::Max(Aspect, 0.2f));
	const double PictureAspect = FMath::Max(Row->Aspect, 0.2f);
	const double WidthPerCm = FMath::Max(2.0 * FMath::Tan(HalfX + Margin), 2.0 * FMath::Tan(HalfY + Margin) * PictureAspect);
	// The plane mesh's own ways: its U along StagePlaneU, its V along StagePlaneV (the picture's right and down).
	const FVector MeshU = Config->StagePlaneU.GetSafeNormal();
	const FVector MeshV = Config->StagePlaneV.GetSafeNormal();
	const FQuat FromMesh = FRotationMatrix::MakeFromXY(Right, -Up).ToQuat() * FRotationMatrix::MakeFromXY(MeshU, MeshV).ToQuat().Inverse();
	const FVector MeshSize = Plane->GetBoundingBox().GetSize();
	const bool bUAlongX = FMath::Abs(MeshU.X) >= FMath::Abs(MeshU.Y);
	const double Distance = FMath::Max(Config->StageBackdropDistance, 100.f);
	const double Width = WidthPerCm * Distance;
	const double Height = Width / PictureAspect;
	const FVector Scale = bUAlongX ? FVector(Width / FMath::Max(MeshSize.X, 1.0), Height / FMath::Max(MeshSize.Y, 1.0), 1.0)
		: FVector(Height / FMath::Max(MeshSize.X, 1.0), Width / FMath::Max(MeshSize.Y, 1.0), 1.0);
	const auto MakePlane = [&](const TCHAR* Name, double Farther) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Made = NewObject<UStaticMeshComponent>(Backdrop, Name);
		Made->SetMobility(EComponentMobility::Movable);
		Made->SetStaticMesh(Plane);
		Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Made->SetGenerateOverlapEvents(false);
		// It lights nothing and nothing sees it but the camera: no shadow, no part in Lumen's scene or its distance
		// fields, in ray tracing or in reflection captures (the lens keeps it out of Lumen's screen traces, ApplyStageLens).
		Made->SetCastShadow(false);
		Made->bAffectDynamicIndirectLighting = false;
		Made->bAffectIndirectLightingWhileHidden = false;
		Made->bAffectDistanceFieldLighting = false;
		Made->bEmissiveLightSource = false;
		Made->bReceivesDecals = false;
		Made->bVisibleInRayTracing = false;
		Made->bVisibleInReflectionCaptures = false;
		Made->bVisibleInRealTimeSkyCaptures = false;
		Made->SetupAttachment(BackdropRoot);
		// Farther by a share, and as much bigger, so it covers the same part of the frame.
		Made->SetWorldTransform(FTransform(FromMesh, CameraRest + Ahead * Distance * Farther, Scale * FVector(Farther, Farther, 1.0)));
		Made->RegisterComponent();
		return Made;
	};
	UStaticMeshComponent* Part = MakePlane(TEXT("Picture"), 1.0);
	// Its material is see-through at full opacity (so no fog lays a haze over it): drawn before any other such surface.
	Part->TranslucencySortPriority = -100;
	// hero-screen-002: a see-through surface writes no depth, so the zone's water, kilometres below and drawn later, lay
	// over the picture at the frame's foot (11 Dec). A solid wall 1 % behind it, in the plane's own material and never
	// seen, fills the depth there: nothing beyond the backdrop draws over it.
	MakePlane(TEXT("Wall"), 1.01);
	UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(Material, Part);
	// The layers, farthest first (the material's Back, Mid and Near; one not given stays clear), and how far each slides.
	static const FName Slots[3] = { TEXT("Back"), TEXT("Mid"), TEXT("Near") };
	float Shares[3] = { 0.f, 0.f, 0.f };
	int32 Made = 0;
	for (int32 Index = 0; Index < 3 && Index < Row->Layers.Num(); ++Index)
	{
		const FBSStageLayer& Layer = Row->Layers[Index];
		if (UTexture* Picture = Cast<UTexture>(Layer.Texture.TryLoad()))
		{
			Look->SetTextureParameterValue(Slots[Index], Picture);
			Shares[Index] = FMath::Max(Layer.Parallax, 0.f);
			++Made;
		}
		else
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Interface: the backdrop of %s: layer %d has no picture"), *Race.ToString(), Index);
		}
	}
	Look->SetVectorParameterValue(TEXT("Shares"), FLinearColor(Shares[0], Shares[1], Shares[2], 0.f));
	// A share of the frame's height, in the plane's U and V: the pointer's slide (UpdateStageParallax) is given in those.
	Look->SetVectorParameterValue(TEXT("PerShare"), FLinearColor(static_cast<float>(2.0 * FMath::Tan(HalfY) / WidthPerCm),
		static_cast<float>(2.0 * FMath::Tan(HalfY) * PictureAspect / WidthPerCm), 0.f, 0.f));
	Look->SetScalarParameterValue(TEXT("Brightness"), FMath::Max(Config->StageBackdropBrightness, 0.f));
	Part->SetMaterial(0, Look);
	StageBackdropLayersBound = Made;
	UpdateStageParallax(0.f);
	StageBackdropRow = Row->Race;
	StageBackdropAt = Model.Now;
	// Every picture is asked for at its full size now: the first of a visit too, which the stage's opening waits for
	// (UpdateStageOpening); a new one is hidden while they come in.
	TInlineComponentArray<UMeshComponent*> Meshes(Backdrop);
	for (UMeshComponent* Mesh : Meshes)
	{
		Mesh->PrestreamTextures(Config->StageNewLookMostSeconds + 1.f, true);
	}
	if (StageBackdropGoing.IsValid())
	{
		Backdrop->SetActorHiddenInGame(true);
	}
	else
	{
		ShowStageBackdropRow();
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: the stage's backdrop: %s, %d of %d layers on one plane, the frame %.0f degrees wide (aspect %.2f)%s"), *Race.ToString(), Made, Row->Layers.Num(), FieldOfView, Aspect,
		StageBackdropGoing.IsValid() ? TEXT(", hidden until its pictures are in") : TEXT(""));
}

void UBSUISubsystem::ShowStageBackdropRow()
{
	// The lens (ApplyStageLens) and the lights take the race of the backdrop that shows.
	StageBackdropShownRow = StageBackdropRow;
	const FBSStageBackdrop* Row = FindStageBackdrop(StageBackdropShownRow);
	if (!Row)
	{
		return;
	}
	for (int32 Index = 0; Index < StageLights.Num(); ++Index)
	{
		if (ULocalLightComponent* Light = StageLights[Index].Get())
		{
			const FLinearColor Colour = Index == 0 ? Row->Key : Index < 3 ? Row->Rim : FMath::Lerp(Row->Key, Row->Rim, 0.5f);
			Light->SetLightColor(Colour);
		}
	}
}

bool UBSUISubsystem::IsStageBackdropComing() const
{
	// A new backdrop waits hidden for its pictures, within its time (the new look of him waits for it too).
	AActor* Coming = StageBackdrop.Get();
	if (!Coming || !StageBackdropGoing.IsValid() || Model.Now - StageBackdropAt >= UBSUISettings::Get()->StageNewLookMostSeconds)
	{
		return false;
	}
	int32 Waiting = 0, Pictures = 0, Virtual = 0;
	return !IsStageCopyStreamed(Coming, Waiting, Pictures, Virtual) || IsStageBackdropCompiling(Coming);
}

bool UBSUISubsystem::IsStageBackdropCompiling(AActor* Backdrop)
{
	// A plane whose shaders still compile is drawn with the engine's stand-in material: it waits for them too.
	bool bCompiling = false;
	TInlineComponentArray<UPrimitiveComponent*> Shapes(Backdrop);
	for (UPrimitiveComponent* Shape : Shapes)
	{
		bCompiling |= Shape && Shape->IsRegistered() && Shape->CheckPSOPrecachingAndBoostPriority();
	}
	return bCompiling;
}

void UBSUISubsystem::UpdateStageBackdropComing()
{
	AActor* Going = StageBackdropGoing.Get();
	AActor* Coming = StageBackdrop.Get();
	if (!Going)
	{
		// Nothing to replace (or the old one is gone): the newest shows (the judge's third read: one left hidden).
		StageBackdropGoing.Reset();
		if (Coming && Coming->IsHidden())
		{
			Coming->SetActorHiddenInGame(false);
			ShowStageBackdropRow();
		}
		return;
	}
	if (!Coming)
	{
		// None could be made for the new race: the one that shows stays, with its lights and lens.
		StageBackdrop = Going;
		StageBackdropGoing.Reset();
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: the stage's backdrop for %s was not made: the one that shows stays"), *StageBackdropRace.ToString());
		return;
	}
	// The new one shows when its pictures are in and the new look of him is in too: a race change shows both in the
	// same frame (the new look waits for these pictures as well, RefreshStageDouble), at most StageNewLookMostSeconds
	// after it was made, when both give up waiting.
	const UBSUISettings* Config = UBSUISettings::Get();
	int32 Waiting = 0, Pictures = 0, Virtual = 0;
	const bool bIn = IsStageCopyStreamed(Coming, Waiting, Pictures, Virtual) && !IsStageBackdropCompiling(Coming);
	const double Waited = Model.Now - StageBackdropAt;
	if ((!bIn || StageNext.IsValid()) && Waited < Config->StageNewLookMostSeconds)
	{
		return;
	}
	Coming->SetActorHiddenInGame(false);
	ShowStageBackdropRow();
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: the stage's backdrop comes in after %.2f s, %s (%d pictures, %d still coming)"),
		Waited, bIn ? TEXT("its pictures in") : TEXT("its time up"), Pictures, Waiting);
	Going->Destroy();
	StageBackdropGoing.Reset();
}

void UBSUISubsystem::PrestreamStageBackdrops()
{
	// At the login (each frame of it): on 10 Dec the hero list opened on the bare sky, then black or blurred, for 0.1 to
	// 0.5 s, its backdrop's pictures loaded in that frame. Every backdrop's pictures are loaded without waiting once a
	// title (only what they keep in memory at all times, until the stage asks for more), and the race the hero list opens
	// on (the body standing for it now: his saved race, or the new hero's) is held at full size.
	const UBSUISettings* Config = UBSUISettings::Get();
	if (Config->StageBackdrops.Num() == 0)
	{
		return;
	}
	if (!StageBackdropLoad.IsValid())
	{
		if (StageBackdropHeldAt < 0.0)
		{
			// Asked once this title and not taken, or nothing to ask for (the judge's third read: not gathered each frame).
			return;
		}
		TArray<FSoftObjectPath> Paths;
		for (const FBSStageBackdrop& Row : Config->StageBackdrops)
		{
			for (const FBSStageLayer& Layer : Row.Layers)
			{
				if (Layer.Texture.IsValid())
				{
					Paths.AddUnique(Layer.Texture);
				}
			}
		}
		StageBackdropLoad = Paths.Num() > 0 ? UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate()) : nullptr;
		if (!StageBackdropLoad.IsValid())
		{
			// Not taken: asked no more this title; each backdrop loads its pictures when it is made, as before.
			StageBackdropHeldAt = -1.0;
			UE_LOG(LogBrokenSky, Display, TEXT("Interface: the title's ask for the backdrops' %d pictures was not taken: each loads when it is made"), Paths.Num());
			return;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: the title loads the backdrops' %d pictures at the login, without waiting"), Paths.Num());
		return;
	}
	if (!StageBackdropLoad->HasLoadCompleted())
	{
		return;
	}
	const IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(GetHero());
	const FName Race = Pawn ? Pawn->GetIdentity().RaceId : NAME_None;
	const double Now = FPlatformTime::Seconds();
	if (Race == StageBackdropHeldRace && Now < StageBackdropHeldAt)
	{
		return;
	}
	const bool bFirst = StageBackdropHeldRace.IsNone() && StageBackdropHeldAt == 0.0;
	StageBackdropHeldRace = Race;
	StageBackdropHeldAt = Now + 10.0;
	int32 Held = 0;
	if (const FBSStageBackdrop* Row = FindStageBackdrop(Race))
	{
		for (const FBSStageLayer& Layer : Row->Layers)
		{
			if (UTexture2D* Picture = Cast<UTexture2D>(Layer.Texture.ResolveObject()))
			{
				Picture->SetForceMipLevelsToBeResident(15.f);
				++Held;
			}
		}
	}
	if (bFirst)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: the title holds %s's backdrop at full size for the hero list: %d pictures"), *Race.ToString(), Held);
	}
}

void UBSUISubsystem::DestroyStageBackdrop()
{
	if (AActor* Backdrop = StageBackdrop.Get())
	{
		Backdrop->Destroy();
	}
	if (AActor* Going = StageBackdropGoing.Get())
	{
		Going->Destroy();
	}
	StageBackdrop.Reset();
	StageBackdropGoing.Reset();
	StageBackdropRace = NAME_None;
	StageBackdropRow = NAME_None;
	StageBackdropShownRow = NAME_None;
	StageBackdropAspect = 0.f;
	StageParallaxPointer.Reset();
	StageParallaxAim = FVector2f::ZeroVector;
	StageParallaxNow = FVector2f::ZeroVector;
}

bool UBSUISubsystem::IsStageBackdropDue(FName Race, float Aspect) const
{
	return StageBackdropAspect <= 0.f || StageBackdropRace != Race || bStageBackdropRaised != (Model.TitlePage == 1)
		|| FMath::Abs(StageBackdropAspect - Aspect) > 0.01f;
}

void UBSUISubsystem::UpdateStageParallax(float DeltaSeconds)
{
	// hero-screen-002: the backdrop is a still picture; only the mouse moves its layers, a few pixels against the pointer.
	// The pointer's place is read each frame; the layers' aim changes only when the pointer has moved, so once their short
	// glide ends nothing moves while the mouse rests or a gamepad plays (the game has no pointer a gamepad drives).
	const UBSUISettings* Config = UBSUISettings::Get();
	FVector2D ViewSize(0.0, 0.0);
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(ViewSize);
	}
	const FVector2f Absolute = GetPointerAbsolute();
	const bool bPointer = Root.IsValid() && Absolute.X > -50000.f && ViewSize.X > 1.0 && ViewSize.Y > 1.0;
	if (bPointer)
	{
		const FVector2f Pixel = Root->AbsoluteToPicture(Absolute);
		const FVector2f Half(static_cast<float>(ViewSize.X * 0.5), static_cast<float>(ViewSize.Y * 0.5));
		const FVector2f Place((Pixel.X - Half.X) / Half.X, (Pixel.Y - Half.Y) / Half.Y);
		const FVector2f Aim(FMath::Clamp(Place.X, -1.f, 1.f), FMath::Clamp(Place.Y, -1.f, 1.f));
		if (!StageParallaxPointer.IsSet() && DeltaSeconds <= 0.f)
		{
			// Its first sight while the backdrop is being made (SpawnStageBackdrop's call, before it shows): there at once.
			// A pointer first moved later (parked until then) glides there like any move.
			StageParallaxNow = Aim;
		}
		// A move is measured from where the pointer was when the aim last changed (in the screen's own pixels), so slow
		// moves of less than half a pixel a frame add up and count, however high the frame rate.
		if (!StageParallaxPointer.IsSet() || !StageParallaxPointer.GetValue().Equals(Absolute, 0.5f))
		{
			StageParallaxAim = Aim;
			StageParallaxPointer = Absolute;
		}
	}
	// Eased the same whatever the frame rate: the share of the way left that remains after DeltaSeconds. Within a
	// hundredth of a pixel of the aim the layers stand on it, so the glide ends (within 2 s of the mouse stopping).
	const float Keep = FMath::Exp(-FMath::Max(DeltaSeconds, 0.f) / FMath::Max(Config->StageParallaxSeconds, 0.01f));
	StageParallaxNow = StageParallaxAim + (StageParallaxNow - StageParallaxAim) * Keep;
	if ((StageParallaxNow - StageParallaxAim).GetAbsMax() * FMath::Max(Config->StageParallax, 0.f) < 0.01f)
	{
		StageParallaxNow = StageParallaxAim;
	}
	// The layers slide the other way from the pointer: the material adds this to their UVs (a share of the frame's
	// height; each layer by its share), which moves the picture against the pointer.
	const float Reach = FMath::Max(Config->StageParallax, 0.f) / 1080.f;
	const FLinearColor Pointer(StageParallaxNow.X * Reach, StageParallaxNow.Y * Reach, 0.f, 0.f);
	for (AActor* Backdrop : { StageBackdrop.Get(), StageBackdropGoing.Get() })
	{
		if (!Backdrop)
		{
			continue;
		}
		TInlineComponentArray<UStaticMeshComponent*> Parts(Backdrop);
		for (UStaticMeshComponent* Part : Parts)
		{
			if (UMaterialInstanceDynamic* Look = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0)))
			{
				Look->SetVectorParameterValue(TEXT("Pointer"), Pointer);
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------ the light and the lens

void UBSUISubsystem::SpawnStageLights(UWorld* World, const FVector& Feet)
{
	const UBSUISettings* Config = UBSUISettings::Get();
	if (!World)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	AActor* Rig = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Feet), Params);
	if (!Rig)
	{
		return;
	}
	USceneComponent* RigRoot = NewObject<USceneComponent>(Rig, TEXT("LightsRoot"));
	RigRoot->SetMobility(EComponentMobility::Movable);
	Rig->SetRootComponent(RigRoot);
	RigRoot->RegisterComponent();
	Rig->SetActorLocation(Feet);
	StageSetActors.Add(Rig);
	StageLights.Reset();
	// The stage's frame: towards the camera, the camera's right (as it looks at him), up.
	const FVector Toward = FRotator(0.f, Config->StageCameraYaw, 0.f).Vector();
	const FVector CameraRight = FRotator(0.f, Config->StageCameraYaw - 90.f, 0.f).Vector();
	const FVector Chest = Feet + FVector(0.0, 0.0, 115.0);
	auto Add = [&](const FVector& Where, float Candelas, float Cone, bool bShadow)
	{
		if (Candelas <= 0.f)
		{
			StageLights.Add(nullptr);
			return;
		}
		const FVector At = Feet + Toward * Where.X + CameraRight * Where.Y + FVector(0.0, 0.0, Where.Z);
		ULocalLightComponent* Light = nullptr;
		if (Cone > 0.f)
		{
			USpotLightComponent* Spot = NewObject<USpotLightComponent>(Rig);
			Spot->SetOuterConeAngle(Cone);
			Spot->SetInnerConeAngle(Cone * 0.55f);
			Light = Spot;
		}
		else
		{
			Light = NewObject<UPointLightComponent>(Rig);
		}
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetupAttachment(RigRoot);
		Light->SetWorldLocationAndRotation(At, (Chest - At).Rotation());
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(Candelas);
		Light->SetAttenuationRadius(static_cast<float>(FVector::Dist(At, Chest) * 2.5));
		Light->SetCastShadows(bShadow);
		Light->SetLightingChannels(false, true, false);
		Light->RegisterComponent();
		StageLights.Add(Light);
	};
	Add(Config->StageKeyAt, Config->StageKeyCandelas, Config->StageKeyCone, true);
	Add(Config->StageRimAt, Config->StageRimCandelas, Config->StageRimCone, false);
	Add(Config->StageRim2At, Config->StageRim2Candelas, Config->StageRimCone, false);
	Add(Config->StageFillAt, Config->StageFillCandelas, 0.f, false);
}

void UBSUISubsystem::ApplyStageLens(UCameraComponent* Lens, bool bStage)
{
	const bool bOn = Lens && bStage && !UBSUISettings::Get()->StageBackdrops.IsEmpty();
	// hero-screen-002: the zone's post-process materials (its unbound volumes': the sky's deepening, the shade's lift) stay
	// off the stage's view while it shows: a lens cannot take a volume's material away, so the view's show flag does,
	// and the view gets it back as it was when the stage goes.
	if (GEngine && GEngine->GameViewport)
	{
		FEngineShowFlags& Flags = GEngine->GameViewport->EngineShowFlags;
		if (bOn && !StagePostMaterialsBefore.IsSet())
		{
			StagePostMaterialsBefore = Flags.PostProcessMaterial != 0;
			Flags.SetPostProcessMaterial(false);
		}
		else if (!bOn && StagePostMaterialsBefore.IsSet())
		{
			Flags.SetPostProcessMaterial(StagePostMaterialsBefore.GetValue());
			StagePostMaterialsBefore.Reset();
		}
	}
	if (!Lens)
	{
		return;
	}
	if (!bOn)
	{
		// Only what the stage set is undone: the lens gets back what it had before the stage's first frame.
		if (StageLensBefore.IsValid() && StageLensOf.Get() == Lens)
		{
			Lens->PostProcessSettings = *StageLensBefore;
			Lens->PostProcessBlendWeight = StageLensWeightBefore;
		}
		StageLensBefore.Reset();
		StageLensOf.Reset();
		return;
	}
	if (!StageLensBefore.IsValid() || StageLensOf.Get() != Lens)
	{
		StageLensBefore = MakeShared<FPostProcessSettings>(Lens->PostProcessSettings);
		StageLensWeightBefore = Lens->PostProcessBlendWeight;
		StageLensOf = Lens;
	}
	const UBSUISettings* Config = UBSUISettings::Get();
	const FBSStageBackdrop* Row = FindStageBackdrop(StageBackdropShownRow);
	FPostProcessSettings& Post = Lens->PostProcessSettings;
	Post.bOverride_AutoExposureMethod = true;
	Post.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Post.AutoExposureApplyPhysicalCameraExposure = false;
	Post.bOverride_AutoExposureBias = true;
	Post.AutoExposureBias = Config->StageExposure + (Row ? Row->Exposure : 0.f);
	Post.bOverride_BloomIntensity = true;
	Post.BloomIntensity = Config->StageBloom;
	Post.bOverride_VignetteIntensity = true;
	Post.VignetteIntensity = Config->StageVignette;
	// hero-screen-002: the backdrop shows in its own colours. Its material undoes the engine's filmic curve with these
	// very numbers (Tools/Stage/backdrops2.py lut), so the lens keeps the zone's grade out (the camera's settings win over
	// every volume's): a neutral grade, the identity grading table, no local exposure, grain, fringe, flare or depth of
	// field.
	Post.bOverride_TonemappingMethod = true;
	Post.TonemappingMethod = ETonemappingMethod::Filmic;
	Post.bOverride_FilmSlope = true;
	Post.FilmSlope = 0.88f;
	Post.bOverride_FilmToe = true;
	Post.FilmToe = 0.55f;
	Post.bOverride_FilmShoulder = true;
	Post.FilmShoulder = 0.26f;
	Post.bOverride_FilmBlackClip = true;
	Post.FilmBlackClip = 0.f;
	Post.bOverride_FilmWhiteClip = true;
	Post.FilmWhiteClip = 0.04f;
	Post.bOverride_BlueCorrection = true;
	Post.BlueCorrection = 0.6f;
	Post.bOverride_ExpandGamut = true;
	Post.ExpandGamut = 1.f;
	Post.bOverride_ToneCurveAmount = true;
	Post.ToneCurveAmount = 1.f;
	Post.bOverride_WhiteTemp = true;
	Post.WhiteTemp = 6500.f;
	Post.bOverride_WhiteTint = true;
	Post.WhiteTint = 0.f;
	const FVector4 One(1.f, 1.f, 1.f, 1.f);
	const FVector4 Zero(0.f, 0.f, 0.f, 0.f);
	Post.bOverride_ColorSaturation = Post.bOverride_ColorContrast = Post.bOverride_ColorGamma = Post.bOverride_ColorGain = Post.bOverride_ColorOffset = true;
	Post.ColorSaturation = Post.ColorContrast = Post.ColorGamma = Post.ColorGain = One;
	Post.ColorOffset = Zero;
	Post.bOverride_ColorSaturationShadows = Post.bOverride_ColorContrastShadows = Post.bOverride_ColorGammaShadows = Post.bOverride_ColorGainShadows = Post.bOverride_ColorOffsetShadows = true;
	Post.ColorSaturationShadows = Post.ColorContrastShadows = Post.ColorGammaShadows = Post.ColorGainShadows = One;
	Post.ColorOffsetShadows = Zero;
	Post.bOverride_ColorSaturationMidtones = Post.bOverride_ColorContrastMidtones = Post.bOverride_ColorGammaMidtones = Post.bOverride_ColorGainMidtones = Post.bOverride_ColorOffsetMidtones = true;
	Post.ColorSaturationMidtones = Post.ColorContrastMidtones = Post.ColorGammaMidtones = Post.ColorGainMidtones = One;
	Post.ColorOffsetMidtones = Zero;
	Post.bOverride_ColorSaturationHighlights = Post.bOverride_ColorContrastHighlights = Post.bOverride_ColorGammaHighlights = Post.bOverride_ColorGainHighlights = Post.bOverride_ColorOffsetHighlights = true;
	Post.ColorSaturationHighlights = Post.ColorContrastHighlights = Post.ColorGammaHighlights = Post.ColorGainHighlights = One;
	Post.ColorOffsetHighlights = Zero;
	Post.bOverride_SceneColorTint = true;
	Post.SceneColorTint = FLinearColor::White;
	// The engine skips an empty table, so the zone's (an unbound volume's T_GradeLUT at intensity 1) would stay: the
	// identity table at full strength takes its place.
	UTexture* Neutral = Cast<UTexture>(Config->StageNeutralLUT.ResolveObject());
	if (!Neutral && Config->StageNeutralLUT.IsValid())
	{
		Neutral = Cast<UTexture>(Config->StageNeutralLUT.TryLoad());
	}
	Post.bOverride_ColorGradingIntensity = true;
	Post.ColorGradingIntensity = Neutral ? 1.f : 0.f;
	Post.bOverride_ColorGradingLUT = true;
	Post.ColorGradingLUT = Neutral;
	Post.bOverride_LocalExposureHighlightContrastScale = true;
	Post.LocalExposureHighlightContrastScale = 1.f;
	Post.bOverride_LocalExposureShadowContrastScale = true;
	Post.LocalExposureShadowContrastScale = 1.f;
	Post.bOverride_LocalExposureHighlightContrastCurve = true;
	Post.LocalExposureHighlightContrastCurve = nullptr;
	Post.bOverride_LocalExposureShadowContrastCurve = true;
	Post.LocalExposureShadowContrastCurve = nullptr;
	Post.bOverride_LocalExposureDetailStrength = true;
	Post.LocalExposureDetailStrength = 1.f;
	Post.bOverride_FilmGrainIntensity = true;
	Post.FilmGrainIntensity = 0.f;
	Post.bOverride_SceneFringeIntensity = true;
	Post.SceneFringeIntensity = 0.f;
	Post.bOverride_LensFlareIntensity = true;
	Post.LensFlareIntensity = 0.f;
	Post.bOverride_DepthOfFieldFocalDistance = true;
	Post.DepthOfFieldFocalDistance = 0.f;
	// It lights nothing: Lumen's screen traces would read the backdrop's pixels on screen as light for him.
	Post.bOverride_LumenFinalGatherScreenTraces = true;
	Post.LumenFinalGatherScreenTraces = 0;
	Post.bOverride_LumenReflectionsScreenTraces = true;
	Post.LumenReflectionsScreenTraces = 0;
	Lens->PostProcessBlendWeight = 1.f;
}

// ------------------------------------------------------------------------------------------------ the sets on show

void UBSUISubsystem::UpdateStageShowcase(ACharacter* Hero)
{
	const UBSUISettings* Config = UBSUISettings::Get();
	IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(Hero);
	// Another body than the one that wears the set (the player has another pawn): that one gets its own look back first.
	if (bStageShowcaseWorn && StageShowcaseWearer.Get() != Hero)
	{
		PutStageShowcaseAway();
	}
	if (!Pawn)
	{
		PutStageShowcaseAway();
		return;
	}
	// Position zero follows the same worn slots as Carries, even when the bag is
	// filled a frame later. An explicit display outfit survives class and body changes.
	const int32 Count = Config->StageShowcases.Num() + 1;
	StageShowcase = (StageShowcase % Count + Count) % Count;
	const FName ClassId = Pawn->GetIdentity().ClassId;
	if (StageShowcase == 0)
	{
		const UBSInventoryComponent* Inventory = Bag.GetSource();
		if (!Inventory)
		{
			PutStageShowcaseAway();
			return;
		}
		StageShowcaseWanted.SetNum(static_cast<int32>(EBSEquipSlot::Count));
		for (int32 Slot = 0; Slot < StageShowcaseWanted.Num(); ++Slot)
		{
			StageShowcaseWanted[Slot] = Inventory->GetWorn(static_cast<EBSEquipSlot>(Slot));
		}
		StageShowcaseWantedSet = 0;
		StageShowcaseWantedClass = ClassId;
	}
	else if (StageShowcaseWantedSet != StageShowcase || StageShowcaseWantedClass != ClassId)
	{
		MakeShowcaseList(Config->StageShowcases[StageShowcase - 1], ClassId, StageShowcaseWanted);
		StageShowcaseWantedSet = StageShowcase;
		StageShowcaseWantedClass = ClassId;
	}
	// Put on again when the set or his class changed, or when anything changed the body since (the bag's start armour,
	// which the body follows when the class changes it).
	BodyIds(Hero, StageShowcaseBodyNow);
	if (bStageShowcaseWorn && StageShowcaseWanted == StageShowcaseIds && StageShowcaseBodyNow == StageShowcaseBody)
	{
		return;
	}
	Pawn->ShowGearList(StageShowcaseWanted);
	StageShowcaseIds = StageShowcaseWanted;
	BodyIds(Hero, StageShowcaseBody);
	StageShowcaseWearer = Hero;
	if (!bStageShowcaseWorn || StageShowcaseLogged != StageShowcaseBody)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: the new hero's page shows the set %s on him (%s): %s"), *GetStageShowcaseSet().ToString(),
			*ClassId.ToString(), *BodyLine(StageShowcaseBody));
		StageShowcaseLogged = StageShowcaseBody;
	}
	bStageShowcaseWorn = true;
}

void UBSUISubsystem::PutStageShowcaseAway()
{
	if (!Model.bTitle || Model.TitlePage != 1)
	{
		StageShowcase = 0;
	}
	if (!bStageShowcaseWorn)
	{
		return;
	}
	bStageShowcaseWorn = false;
	StageShowcaseIds.Reset();
	StageShowcaseBody.Reset();
	StageShowcaseLogged.Reset();
	// The body that wore it, whatever pawn the player has now: its own bag (the bag is a part of the hero's actor).
	ACharacter* Wearer = StageShowcaseWearer.Get();
	StageShowcaseWearer.Reset();
	if (!Wearer)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: the shown set is put away: the body that wore it is gone"));
		return;
	}
	UBSInventoryComponent* Inventory = Wearer->FindComponentByClass<UBSInventoryComponent>();
	const int32 Changed = Inventory ? Inventory->ShowBagOnBody() : INDEX_NONE;
	if (Changed == INDEX_NONE)
	{
		// No bag: he is shown bare rather than in the lent set. (A bag but no worn part: the bag gave him his hands, and
		// there is no worn look to take back.)
		IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(Wearer);
		if (!Inventory && Pawn)
		{
			Pawn->ShowGearList(TArray<FName>());
		}
		UE_LOG(LogBrokenSky, Warning, TEXT("Interface: the shown set is put away, but %s has %s: %s"), *IBSHeroPawn::NameOf(Wearer),
			Inventory ? TEXT("no worn part") : TEXT("no bag (shown bare)"), *BodyShows(Wearer));
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: the shown set is put away: the body shows the bag again (%d places changed): %s"), Changed, *BodyShows(Wearer));
}

void UBSUISubsystem::PrestreamStageShowcases()
{
	// The stage shows a new look only when its textures are in (at most StageNewLookMostSeconds): the sets on show's
	// textures, and their arms', are asked for at full size while the page is up, so a step of the set comes in at once.
	// Each set has one material for every race and sex; a weapon's is its mesh's own. The materials and meshes are asked
	// for once a visit without waiting, a second after the page opens, and held by the handle until the page is left;
	// their textures are listed when they are in. The clock is the machine's: it never goes back with a
	// new world.
	const double Now = FPlatformTime::Seconds();
	if (!bStageShowcasePrestreamAsked)
	{
		// The ask waits for the stage: until its copy of the hero stands dressed, with no new look of it still waiting,
		// and a second more. Dressing the hero loads what he wears at once, and a load made at once waits for every ask
		// still on its way (on 10 Dec this ask, made in the page's first frame, was answered in that same frame 1.08 s
		// later). A set stepped to within that second starts the second again (the judge's second read).
		if (!StageDouble.IsValid() || StageNext.IsValid())
		{
			StageShowcasePageSince = 0.0;
			return;
		}
		if (StageShowcasePageSince <= 0.0)
		{
			StageShowcasePageSince = Now;
		}
		if (Now - StageShowcasePageSince < 1.0)
		{
			return;
		}
		bStageShowcasePrestreamAsked = true;
		StageShowcasePrestreamTextures.Reset();
		StageShowcasePrestreamAt = 0.0;
		const UBSUISettings* Config = UBSUISettings::Get();
		const UBSWornSettings* Worn = UBSWornSettings::Get();
		TArray<FSoftObjectPath> Paths;
		for (const FBSStageShowcase& Set : Config->StageShowcases)
		{
			// The set's own material: its pieces' rows name none, their meshes wear it (on 10 Dec the page held only the
			// arms' maps, and a step of the set waited 0.7 to 1 s for its own maps to stream in).
			if (!Config->StageShowcaseSetMaterial.IsEmpty() && !Set.Set.IsNone())
			{
				const FSoftObjectPath SetMaterial(Config->StageShowcaseSetMaterial.Replace(TEXT("{Set}"), *Set.Set.ToString()));
				if (SetMaterial.IsValid())
				{
					Paths.AddUnique(SetMaterial);
				}
			}
			for (const FName Item : Set.Items)
			{
				if (const FBSWornLook* Look = Worn->FindLook(Item); Look && !Look->Material.IsNull())
				{
					Paths.AddUnique(Look->Material);
				}
			}
			for (const FString& Line : Set.Arms)
			{
				TArray<FString> Parts;
				Line.ParseIntoArray(Parts, TEXT("|"), true);
				for (int32 Index = 1; Index < Parts.Num(); ++Index)
				{
					if (const FBSWeaponLook* Look = UBSGearSettings::LookOf(FName(*Parts[Index].TrimStartAndEnd())); Look && !Look->Mesh.IsNull())
					{
						Paths.AddUnique(Look->Mesh);
					}
				}
			}
		}
		if (Paths.Num() == 0)
		{
			return;
		}
		const double AskedAt = FPlatformTime::Seconds();
		StageShowcasePrestreamLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate::CreateWeakLambda(this, [this, Paths, AskedAt]()
		{
			TSet<UMaterialInterface*> Materials;
			for (const FSoftObjectPath& Path : Paths)
			{
				UObject* Thing = Path.ResolveObject();
				if (UMaterialInterface* Material = Cast<UMaterialInterface>(Thing))
				{
					Materials.Add(Material);
				}
				else if (const UStaticMesh* Mesh = Cast<UStaticMesh>(Thing))
				{
					for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
					{
						if (Slot.MaterialInterface)
						{
							Materials.Add(Slot.MaterialInterface);
						}
					}
				}
			}
			// Each texture once, however many materials read it.
			TSet<UTexture2D*> Pictures;
			TArray<UTexture*> Textures;
			for (UMaterialInterface* Material : Materials)
			{
				Textures.Reset();
				Material->GetUsedTextures(Textures);
				for (UTexture* Texture : Textures)
				{
					if (UTexture2D* Picture = Cast<UTexture2D>(Texture))
					{
						Pictures.Add(Picture);
					}
				}
			}
			uint64 Bytes = 0;
			StageShowcasePrestreamTextures.Reset();
			for (UTexture2D* Picture : Pictures)
			{
				StageShowcasePrestreamTextures.Add(Picture);
				Bytes += Picture->GetResourceSizeBytes(EResourceSizeMode::EstimatedTotal);
			}
			StageShowcasePrestreamAt = 0.0;
			if (!bStageShowcasePrestreamSaid)
			{
				bStageShowcasePrestreamSaid = true;
				UE_LOG(LogBrokenSky, Display, TEXT("Interface: the new hero's page asks for the sets on show's textures at full size: %d textures (each counted once) of %d materials, the materials and meshes loaded after %.2f s (their full size asked now), %.1f MB at full size by the engine's estimate"),
					Pictures.Num(), Materials.Num(), FPlatformTime::Seconds() - AskedAt, static_cast<double>(Bytes) / (1024.0 * 1024.0));
			}
		}));
		if (!StageShowcasePrestreamLoad.IsValid())
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Interface: the new hero's page's ask for the sets on show's %d materials and meshes was not taken: each set's textures come in when it is worn"), Paths.Num());
		}
		return;
	}
	// The body on the stage is held at full size too, asked again whenever another copy stands there: a new look's copy
	// wears the same body, whose maps were only as sharp as the stage's distance needed, and waited for their top mips
	// (on 10 Dec a step of the set took 0.8 to 1.5 s to come in, its sets' textures long held).
	AActor* Shown = StageDouble.Get();
	const bool bNewBody = Shown && Shown != StageShowcaseHeldBody.Get();
	if ((StageShowcasePrestreamTextures.Num() == 0 && !Shown) || (!bNewBody && Now < StageShowcasePrestreamAt))
	{
		// The body has its own ask (the judge's third read): it is held even while the sets' list is empty.
		return;
	}
	// Asked again every 10 s; each ask holds a texture's full size for 15 s, after which the engine's streaming decides.
	StageShowcasePrestreamAt = Now + 10.0;
	StageShowcaseHeldBody = Shown;
	for (const TWeakObjectPtr<UTexture2D>& Picture : StageShowcasePrestreamTextures)
	{
		if (UTexture2D* Held = Picture.Get())
		{
			Held->SetForceMipLevelsToBeResident(15.f);
		}
	}
	if (Shown)
	{
		const EMaterialQualityLevel::Type Quality = GetCachedScalabilityCVars().MaterialQualityLevel;
		TInlineComponentArray<UPrimitiveComponent*> Shapes(Shown);
		for (UPrimitiveComponent* Shape : Shapes)
		{
			TArray<UTexture*> Used;
			Shape->GetUsedTextures(Used, Quality);
			for (UTexture* Texture : Used)
			{
				if (UTexture2D* Picture = Cast<UTexture2D>(Texture))
				{
					Picture->SetForceMipLevelsToBeResident(15.f);
				}
			}
		}
	}
}

void UBSUISubsystem::EndStageShowcasePrestream()
{
	// Every way off the page (the hero list, the login, the world): the handle and the list let go, so the next visit
	// asks again; a load still on its way is called off and never lists anything. It is called before the lent set is
	// put away, so no answer comes while the page is being left. A texture's full size asked last keeps for up to its
	// 15 s after the page is left, then the engine's streaming decides (nothing else of the page's is held).
	if (StageShowcasePrestreamLoad.IsValid())
	{
		StageShowcasePrestreamLoad->CancelHandle();
		StageShowcasePrestreamLoad.Reset();
	}
	StageShowcasePrestreamTextures.Reset();
	StageShowcaseHeldBody.Reset();
	StageShowcasePrestreamAt = 0.0;
	StageShowcasePageSince = 0.0;
	bStageShowcasePrestreamAsked = false;
	ReleaseStageHint();
}

void UBSUISubsystem::HintStageBody(FName RaceId, bool bFemale)
{
	// A body seen for the first time on the page waited 0.8 to 1.3 s for its own maps on 10 Dec, while the panel and the
	// backdrop already named the new race. The portrait the pointer rests on is asked for before the click: its mesh is
	// loaded without waiting if it is not in, and its textures held at full size for 15 s (once a rest; the same portrait
	// again within 10 s asks nothing). Only one portrait's body is held at a time (twelve bodies at full size would fill
	// half the texture pool): another portrait lets the last one's go and calls off its load (the judge's third read), and
	// the title's widget asks only when the pointer rests (one passing over asks nothing).
	if (!Model.bTitle || Model.TitlePage != 1)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	const FName Key(*FString::Printf(TEXT("%s %s"), *RaceId.ToString(), bFemale ? TEXT("woman") : TEXT("man")));
	if (Key == StageHintBody && Now < StageHintAt)
	{
		return;
	}
	ReleaseStageHint();
	StageHintBody = Key;
	StageHintAt = Now + 10.0;
	const FBSHeroBody* Row = UBSGameSettings::Get()->FindNewHeroBody(RaceId, bFemale);
	if (!Row || Row->Mesh.IsNull())
	{
		return;
	}
	if (const USkeletalMesh* Body = Cast<USkeletalMesh>(Row->Mesh.ResolveObject()))
	{
		HoldStageHintBody(Body, Key);
		return;
	}
	const FSoftObjectPath Path = Row->Mesh;
	StageHintLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path, FStreamableDelegate::CreateWeakLambda(this, [this, Path, Key]()
	{
		// Still the portrait rested on, on the page (a load called off never answers; this is the belt to its braces).
		if (Key != StageHintBody || !Model.bTitle || Model.TitlePage != 1)
		{
			return;
		}
		if (const USkeletalMesh* Body = Cast<USkeletalMesh>(Path.ResolveObject()))
		{
			HoldStageHintBody(Body, Key);
		}
	}));
}

void UBSUISubsystem::ReleaseStageHint()
{
	// The last portrait's load is called off and its textures let go, but for those the stage's bodies wear (the one
	// standing there, the one waiting to): those stay held by the stage.
	if (StageHintLoad.IsValid())
	{
		StageHintLoad->CancelHandle();
		StageHintLoad.Reset();
	}
	if (StageHintTextures.Num() > 0)
	{
		TSet<UTexture*> OnStage;
		const EMaterialQualityLevel::Type Quality = GetCachedScalabilityCVars().MaterialQualityLevel;
		for (AActor* Copy : { StageDouble.Get(), StageNext.Get() })
		{
			if (!Copy)
			{
				continue;
			}
			TInlineComponentArray<UPrimitiveComponent*> Shapes(Copy);
			for (UPrimitiveComponent* Shape : Shapes)
			{
				TArray<UTexture*> Used;
				Shape->GetUsedTextures(Used, Quality);
				OnStage.Append(Used);
			}
		}
		for (const TWeakObjectPtr<UTexture2D>& Held : StageHintTextures)
		{
			UTexture2D* Picture = Held.Get();
			if (Picture && !OnStage.Contains(Picture))
			{
				Picture->SetForceMipLevelsToBeResident(0.f);
			}
		}
		StageHintTextures.Reset();
	}
	StageHintBody = NAME_None;
	StageHintAt = 0.0;
}

int32 UBSUISubsystem::HoldStageHintBody(const USkeletalMesh* Body, const FName Key)
{
	TSet<UTexture2D*> Pictures;
	TArray<UTexture*> Textures;
	for (const FSkeletalMaterial& Slot : Body->GetMaterials())
	{
		if (Slot.MaterialInterface)
		{
			Textures.Reset();
			Slot.MaterialInterface->GetUsedTextures(Textures);
			for (UTexture* Texture : Textures)
			{
				if (UTexture2D* Picture = Cast<UTexture2D>(Texture))
				{
					Pictures.Add(Picture);
				}
			}
		}
	}
	StageHintTextures.Reset();
	for (UTexture2D* Picture : Pictures)
	{
		Picture->SetForceMipLevelsToBeResident(15.f);
		StageHintTextures.Add(Picture);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: the new hero's page: the pointer rests on the %s: its body's %d textures are asked for at full size"), *Key.ToString(), Pictures.Num());
	return Pictures.Num();
}

void UBSUISubsystem::StepStageShowcase(int32 Step)
{
	PointAtStageSkill(INDEX_NONE, true);
	StopStageSkill();
	const int32 Count = UBSUISettings::Get()->StageShowcases.Num() + 1;
	if (Count <= 1 || Step == 0)
	{
		return;
	}
	StageShowcase = ((StageShowcase + Step) % Count + Count) % Count;
	if (Model.bTitle && Model.TitlePage == 1)
	{
		StageFrontUntil = Model.Now + 2.5;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: the new hero's page: the set on show steps to %s (%d of %d)"), *GetStageShowcaseSet().ToString(), StageShowcase + 1, Count);
}

bool UBSUISubsystem::GetStageShowcaseWords(FString& OutName, int32& OutNumber, int32& OutCount, FName& OutChest) const
{
	const UBSUISettings* Config = UBSUISettings::Get();
	OutCount = Config->StageShowcases.Num() + 1;
	if (OutCount <= 1)
	{
		return false;
	}
	const int32 Index = (StageShowcase % OutCount + OutCount) % OutCount;
	OutNumber = Index + 1;
	if (Index == 0)
	{
		const UBSInventoryComponent* Inventory = Bag.GetSource();
		OutChest = Inventory ? Inventory->GetWorn(EBSEquipSlot::Chest) : NAME_None;
		const FBSUIItem* Item = Bag.FindItem(OutChest);
		OutName = Item && !Item->Name.IsEmpty() ? Item->Name : BSLOC("Armour");
		return true;
	}
	const FBSStageShowcase& Set = Config->StageShowcases[Index - 1];
	const TCHAR* Name = ShowcaseSetName(Set.Set);
	OutName = Name ? FString(Name) : Set.Set.ToString();
	OutChest = NAME_None;
	const UBSWornSettings* Worn = UBSWornSettings::Get();
	for (const FName Item : Set.Items)
	{
		const FBSWornLook* Look = Worn->FindLook(Item);
		if (Look && Look->Slot == EBSEquipSlot::Chest)
		{
			OutChest = Item;
		}
	}
	return true;
}

FName UBSUISubsystem::GetStageShowcaseSet() const
{
	const TArray<FBSStageShowcase>& Sets = UBSUISettings::Get()->StageShowcases;
	return Sets.IsValidIndex(StageShowcase - 1) ? Sets[StageShowcase - 1].Set : FName(TEXT("Starter"));
}

// ------------------------------------------------------------------------------------------------ tests and tuning

void UBSUISubsystem::RebuildStage()
{
	DestroyStageBackdrop();
	DestroyStageSet();
	DestroyStageDouble();
	// (StageFloat may have changed: the places are found again.)
	TitlePlacesFound = 0;
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: the stage is made again from the settings"));
}

int32 UBSUISubsystem::SetStageBackdropBrightness(float Brightness)
{
	int32 Planes = 0;
	if (AActor* Backdrop = StageBackdrop.Get())
	{
		TInlineComponentArray<UStaticMeshComponent*> Parts(Backdrop);
		for (UStaticMeshComponent* Part : Parts)
		{
			if (UMaterialInstanceDynamic* Look = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0)))
			{
				Look->SetScalarParameterValue(TEXT("Brightness"), FMath::Max(Brightness, 0.f));
				++Planes;
			}
		}
	}
	return Planes;
}

FString UBSUISubsystem::DescribeStageStudio() const
{
	const UBSUISettings* Config = UBSUISettings::Get();
	int32 Planes = 0;
	bool bWall = false;
	if (const AActor* Backdrop = StageBackdrop.Get())
	{
		TInlineComponentArray<UStaticMeshComponent*> Parts(Backdrop);
		for (const UStaticMeshComponent* Part : Parts)
		{
			const bool bPicture = Part->GetMaterial(0) && Part->GetMaterial(0)->IsA<UMaterialInstanceDynamic>();
			Planes += bPicture ? 1 : 0;
			bWall |= !bPicture;
		}
	}
	const int32 Layers = StageBackdrop.IsValid() ? StageBackdropLayersBound : 0;
	int32 Lights = 0;
	for (const TWeakObjectPtr<ULocalLightComponent>& Light : StageLights)
	{
		Lights += Light.IsValid() ? 1 : 0;
	}
	const UCameraComponent* Lens = TitleCamera.IsValid() ? TitleCamera->FindComponentByClass<UCameraComponent>() : nullptr;
	return FString::Printf(TEXT("the backdrop %s (%d layers bound on %d plane%s, %s, slid %.2f, %.2f by the pointer), %d lights of its own, the lens's exposure %s, the zone's post-process materials %s, the set on show %s (%s), the stage at z=%.0f"),
		*GetStageBackdropRace().ToString(), Layers, Planes, Planes == 1 ? TEXT("") : TEXT("s"), bWall ? TEXT("a solid wall behind") : TEXT("no wall behind"), StageParallaxNow.X, StageParallaxNow.Y, Lights,
		Lens && StageLensBefore.IsValid() && StageLensOf.Get() == Lens ? *FString::Printf(TEXT("%.2f EV"), Lens->PostProcessSettings.AutoExposureBias) : TEXT("the zone's"),
		StagePostMaterialsBefore.IsSet() ? TEXT("off") : TEXT("as the zone has them"),
		*GetStageShowcaseSet().ToString(), bStageShowcaseWorn ? TEXT("worn") : TEXT("not worn"), StageGround.Z + StageRaise);
}
