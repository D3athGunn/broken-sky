#include "BSLanterns.h"
#include "BSLightCheats.h"
#include "BSSun.h"
#include "BSWorldSignals.h"
#include "BrokenSky.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

namespace BSLanterns
{

	FString File()
	{
		return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data/light.json"));
	}

	float Number(const TSharedPtr<FJsonObject>& Object, const TCHAR* Name, float Default)
	{
		double Value = 0.0;
		return Object->TryGetNumberField(Name, Value) ? static_cast<float>(Value) : Default;
	}
}

UBSLanternSubsystem* UBSLanternSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UBSLanternSubsystem>() : nullptr;
}

bool UBSLanternSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// A dedicated server draws nothing (a server that runs in the editor is known when its world begins to play).
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

bool UBSLanternSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBSLanternSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	UBSLightCheats::RegisterWithCheatManagers();
	// A dedicated server draws nothing: no lights to make, no level to search (the judge's read of light-005).
	if (InWorld.GetNetMode() == NM_DedicatedServer)
	{
		bNoView = true;
		UE_LOG(LogBrokenSky, Display, TEXT("BSLanterns: a dedicated server: no lantern lights."));
		return;
	}
	FString Why;
	if (!Load(Why))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLanterns: %s: no lantern lights."), *Why);
		return;
	}
	bLoaded = true;
	FindLanterns();
	Listen();
	Apply();
	LogState();
	// What the quests set out when play begins (a lit lamp of the Skysteps) is found a moment later.
	TWeakObjectPtr<UBSLanternSubsystem> Weak(this);
	FTimerHandle Later;
	InWorld.GetTimerManager().SetTimer(Later, FTimerDelegate::CreateLambda([Weak]()
	{
		if (UBSLanternSubsystem* Self = Weak.Get())
		{
			if (!Self->bGone)
			{
				Self->Refresh();
			}
		}
	}), 3.0f, false);
}

void UBSLanternSubsystem::Deinitialize()
{
	bGone = true;
	StopListening();
	Lights.Reset();
	Holder = nullptr;
	Super::Deinitialize();
}

bool UBSLanternSubsystem::Load(FString& OutWhy)
{
	// From the defaults; the settings there were come back if the file fails part way.
	FSettings Was = MoveTemp(Settings);
	Settings = FSettings();
	if (!ReadFile(OutWhy))
	{
		Settings = MoveTemp(Was);
		return false;
	}
	return true;
}

bool UBSLanternSubsystem::IsLanternMesh(const UStaticMesh* Mesh) const
{
	if (!Mesh)
	{
		return false;
	}
	const FSoftObjectPath Path(Mesh);
	return Settings.Kinds.ContainsByPredicate([&Path](const FKind& Kind) { return Kind.Mesh == Path; });
}

bool UBSLanternSubsystem::ReadFile(FString& OutWhy)
{
	FString Body;
	if (!FFileHelper::LoadFileToString(Body, *BSLanterns::File()))
	{
		OutWhy = TEXT("no light.json");
		return false;
	}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutWhy = TEXT("light.json is not JSON");
		return false;
	}
	// Only the levels the file is for (the zone), as the rest of light.json.
	const UWorld* World = GetWorld();
	const FString Level = World ? UWorld::RemovePIEPrefix(World->GetMapName()) : FString();
	const TArray<TSharedPtr<FJsonValue>>* Levels = nullptr;
	if (Root->TryGetArrayField(TEXT("levels"), Levels) && Levels)
	{
		bool bFor = false;
		for (const TSharedPtr<FJsonValue>& Name : *Levels)
		{
			bFor |= Name.IsValid() && Name->AsString() == Level;
		}
		if (!bFor)
		{
			OutWhy = FString::Printf(TEXT("light.json is not for the level %s"), *Level);
			return false;
		}
	}
	const TSharedPtr<FJsonObject>* Section = nullptr;
	if (!Root->TryGetObjectField(TEXT("lanterns"), Section) || !Section)
	{
		OutWhy = TEXT("light.json has no \"lanterns\"");
		return false;
	}
	const TSharedPtr<FJsonObject>& L = *Section;
	const TArray<TSharedPtr<FJsonValue>>* Rgb = nullptr;
	if (L->TryGetArrayField(TEXT("colour"), Rgb) && Rgb && Rgb->Num() >= 3)
	{
		Settings.Colour = FLinearColor((*Rgb)[0]->AsNumber(), (*Rgb)[1]->AsNumber(), (*Rgb)[2]->AsNumber());
	}
	Settings.Candelas = BSLanterns::Number(L, TEXT("candelas"), Settings.Candelas);
	Settings.RadiusCm = BSLanterns::Number(L, TEXT("radius_cm"), Settings.RadiusCm);
	Settings.SourceRadiusCm = BSLanterns::Number(L, TEXT("source_radius_cm"), Settings.SourceRadiusCm);
	Settings.FadeFromM = BSLanterns::Number(L, TEXT("fade_from_m"), Settings.FadeFromM);
	Settings.DrawM = FMath::Max(BSLanterns::Number(L, TEXT("draw_m"), Settings.DrawM), Settings.FadeFromM + 1.f);
	Settings.OnBelowDegrees = BSLanterns::Number(L, TEXT("on_below_degrees"), Settings.OnBelowDegrees);
	Settings.FullBelowDegrees = FMath::Min(BSLanterns::Number(L, TEXT("full_below_degrees"), Settings.FullBelowDegrees), Settings.OnBelowDegrees - 0.1f);
	Settings.DayShare = FMath::Clamp(BSLanterns::Number(L, TEXT("day_share"), Settings.DayShare), 0.f, 1.f);
	Settings.DayOffDegrees = FMath::Max(BSLanterns::Number(L, TEXT("day_off_degrees"), Settings.DayOffDegrees), Settings.OnBelowDegrees + 10.f);
	Settings.IndirectIntensity = BSLanterns::Number(L, TEXT("indirect"), Settings.IndirectIntensity);
	Settings.Volumetric = FMath::Max(0.f, BSLanterns::Number(L, TEXT("volumetric"), Settings.Volumetric));
	Settings.FalloffExponent = FMath::Max(0.f, BSLanterns::Number(L, TEXT("falloff_exponent"), Settings.FalloffExponent));
	Settings.OffVariable = nullptr;
	Settings.OffLevels.Reset();
	const TSharedPtr<FJsonObject>* Off = nullptr;
	if (L->TryGetObjectField(TEXT("off_at"), Off) && Off)
	{
		FString Name;
		const TArray<TSharedPtr<FJsonValue>>* At = nullptr;
		if ((*Off)->TryGetStringField(TEXT("variable"), Name) && (*Off)->TryGetArrayField(TEXT("levels"), At) && At)
		{
			Settings.OffVariable = IConsoleManager::Get().FindConsoleVariable(*Name);
			for (const TSharedPtr<FJsonValue>& Each : *At)
			{
				Settings.OffLevels.Add(static_cast<int32>(Each->AsNumber()));
			}
		}
	}
	LoadMeshes(L, TEXT("glass_cm"), false);
	// light-006: the fires (a forge, a hearth): lit by day and by night, with a look of their own.
	const TSharedPtr<FJsonObject>* FireSection = nullptr;
	if (Root->TryGetObjectField(TEXT("fires"), FireSection) && FireSection && FireSection->IsValid())
	{
		const TSharedPtr<FJsonObject>& F = *FireSection;
		const TArray<TSharedPtr<FJsonValue>>* FireRgb = nullptr;
		if (F->TryGetArrayField(TEXT("colour"), FireRgb) && FireRgb && FireRgb->Num() >= 3)
		{
			Settings.Fire.Colour = FLinearColor((*FireRgb)[0]->AsNumber(), (*FireRgb)[1]->AsNumber(), (*FireRgb)[2]->AsNumber());
		}
		Settings.Fire.Candelas = BSLanterns::Number(F, TEXT("candelas"), Settings.Fire.Candelas);
		Settings.Fire.RadiusCm = BSLanterns::Number(F, TEXT("radius_cm"), Settings.Fire.RadiusCm);
		Settings.Fire.SourceRadiusCm = BSLanterns::Number(F, TEXT("source_radius_cm"), Settings.Fire.SourceRadiusCm);
		Settings.Fire.FadeFromM = BSLanterns::Number(F, TEXT("fade_from_m"), Settings.Fire.FadeFromM);
		Settings.Fire.DrawM = FMath::Max(BSLanterns::Number(F, TEXT("draw_m"), Settings.Fire.DrawM), Settings.Fire.FadeFromM + 1.f);
		Settings.Fire.IndirectIntensity = BSLanterns::Number(F, TEXT("indirect"), Settings.Fire.IndirectIntensity);
		Settings.Fire.Volumetric = FMath::Max(0.f, BSLanterns::Number(F, TEXT("volumetric"), Settings.Fire.Volumetric));
		bool bShadows = Settings.Fire.bShadows;
		if (F->TryGetBoolField(TEXT("shadows"), bShadows))
		{
			Settings.Fire.bShadows = bShadows;
		}
		LoadMeshes(F, TEXT("points_cm"), true);
	}
	// light-006: a variant of light.json's "variants" (bs.Light.Variant, as the light's subsystem reads it) may give the
	// lanterns and the fires numbers of their own, for side-by-side pictures in one build.
	Settings.VariantNote.Reset();
	if (const IConsoleVariable* VariantVar = IConsoleManager::Get().FindConsoleVariable(TEXT("bs.Light.Variant")))
	{
		const FString Name = VariantVar->GetString();
		const TSharedPtr<FJsonObject>* Variants = nullptr;
		const TSharedPtr<FJsonObject>* Variant = nullptr;
		if (!Name.IsEmpty() && Name != TEXT("none") && Root->TryGetObjectField(TEXT("variants"), Variants) && Variants
			&& (*Variants)->TryGetObjectField(Name, Variant) && Variant)
		{
			const TSharedPtr<FJsonObject>* V = nullptr;
			if ((*Variant)->TryGetObjectField(TEXT("lanterns"), V) && V)
			{
				Settings.Candelas = BSLanterns::Number(*V, TEXT("candelas"), Settings.Candelas);
				Settings.RadiusCm = BSLanterns::Number(*V, TEXT("radius_cm"), Settings.RadiusCm);
				Settings.DayShare = FMath::Clamp(BSLanterns::Number(*V, TEXT("day_share"), Settings.DayShare), 0.f, 1.f);
				Settings.IndirectIntensity = BSLanterns::Number(*V, TEXT("indirect"), Settings.IndirectIntensity);
			}
			if ((*Variant)->TryGetObjectField(TEXT("fires"), V) && V)
			{
				Settings.Fire.Candelas = BSLanterns::Number(*V, TEXT("candelas"), Settings.Fire.Candelas);
				Settings.Fire.RadiusCm = BSLanterns::Number(*V, TEXT("radius_cm"), Settings.Fire.RadiusCm);
				Settings.Fire.SourceRadiusCm = BSLanterns::Number(*V, TEXT("source_radius_cm"), Settings.Fire.SourceRadiusCm);
				Settings.Fire.IndirectIntensity = BSLanterns::Number(*V, TEXT("indirect"), Settings.Fire.IndirectIntensity);
			}
			Settings.VariantNote = FString::Printf(TEXT("; the variant %s"), *Name);
		}
	}
	if (Settings.Kinds.Num() == 0)
	{
		OutWhy = TEXT("light.json's \"lanterns\" names no mesh with its glass");
		return false;
	}
	return true;
}

bool UBSLanternSubsystem::IsNear(const FKind& Kind, const FVector& Where)
{
	if (Kind.Near.Num() == 0)
	{
		return true;
	}
	for (const FVector2D& Point : Kind.Near)
	{
		if (FVector2D::DistSquared(Point, FVector2D(Where.X, Where.Y)) < 1000.0 * 1000.0)
		{
			return true;
		}
	}
	return false;
}

bool UBSLanternSubsystem::LoadMeshes(const TSharedPtr<FJsonObject>& Section, const TCHAR* PointsField, bool bFire)
{
	const TSharedPtr<FJsonObject>* Meshes = nullptr;
	if (!Section->TryGetObjectField(TEXT("meshes"), Meshes) || !Meshes)
	{
		return false;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>> Entry : (*Meshes)->Values)
	{
		if (!Entry.Key.StartsWith(TEXT("/")))
		{
			continue;
		}
		FKind Kind;
		Kind.Mesh = FSoftObjectPath(Entry.Key);
		Kind.bFire = bFire;
		const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (Entry.Value->TryGetObject(Object) && Object)
		{
			(*Object)->TryGetArrayField(PointsField, Points);
			double Share = 1.0;
			if ((*Object)->TryGetNumberField(TEXT("share"), Share))
			{
				Kind.Share = FMath::Clamp(static_cast<float>(Share), 0.f, 4.f);
			}
			const TArray<TSharedPtr<FJsonValue>>* NearPoints = nullptr;
			if ((*Object)->TryGetArrayField(TEXT("near_cm"), NearPoints) && NearPoints)
			{
				for (const TSharedPtr<FJsonValue>& Each : *NearPoints)
				{
					const TArray<TSharedPtr<FJsonValue>>* XY = nullptr;
					if (Each->TryGetArray(XY) && XY && XY->Num() >= 2)
					{
						Kind.Near.Add(FVector2D((*XY)[0]->AsNumber(), (*XY)[1]->AsNumber()));
					}
				}
			}
			const TArray<TSharedPtr<FJsonValue>>* Places = nullptr;
			if ((*Object)->TryGetArrayField(TEXT("share_in"), Places) && Places)
			{
				for (const TSharedPtr<FJsonValue>& Each : *Places)
				{
					const TArray<TSharedPtr<FJsonValue>>* Place = nullptr;
					if (Each->TryGetArray(Place) && Place && Place->Num() >= 4)
					{
						Kind.ShareIn.Add(FVector4f(static_cast<float>((*Place)[0]->AsNumber()), static_cast<float>((*Place)[1]->AsNumber()),
							static_cast<float>(FMath::Max(0.0, (*Place)[2]->AsNumber())),
							static_cast<float>(FMath::Clamp((*Place)[3]->AsNumber(), 0.0, 8.0))));
					}
				}
			}
		}
		for (int32 Index = 0; Points && Index < Points->Num(); ++Index)
		{
			const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
			if ((*Points)[Index]->TryGetArray(P) && P && P->Num() >= 3)
			{
				Kind.Glass.Add(FVector((*P)[0]->AsNumber(), (*P)[1]->AsNumber(), (*P)[2]->AsNumber()));
			}
		}
		if (Kind.Glass.Num() > 0)
		{
			Settings.Kinds.Add(MoveTemp(Kind));
		}
	}
	return true;
}

void UBSLanternSubsystem::FindLanterns()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (!Holder)
	{
		FActorSpawnParameters Params;
		Params.Name = MakeUniqueObjectName(World, AActor::StaticClass(), TEXT("BSLanterns"));
		Params.ObjectFlags = RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (!Holder)
		{
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
		Root->SetMobility(EComponentMobility::Movable);
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	TArray<FVector> Points;
	TArray<bool> PointIsFire;
	TArray<int32> PointKind;
	for (FKind& Kind : Settings.Kinds)
	{
		Kind.Found = 0;
	}
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		UStaticMeshComponent* Component = *It;
		if (!IsValid(Component) || Component->GetWorld() != World || !Component->IsRegistered() || Component->GetOwner() == Holder)
		{
			continue;
		}
		const UStaticMesh* Mesh = Component->GetStaticMesh();
		if (!Mesh || !Component->IsVisible())
		{
			continue;
		}
		const FSoftObjectPath Path(Mesh);
		// A mesh may be both a lantern and a fire (the smithy has lanterns at its door and the forge inside): every kind
		// of the mesh counts, not only the first (light-006: the forge's light was never made).
		for (int32 KindIndex = 0; KindIndex < Settings.Kinds.Num(); ++KindIndex)
		{
			FKind& Each = Settings.Kinds[KindIndex];
			if (Each.Mesh != Path)
			{
				continue;
			}
			FKind* Kind = &Each;
			if (const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(Component))
			{
				for (int32 Index = 0; Index < Instanced->GetInstanceCount(); ++Index)
				{
					FTransform Transform;
					if (Instanced->GetInstanceTransform(Index, Transform, true) && IsNear(*Kind, Transform.GetLocation()))
					{
						for (const FVector& Glass : Kind->Glass)
						{
							Points.Add(Transform.TransformPosition(Glass));
							PointIsFire.Add(Kind->bFire);
							PointKind.Add(KindIndex);
						}
						++Kind->Found;
					}
				}
			}
			else if (IsNear(*Kind, Component->GetComponentLocation()))
			{
				const FTransform Transform = Component->GetComponentTransform();
				for (const FVector& Glass : Kind->Glass)
				{
					Points.Add(Transform.TransformPosition(Glass));
					PointIsFire.Add(Kind->bFire);
					PointKind.Add(KindIndex);
				}
				++Kind->Found;
			}
		}
	}
	// As many lights as glass: the ones there are moved, new ones made, the rest let go.
	while (Lights.Num() > Points.Num())
	{
		if (UPointLightComponent* Gone = Lights.Pop())
		{
			Gone->DestroyComponent();
		}
	}
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		if (Index >= Lights.Num())
		{
			UPointLightComponent* Light = NewObject<UPointLightComponent>(Holder);
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetupAttachment(Holder->GetRootComponent());
			Light->bUseInverseSquaredFalloff = true;
			Light->IntensityUnits = ELightUnits::Candelas;
			Light->SetCastShadows(false);
			Light->bAffectTranslucentLighting = false;
			Light->SetVolumetricScatteringIntensity(0.f);
			Light->RegisterComponent();
			Lights.Add(Light);
		}
		UPointLightComponent* Light = Lights[Index];
		const bool bFire = PointIsFire[Index];
		Light->SetWorldLocation(Points[Index]);
		Light->SetLightColor(bFire ? Settings.Fire.Colour : Settings.Colour);
		Light->SetAttenuationRadius(bFire ? Settings.Fire.RadiusCm : Settings.RadiusCm);
		Light->SetSourceRadius(bFire ? Settings.Fire.SourceRadiusCm : Settings.SourceRadiusCm);
		// A lantern with falloff_exponent lights an even pool, without the hot spot that the square of the distance gives
		// a banner or wall by its glass (light-look-001). A fire keeps the square of the distance.
		const float Falloff = bFire ? 0.f : Settings.FalloffExponent;
		const bool bInverseSquared = Falloff <= 0.f;
		if (Light->bUseInverseSquaredFalloff != bInverseSquared)
		{
			Light->bUseInverseSquaredFalloff = bInverseSquared;
			Light->IntensityUnits = bInverseSquared ? ELightUnits::Candelas : ELightUnits::Unitless;
			Light->MarkRenderStateDirty();
		}
		if (!bInverseSquared)
		{
			Light->SetLightFalloffExponent(Falloff);
		}
		Light->SetIndirectLightingIntensity(bFire ? Settings.Fire.IndirectIntensity : Settings.IndirectIntensity);
		Light->SetVolumetricScatteringIntensity(bFire ? Settings.Fire.Volumetric : Settings.Volumetric);
		Light->SetCastShadows(bFire && Settings.Fire.bShadows);
		Light->MaxDrawDistance = (bFire ? Settings.Fire.DrawM : Settings.DrawM) * 100.f;
		Light->MaxDistanceFadeRange = ((bFire ? Settings.Fire.DrawM : Settings.DrawM) - (bFire ? Settings.Fire.FadeFromM : Settings.FadeFromM)) * 100.f;
	}
	LightShare.SetNum(Points.Num());
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		const int32 KindIndex = PointKind.IsValidIndex(Index) ? PointKind[Index] : INDEX_NONE;
		float Share = 1.f;
		if (Settings.Kinds.IsValidIndex(KindIndex))
		{
			const FKind& Kind = Settings.Kinds[KindIndex];
			Share = Kind.Share;
			for (const FVector4f& Place : Kind.ShareIn)
			{
				if (FVector2D::DistSquared(FVector2D(Points[Index]), FVector2D(Place.X, Place.Y)) <= FMath::Square(Place.Z))
				{
					Share = Place.W;
					break;
				}
			}
		}
		LightShare[Index] = Share;
	}
	LightIsFire = MoveTemp(PointIsFire);
	LightKind = MoveTemp(PointKind);
}

bool UBSLanternSubsystem::IsOffAtThisQuality(FString& OutWhy) const
{
	if (Settings.OffVariable && Settings.OffLevels.Contains(Settings.OffVariable->GetInt()))
	{
		OutWhy = FString::Printf(TEXT("off at this quality level (%s %d): the glass glows, nothing more"), *IConsoleManager::Get().FindConsoleObjectName(Settings.OffVariable), Settings.OffVariable->GetInt());
		return true;
	}
	return false;
}

void UBSLanternSubsystem::Apply()
{
	SunDegrees = 90.f;
	if (const UDirectionalLightComponent* Light = Sun.Get())
	{
		// The light travels down along the component's forward vector: its pitch is minus the sun's height.
		SunDegrees = -FRotator::NormalizeAxis(Light->GetComponentRotation().Pitch);
	}
	// The night's strength below on_below_degrees; above it the day's share (light-008), gone by day_off_degrees.
	const float Night = 1.f - FMath::SmoothStep(Settings.FullBelowDegrees, Settings.OnBelowDegrees, SunDegrees);
	const float Day = Settings.DayShare * (1.f - FMath::SmoothStep(Settings.DayOffDegrees - 10.f, Settings.DayOffDegrees, SunDegrees));
	Strength = FMath::Max(Night, Day);
	OffWhy.Reset();
	if (Strength <= 0.f)
	{
		OffWhy = Settings.DayShare > 0.f
			? FString::Printf(TEXT("off by day (the sun stands %.1f degrees up; their day's share is gone by %.1f)"), SunDegrees, Settings.DayOffDegrees)
			: FString::Printf(TEXT("off by day (the sun stands %.1f degrees up; they come on below %.1f)"), SunDegrees, Settings.OnBelowDegrees);
	}
	FString Quality;
	if (IsOffAtThisQuality(Quality))
	{
		OffWhy = Quality;
	}
	const bool bOn = OffWhy.IsEmpty();
	for (int32 Index = 0; Index < Lights.Num(); ++Index)
	{
		UPointLightComponent* Light = Lights[Index];
		if (!Light)
		{
			continue;
		}
		if (LightIsFire.IsValidIndex(Index) && LightIsFire[Index])
		{
			// A fire burns by day and by night, and at every quality level.
			Light->SetIntensity(Settings.Fire.Candelas);
			Light->SetVisibility(true);
			continue;
		}
		const int32 Kind = LightKind.IsValidIndex(Index) ? LightKind[Index] : INDEX_NONE;
		const float Share = LightShare.IsValidIndex(Index) ? LightShare[Index]
			: (Settings.Kinds.IsValidIndex(Kind) ? Settings.Kinds[Kind].Share : 1.f);
		Light->SetIntensity(Settings.Candelas * Strength * Share);
		Light->SetVisibility(bOn);
	}
}

void UBSLanternSubsystem::Reload()
{
	if (bGone || bNoView)
	{
		return;
	}
	FString Why;
	if (!Load(Why))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLanterns: %s: the lights stay as they were."), *Why);
		return;
	}
	bLoaded = true;
	Refresh();
}

void UBSLanternSubsystem::Refresh()
{
	if (!bLoaded || bGone)
	{
		return;
	}
	FindLanterns();
	Listen();
	Apply();
}

bool UBSLanternSubsystem::SetLook(const FString& Who, const FString& What, float Value, FString& OutWhy)
{
	const bool bFire = Who == TEXT("fire");
	if (!bFire && Who != TEXT("lantern"))
	{
		OutWhy = TEXT("who is fire or lantern");
		return false;
	}
	FLinearColor& Tint = bFire ? Settings.Fire.Colour : Settings.Colour;
	if (What == TEXT("candelas")) { (bFire ? Settings.Fire.Candelas : Settings.Candelas) = FMath::Max(0.f, Value); }
	else if (What == TEXT("radius")) { (bFire ? Settings.Fire.RadiusCm : Settings.RadiusCm) = FMath::Max(1.f, Value); }
	else if (What == TEXT("source")) { (bFire ? Settings.Fire.SourceRadiusCm : Settings.SourceRadiusCm) = FMath::Max(0.f, Value); }
	else if (What == TEXT("indirect")) { (bFire ? Settings.Fire.IndirectIntensity : Settings.IndirectIntensity) = FMath::Max(0.f, Value); }
	else if (What == TEXT("volumetric")) { (bFire ? Settings.Fire.Volumetric : Settings.Volumetric) = FMath::Max(0.f, Value); }
	else if (What == TEXT("shadows") && bFire) { Settings.Fire.bShadows = Value != 0.f; }
	else if (What == TEXT("day") && !bFire) { Settings.DayShare = FMath::Clamp(Value, 0.f, 1.f); }
	else if (What == TEXT("falloff") && !bFire) { Settings.FalloffExponent = FMath::Max(0.f, Value); }
	else if (What == TEXT("colour_r")) { Tint.R = Value; }
	else if (What == TEXT("colour_g")) { Tint.G = Value; }
	else if (What == TEXT("colour_b")) { Tint.B = Value; }
	else
	{
		OutWhy = TEXT("what is candelas, radius, source, indirect, volumetric, shadows (fire), day (lantern), falloff (lantern), colour_r, colour_g or colour_b");
		return false;
	}
	// Finding them again sets every light's look from these values, then the strength.
	FindLanterns();
	Apply();
	return true;
}

int32 UBSLanternSubsystem::NumShining() const
{
	// The lanterns' lights only (the tests by day ask for none); the fires have NumFiresShining.
	int32 Count = 0;
	for (int32 Index = 0; Index < Lights.Num(); ++Index)
	{
		const UPointLightComponent* Light = Lights[Index];
		const bool bFire = LightIsFire.IsValidIndex(Index) && LightIsFire[Index];
		Count += (!bFire && Light && Light->IsVisible() && Light->Intensity > 0.f) ? 1 : 0;
	}
	return Count;
}

int32 UBSLanternSubsystem::NumShiningOf(const FString& MeshName) const
{
	int32 Count = 0;
	for (int32 Index = 0; Index < Lights.Num(); ++Index)
	{
		const UPointLightComponent* Light = Lights[Index];
		const int32 Kind = LightKind.IsValidIndex(Index) ? LightKind[Index] : INDEX_NONE;
		if (Light && Light->IsVisible() && Light->Intensity > 0.f && Settings.Kinds.IsValidIndex(Kind)
			&& Settings.Kinds[Kind].Mesh.GetAssetName() == MeshName)
		{
			++Count;
		}
	}
	return Count;
}

int32 UBSLanternSubsystem::NumFires() const
{
	int32 Count = 0;
	for (const bool bFire : LightIsFire)
	{
		Count += bFire ? 1 : 0;
	}
	return Count;
}

int32 UBSLanternSubsystem::NumFiresShining() const
{
	int32 Count = 0;
	for (int32 Index = 0; Index < Lights.Num(); ++Index)
	{
		const UPointLightComponent* Light = Lights[Index];
		const bool bFire = LightIsFire.IsValidIndex(Index) && LightIsFire[Index];
		Count += (bFire && Light && Light->IsVisible() && Light->Intensity > 0.f) ? 1 : 0;
	}
	return Count;
}

void UBSLanternSubsystem::AskForLook()
{
	if (bLookAsked || bGone)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	bLookAsked = true;
	TWeakObjectPtr<UBSLanternSubsystem> Weak(this);
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Weak]()
	{
		if (UBSLanternSubsystem* Self = Weak.Get())
		{
			Self->bLookAsked = false;
			if (Self->bGone)
			{
				return;
			}
			const bool bWasOn = Self->NumShining() > 0;
			Self->Apply();
			// Coming on: what was set out since play began (a lamp lit by a quest) is found first.
			if (!bWasOn && Self->NumShining() > 0)
			{
				Self->Refresh();
			}
		}
	}));
}

void UBSLanternSubsystem::Listen()
{
	StopListening();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// light-look-001: the sky's sun is a component of the sky's own actor (BSSun).
	UDirectionalLightComponent* Found = BSSun::Find(World);
	Sun = Found;
	if (Found)
	{
		SunMovedHandle = Found->TransformUpdated.AddUObject(this, &UBSLanternSubsystem::OnSunMoved);
	}
	if (Settings.OffVariable)
	{
		VariableHandle = Settings.OffVariable->OnChangedDelegate().AddUObject(this, &UBSLanternSubsystem::OnVariableChanged);
	}
	ShownMeshHandle = FBSWorldSignals::ShownMeshChanged.AddUObject(this, &UBSLanternSubsystem::OnShownMeshChanged);
}

void UBSLanternSubsystem::StopListening()
{
	if (UDirectionalLightComponent* Light = Sun.Get())
	{
		Light->TransformUpdated.Remove(SunMovedHandle);
	}
	SunMovedHandle.Reset();
	if (Settings.OffVariable && VariableHandle.IsValid())
	{
		Settings.OffVariable->OnChangedDelegate().Remove(VariableHandle);
	}
	VariableHandle.Reset();
	if (ShownMeshHandle.IsValid())
	{
		FBSWorldSignals::ShownMeshChanged.Remove(ShownMeshHandle);
	}
	ShownMeshHandle.Reset();
}

void UBSLanternSubsystem::OnShownMeshChanged(UStaticMeshComponent* Component, const UStaticMesh* Was)
{
	// Another world's thing (an editor's, a second game's in the editor) is not ours.
	if (!Component || Component->GetWorld() != GetWorld() || bGone || !bLoaded)
	{
		return;
	}
	// Only a lantern's or a fire's mesh, coming or going, asks for a search of the zone (a quest's other things do not).
	if (!IsLanternMesh(Component->GetStaticMesh()) && !IsLanternMesh(Was))
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World || bFindAsked)
	{
		return;
	}
	// On the next frame: the quest may change more than one thing at once, and a lamp is found once.
	bFindAsked = true;
	TWeakObjectPtr<UBSLanternSubsystem> Weak(this);
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Weak]()
	{
		if (UBSLanternSubsystem* Self = Weak.Get())
		{
			Self->bFindAsked = false;
			Self->Refresh();
		}
	}));
}

void UBSLanternSubsystem::OnSunMoved(USceneComponent* Moved, EUpdateTransformFlags Flags, ETeleportType Teleport)
{
	AskForLook();
}

void UBSLanternSubsystem::OnVariableChanged(IConsoleVariable* Variable)
{
	AskForLook();
}

void UBSLanternSubsystem::LogState() const
{
	if (!bLoaded)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLanterns: none (light.json has no lanterns for this level)"));
		return;
	}
	FString ByMesh;
	for (const FKind& Kind : Settings.Kinds)
	{
		ByMesh += FString::Printf(TEXT("%s%s %d"), ByMesh.IsEmpty() ? TEXT("") : TEXT(", "), *Kind.Mesh.GetAssetName(), Kind.Found);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSLanterns: %d lights (%s); the sun stands %.1f degrees up; strength %.2f of %.1f cd (the day's share %.2f until %.0f degrees), %d lanterns shining%s%s; %d fires' lights, %d shining at %.0f cd%s%s"),
		Lights.Num(), *ByMesh, SunDegrees, Strength, Settings.Candelas, Settings.DayShare, Settings.DayOffDegrees, NumShining(), OffWhy.IsEmpty() ? TEXT("") : TEXT("; "), *OffWhy,
		NumFires(), NumFiresShining(), Settings.Fire.Candelas, Settings.Fire.bShadows ? TEXT(", with shadows") : TEXT(""), *Settings.VariantNote);
}
