#include "BSQuestObject.h"
#include "BSBeaconEye.h"
#include "BSWorldSignals.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "BSQuestData.h"
#include "BSText.h"
#include "BrokenSky.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

FBSQuestObjectLook FBSQuestObjectLook::For(FName ObjectId)
{
	FBSQuestObjectLook Look;
	const FString Id = ObjectId.ToString();
	const FLinearColor Wood(0.32f, 0.2f, 0.1f);
	if (Id == TEXT("ob_sky_shard"))
	{
		// A teal fragment half buried, 70 cm.
		Look.Shape = 2; Look.Scale = FVector(0.35, 0.35, 0.7); Look.Colour = FLinearColor(0.05f, 0.85f, 0.75f); Look.bTurns = true; Look.Lean = 18.f;
	}
	else if (Id == TEXT("ob_sweetgrass"))
	{
		// A tall pale tuft, 110 cm.
		Look.Shape = 2; Look.Scale = FVector(0.5, 0.5, 1.1); Look.Colour = FLinearColor(0.72f, 0.82f, 0.4f);
	}
	else if (Id == TEXT("ob_sixth_chair"))
	{
		// A seat 45 cm high with a back to 110 cm.
		Look.Shape = 0; Look.Scale = FVector(0.5, 0.5, 0.45); Look.Colour = Wood;
		Look.TopShape = 0; Look.TopScale = FVector(0.08, 0.5, 0.65); Look.TopHeight = 77.f; Look.TopOffset = FVector(-21.0, 0.0, 0.0); Look.TopColour = Wood; Look.SpentColour = Wood;
	}
	else if (Id == TEXT("ob_guild_ledger"))
	{
		// A reading stand 100 cm high with an open book on it.
		Look.Shape = 0; Look.Scale = FVector(0.45, 0.45, 1.0); Look.Colour = Wood;
		Look.TopShape = 0; Look.TopScale = FVector(0.45, 0.65, 0.08); Look.TopHeight = 105.f; Look.TopColour = FLinearColor(0.9f, 0.85f, 0.7f); Look.SpentColour = Look.TopColour;
	}
	else if (Id == TEXT("ob_paddock_gate"))
	{
		// A gate leaf 240 cm wide and 120 cm high.
		Look.Shape = 0; Look.Scale = FVector(0.12, 2.4, 1.2); Look.Colour = Wood;
	}
	else if (Id == TEXT("ob_ride_post"))
	{
		// A post 240 cm high with a blue pennant; gold once passed.
		Look.Shape = 1; Look.Scale = FVector(0.15, 0.15, 2.4); Look.Colour = Wood;
		Look.TopShape = 0; Look.TopScale = FVector(0.04, 0.6, 0.35); Look.TopHeight = 215.f; Look.TopOffset = FVector(0.0, 34.0, 0.0); Look.TopColour = FLinearColor(0.15f, 0.4f, 0.9f);
		Look.SpentColour = FLinearColor(0.95f, 0.75f, 0.15f);
	}
	else if (Id == TEXT("ob_spyglass"))
	{
		// A tripod's height, 140 cm, with a brass tube on top.
		Look.Shape = 1; Look.Scale = FVector(0.1, 0.1, 1.4); Look.Colour = Wood;
		Look.TopShape = 1; Look.TopScale = FVector(0.14, 0.14, 0.7); Look.TopHeight = 145.f; Look.TopColour = FLinearColor(0.8f, 0.6f, 0.2f); Look.SpentColour = Look.TopColour;
	}
	else if (Id == TEXT("ob_beacon_brazier"))
	{
		// An iron bowl 100 cm across on the tower's top; the fire a warm ball once lit.
		Look.Shape = 1; Look.Scale = FVector(1.0, 1.0, 0.6); Look.Colour = FLinearColor(0.06f, 0.06f, 0.07f);
		Look.TopShape = 3; Look.TopScale = FVector(0.7); Look.TopHeight = 80.f; Look.TopColour = FLinearColor(0.12f, 0.12f, 0.13f); Look.SpentColour = FLinearColor(1.f, 0.55f, 0.1f);
	}
	else if (Id == TEXT("ob_skysteps_lamp"))
	{
		// A stone post 220 cm high with its lamp on top; warm once lit.
		Look.Shape = 1; Look.Scale = FVector(0.25, 0.25, 2.2); Look.Colour = FLinearColor(0.45f, 0.45f, 0.42f);
		Look.TopShape = 3; Look.TopScale = FVector(0.45); Look.TopHeight = 240.f; Look.TopColour = FLinearColor(0.25f, 0.25f, 0.25f); Look.SpentColour = FLinearColor(1.f, 0.8f, 0.3f);
	}
	else if (Id.StartsWith(TEXT("cr_")))
	{
		// A lamb: a white body 60 cm long, its head in front.
		Look.Shape = 3; Look.Scale = FVector(0.6, 0.35, 0.4); Look.Colour = FLinearColor(0.92f, 0.9f, 0.85f);
		Look.TopShape = 3; Look.TopScale = FVector(0.22); Look.TopHeight = 48.f; Look.TopOffset = FVector(30.0, 0.0, 0.0); Look.TopColour = Look.Colour; Look.SpentColour = Look.Colour;
	}
	return Look;
}

float FBSQuestObjectLook::Height() const
{
	const float BodyTop = static_cast<float>(Scale.Z) * 100.f;
	return TopShape >= 0 ? FMath::Max(BodyTop, TopHeight + static_cast<float>(TopScale.Z) * 50.f) : BodyTop;
}

ABSQuestObject::ABSQuestObject()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Plain(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	ShapeMeshes[0] = Cube.Object;
	ShapeMeshes[1] = Cylinder.Object;
	ShapeMeshes[2] = Cone.Object;
	ShapeMeshes[3] = Sphere.Object;
	ShapeMaterial = Plain.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Unlit(TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial"));
	FireMaterial = Unlit.Object;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	Top = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Top"));
	Top->SetupAttachment(Root);
	for (UStaticMeshComponent* Piece : { Body.Get(), Top.Get() })
	{
		// It blocks nobody and nothing: the hero walks through a chair until it has a mesh worth walking round.
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetCanEverAffectNavigation(false);
		Piece->SetMobility(EComponentMobility::Movable);
	}
}

void ABSQuestObject::Paint(UStaticMeshComponent* Piece, const FLinearColor& Colour)
{
	if (bOwnMesh || !Piece->GetStaticMesh())
	{
		return;
	}
	UMaterialInstanceDynamic* Dye = Cast<UMaterialInstanceDynamic>(Piece->GetMaterial(0));
	if (!Dye)
	{
		Dye = ShapeMaterial ? UMaterialInstanceDynamic::Create(ShapeMaterial, this) : nullptr;
		if (!Dye)
		{
			return;
		}
		Paints.Add(Dye);
		Piece->SetMaterial(0, Dye);
	}
	Dye->SetVectorParameterValue(TEXT("Color"), Colour);
}

void ABSQuestObject::Setup(FName InObjectId, int32 InThingIndex, const FString& InName, const FBSQuestObjectLook& InLook, UStaticMesh* OwnMesh, float OwnScale, float OwnYaw)
{
	ObjectId = InObjectId;
	ThingIndex = InThingIndex;
	ShownName = InName;
	Look = InLook;
	static const FName QuestTag(TEXT("QuestObject"));
	Tags.AddUnique(QuestTag);
	Tags.AddUnique(InObjectId);

	if (OwnMesh)
	{
		bOwnMesh = true;
		OwnMeshShown = OwnMesh;
		Body->SetStaticMesh(OwnMesh);
		Body->SetRelativeScale3D(FVector(OwnScale));
		Body->SetRelativeRotation(FRotator(0.f, OwnYaw, 0.f));
		Top->SetVisibility(false);
		PlateHeight = static_cast<float>(OwnMesh->GetBounds().BoxExtent.Z * 2.0 * OwnScale) + 30.f;
		return;
	}
	Body->SetStaticMesh(ShapeMeshes[FMath::Clamp(Look.Shape, 0, 3)]);
	Body->SetRelativeScale3D(Look.Scale);
	Body->SetRelativeLocation(FVector(0.0, 0.0, Look.Scale.Z * 50.0));
	Body->SetRelativeRotation(FRotator(Look.Lean, 0.f, 0.f));
	Paint(Body, Look.Colour);
	if (Look.TopShape >= 0)
	{
		Top->SetStaticMesh(ShapeMeshes[FMath::Clamp(Look.TopShape, 0, 3)]);
		Top->SetRelativeScale3D(Look.TopScale);
		Top->SetRelativeLocation(Look.TopOffset + FVector(0.0, 0.0, Look.TopHeight));
		Paint(Top, Look.TopColour);
	}
	else
	{
		Top->SetVisibility(false);
	}
	PlateHeight = Look.Height() + 30.f;
}

void ABSQuestObject::EndPlay(const EEndPlayReason::Type Reason)
{
	if (AActor* Other = Companion.Get())
	{
		Other->Destroy();
	}
	Companion = nullptr;
	Super::EndPlay(Reason);
}

void ABSQuestObject::SetupNamed(FName InObjectId, int32 InThingIndex, const FString& InName, float InPlateHeight)
{
	ObjectId = InObjectId;
	ThingIndex = InThingIndex;
	ShownName = InName;
	static const FName QuestTag(TEXT("QuestObject"));
	Tags.AddUnique(QuestTag);
	Tags.AddUnique(InObjectId);
	bOwnMesh = true;
	Body->SetVisibility(false);
	Top->SetVisibility(false);
	PlateHeight = InPlateHeight;
}

void ABSQuestObject::SetupMark(FName InObjectId, int32 InThingIndex, const FString& InName, UStaticMesh* Pole, UStaticMesh* Banner, const FVector& BannerOffset, float Scale)
{
	if (!Pole)
	{
		// The kit's pole is not there: a plain post with a blue pennant, as a lap post without its mesh.
		FBSQuestObjectLook Plain = FBSQuestObjectLook::For(FName(TEXT("ob_ride_post")));
		Plain.Scale *= FVector(Scale);
		Plain.TopScale *= FVector(Scale);
		Plain.TopHeight *= Scale;
		Plain.TopOffset *= Scale;
		Plain.SpentColour = Plain.TopColour;
		Setup(InObjectId, InThingIndex, InName, Plain, nullptr, 1.f, 0.f);
		return;
	}
	Setup(InObjectId, InThingIndex, InName, FBSQuestObjectLook(), Pole, Scale, 0.f);
	if (Banner)
	{
		Top->SetStaticMesh(Banner);
		Top->SetRelativeScale3D(FVector(Scale));
		Top->SetRelativeLocation(BannerOffset * Scale);
		Top->SetVisibility(true);
		PlateHeight = FMath::Max(PlateHeight, static_cast<float>(BannerOffset.Z) * Scale + 60.f);
	}
}

bool ABSQuestObject::GetBodyBox(FBox& Out) const
{
	Out = FBox(ForceInit);
	for (const UStaticMeshComponent* Piece : { Body.Get(), Top.Get() })
	{
		if (Piece && Piece->IsVisible() && Piece->GetStaticMesh())
		{
			Out += Piece->Bounds.GetBox();
		}
	}
	return Out.IsValid != 0;
}

FVector ABSQuestObject::GetNamePoint() const
{
	FVector At = GetActorLocation();
	FBox Box(ForceInit);
	// A stand-in that turns keeps its name over its axis: the middle of its box would circle with it.
	if (!TurnsAsStandIn() && GetBodyBox(Box))
	{
		// Over the middle of its body, and the same way over its top whatever its mesh's pivot is (a mesh whose pivot
		// is not at its foot had its name higher or lower than the others).
		const FVector Middle = Box.GetCenter();
		return FVector(Middle.X, Middle.Y, Box.Max.Z + NameOverTop);
	}
	return At + FVector(0.0, 0.0, PlateHeight);
}

const UStaticMesh* ABSQuestObject::GetShownMesh() const
{
	return Body ? Body->GetStaticMesh() : nullptr;
}

FTransform ABSQuestObject::GetBodyPlace() const
{
	const FQuat Turn = (Body && bOwnMesh && Body->GetStaticMesh()) ? Body->GetComponentQuat() : GetActorQuat();
	return FTransform(Turn, GetActorLocation());
}

void ABSQuestObject::SetOwnEffect(const FSoftObjectPath& Effect)
{
	if (Effect.IsNull() || OwnEffect || IsNetMode(NM_DedicatedServer))
	{
		return;
	}
	UNiagaraSystem* System = TSoftObjectPtr<UNiagaraSystem>(Effect).LoadSynchronous();
	OwnEffect = System ? UNiagaraFunctionLibrary::SpawnSystemAttached(System, GetRootComponent(), NAME_None, FVector::ZeroVector, FRotator::ZeroRotator,
		EAttachLocation::KeepRelativeOffset, false) : nullptr;
	if (OwnEffect)
	{
		OwnEffect->SetVariableFloat(FName(TEXT("User.Alpha")), 1.f);
		OwnEffect->SetVariableFloat(FName(TEXT("User.Strength")), 1.f);
	}
	else
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Quests: the effect %s of %s could not be made: it shows none"), *Effect.ToString(), *GetName());
	}
}

void ABSQuestObject::SetSpentMesh(UStaticMesh* InSpentMesh)
{
	OwnMeshSpent = bOwnMesh ? InSpentMesh : nullptr;
	if (OwnMeshSpent && bSpent)
	{
		const UStaticMesh* Was = Body->GetStaticMesh();
		if (Body->SetStaticMesh(OwnMeshSpent))
		{
			FBSWorldSignals::ShownMeshChanged.Broadcast(Body, Was);
		}
	}
}

void ABSQuestObject::SetState(bool bInUsable, bool bInSpent)
{
	if (bSpent != bInSpent)
	{
		bSpent = bInSpent;
		// Its own mesh: the art's lit or passed form while spent (the stand-in's top is hidden on an own mesh, so a tint shows nothing).
		if (bOwnMesh && OwnMeshSpent && OwnMeshShown)
		{
			// light-006: the lanterns' lights look again, so a lamp lit by a quest shines at once (Core/BSWorldSignals.h);
			// said only when the mesh did change.
			const UStaticMesh* Was = Body->GetStaticMesh();
			if (Body->SetStaticMesh(bSpent ? OwnMeshSpent.Get() : OwnMeshShown.Get()))
			{
				FBSWorldSignals::ShownMeshChanged.Broadcast(Body, Was);
			}
		}
		if (Look.TopShape >= 0)
		{
			Paint(Top, bSpent ? Look.SpentColour : Look.TopColour);
		}
		else
		{
			Paint(Body, bSpent ? Look.SpentColour : Look.Colour);
		}
	}
	if (bUsable != bInUsable)
	{
		bUsable = bInUsable;
		SetActorTickEnabled((bFire && !FireLook.bEye) || (bUsable && Look.bTurns && !bOwnMesh));
	}
}

UStaticMeshComponent* ABSQuestObject::MakeFirePiece(const TCHAR* Name, int32 Shape, const FLinearColor& Colour)
{
	UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this, Name);
	Piece->SetStaticMesh(ShapeMeshes[FMath::Clamp(Shape, 0, 3)]);
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Piece->SetCanEverAffectNavigation(false);
	Piece->SetCastShadow(false);
	Piece->SetMobility(EComponentMobility::Movable);
	Piece->SetupAttachment(Root);
	Piece->RegisterComponent();
	if (UMaterialInstanceDynamic* Dye = FireMaterial ? UMaterialInstanceDynamic::Create(FireMaterial, this) : nullptr)
	{
		Dye->SetVectorParameterValue(TEXT("Color"), Colour);
		Paints.Add(Dye);
		Piece->SetMaterial(0, Dye);
	}
	return Piece;
}

void ABSQuestObject::SetFire(const FBSQuestFire& Fire, bool bOn)
{
	const bool bFirst = !bFireKnown;
	bFireKnown = true;
	if (Fire.bEye)
	{
		// The watching eye (fx-003): made the first time, shut over a dark thing; it wakes when the thing is lit while
		// it is there to be seen, and is simply awake when made over a thing already lit. It moves itself. A dedicated
		// server has no screen: it keeps the state (bFire) and makes no eye.
		FireLook = Fire;
		if (GetNetMode() == NM_DedicatedServer)
		{
			bFire = bOn;
			SetActorTickEnabled(bUsable && Look.bTurns && !bOwnMesh);
			return;
		}
		if (!Eye)
		{
			Eye = NewObject<UBSBeaconEyeComponent>(this, TEXT("BeaconEye"));
			Eye->SetupAttachment(Root);
			Eye->RegisterComponent();
			Eye->Build(Fire, PlateHeight - 30.f - 20.f);
		}
		if (bOn == bFire && !bFirst)
		{
			return;
		}
		bFire = bOn;
		Eye->SetAwake(bOn, bOn && !bFirst);
		SetActorTickEnabled(bUsable && Look.bTurns && !bOwnMesh);
		return;
	}
	if (bOn == bFire)
	{
		return;
	}
	bFire = bOn;
	FireLook = Fire;
	if (bOn && !Flame)
	{
		const FLinearColor Hot = Fire.Colour * Fire.Brightness;
		// The heart whiter and brighter than the flame round it; the beam paler, so that the fire stays the brightest thing.
		const FLinearColor White = FMath::Lerp(Fire.Colour, FLinearColor(1.f, 0.9f, 0.6f), 0.7f) * (Fire.Brightness * 1.6f);
		const FLinearColor Pale = FMath::Lerp(Fire.Colour, FLinearColor(1.f, 0.85f, 0.55f), 0.6f) * (Fire.Brightness * 0.45f);
		Flame = MakeFirePiece(TEXT("Flame"), 2, Hot);
		Heart = MakeFirePiece(TEXT("Heart"), 3, White);
		if (Fire.BeamHeight > 0.f)
		{
			Beam = MakeFirePiece(TEXT("Beam"), 1, Pale);
		}
		if (Fire.LightCandelas > 0.f)
		{
			// A small, steady light right at the fire (FBSQuestFire says why): held to the greatest reach and strength
			// whatever the row asks for; shadows, so that the walls round the bowl keep it in; nothing for the bounced
			// light, so that nothing of it is carried further; not drawn from where nobody sees what it lights.
			Glow = NewObject<UPointLightComponent>(this, TEXT("Glow"));
			Glow->SetMobility(EComponentMobility::Movable);
			Glow->SetupAttachment(Root);
			Glow->bUseInverseSquaredFalloff = true;
			Glow->IntensityUnits = ELightUnits::Candelas;
			Glow->SetLightColor(Fire.Colour);
			Glow->SetAttenuationRadius(FMath::Clamp(Fire.LightRadius, FBSQuestFire::MinLightRadius, FBSQuestFire::MaxLightRadius));
			Glow->SetSourceRadius(30.f);
			Glow->SetCastShadows(true);
			Glow->SetIndirectLightingIntensity(0.f);
			Glow->SetVolumetricScatteringIntensity(0.f);
			Glow->MaxDrawDistance = FBSQuestFire::LightDrawDistance;
			Glow->MaxDistanceFadeRange = FBSQuestFire::LightDrawDistance * 0.25f;
			Glow->SetIntensity(0.f);
			Glow->RegisterComponent();
		}
	}
	for (USceneComponent* Piece : { static_cast<USceneComponent*>(Flame.Get()), static_cast<USceneComponent*>(Heart.Get()), static_cast<USceneComponent*>(Beam.Get()), static_cast<USceneComponent*>(Glow.Get()) })
	{
		if (Piece)
		{
			Piece->SetVisibility(bOn);
		}
	}
	// Made in the level already lit: it burns. Seen dark first: it catches now.
	FireAge = (bOn && bFirst) ? Fire.CatchSeconds : 0.f;
	FireWait = 0.f;
	bFireStill = false;
	bBeamStood = false;
	if (bOn)
	{
		// The light stands where it stands: placed once, not every frame.
		if (Glow)
		{
			Glow->SetRelativeLocation(FVector(0.f, 0.f, PlateHeight - 50.f + FireLook.FlameHeight * 0.6f));
		}
		PlaceFire();
	}
	SetActorTickEnabled(bFire || (bUsable && Look.bTurns && !bOwnMesh));
}

bool ABSQuestObject::IsFireShown(FString& OutWhat) const
{
	if (FireLook.bEye)
	{
		// The eye: awake and whole when lit; shut, dark and with no light while the thing is dark.
		if (GetNetMode() == NM_DedicatedServer)
		{
			OutWhat = bFire ? TEXT("lit (a dedicated server draws no eye)") : TEXT("dark (a dedicated server draws no eye)");
			return bFire;
		}
		if (!Eye)
		{
			OutWhat = TEXT("no eye was made on it");
			return false;
		}
		return Eye->IsShown(OutWhat);
	}
	// Each piece the fire needs: made, in the world, shown, with a mesh and a size (a light: with its strength).
	TArray<FString> Missing;
	TArray<FString> Shown;
	auto Check = [&Missing, &Shown](const TCHAR* Name, const UStaticMeshComponent* Piece, bool bNeeded)
	{
		if (!bNeeded)
		{
			return;
		}
		const bool bThere = Piece && Piece->IsRegistered() && Piece->IsVisible() && Piece->GetStaticMesh() && Piece->GetComponentScale().GetMin() > 0.001;
		(bThere ? Shown : Missing).Add(bThere ? FString::Printf(TEXT("%s %.0f cm high"), Name, Piece->Bounds.BoxExtent.Z * 2.0) : FString(Name));
	};
	Check(TEXT("flame"), Flame.Get(), true);
	Check(TEXT("heart"), Heart.Get(), true);
	Check(TEXT("beam"), Beam.Get(), FireLook.BeamHeight > 0.f);
	if (FireLook.LightCandelas > 0.f)
	{
		// A light counts only as the small one: with a strength, and within the greatest strength and reach a fire may
		// have. Its numbers go into the words, so a test's log shows them.
		const bool bThere = Glow && Glow->IsRegistered() && Glow->IsVisible() && Glow->Intensity > 0.f;
		const bool bSmall = bThere && Glow->Intensity <= FBSQuestFire::MaxLightCandelas + 0.01f && Glow->AttenuationRadius <= FBSQuestFire::MaxLightRadius + 0.01f
			&& Glow->IntensityUnits == ELightUnits::Candelas;
		(bSmall ? Shown : Missing).Add(bThere ? FString::Printf(TEXT("light %.0f cd reaching %.1f m%s"), Glow->Intensity, Glow->AttenuationRadius / 100.f, bSmall ? TEXT("") : TEXT(" (too strong or reaching too far)"))
			: FString(TEXT("light")));
	}
	if (!bFire && !Flame)
	{
		OutWhat = TEXT("no fire was ever made on it");
		return false;
	}
	OutWhat = FString::Printf(TEXT("shown: %s; not shown: %s"), Shown.Num() ? *FString::Join(Shown, TEXT(", ")) : TEXT("nothing"), Missing.Num() ? *FString::Join(Missing, TEXT(", ")) : TEXT("nothing"));
	// Lit: every piece is shown. Dark: none is.
	return bFire ? Missing.Num() == 0 : Shown.Num() > 0;
}

void ABSQuestObject::PlaceFire(bool bStill)
{
	if (!Flame || !Heart)
	{
		return;
	}
	// How far it has caught: up to the flare in the first quarter of the time, then down to its size; the beam stands up over the whole of it.
	const float Share = FMath::Clamp(FireAge / FMath::Max(FireLook.CatchSeconds, 0.1f), 0.f, 1.f);
	const float Size = Share < 0.25f ? FMath::InterpEaseOut(0.05f, FireLook.FlareScale, Share / 0.25f, 2.f) : FMath::InterpEaseInOut(FireLook.FlareScale, 1.f, (Share - 0.25f) / 0.75f, 2.f);
	// A fire is never still: three slow waves that never fall into step (far off it is, at its size).
	const float Flick = bStill ? 1.f : 1.f + 0.07f * FMath::Sin(FireAge * 11.3f) + 0.05f * FMath::Sin(FireAge * 23.7f + 1.3f) + 0.03f * FMath::Sin(FireAge * 37.1f + 2.1f);
	const float Sway = bStill ? 1.f : 1.f + 0.05f * FMath::Sin(FireAge * 7.9f + 0.7f);
	// The thing's top (its name stands 30 cm over it), a little down into the bowl.
	const float Foot = PlateHeight - 30.f - 20.f;
	const float Wide = FireLook.FlameWidth * Size * Sway;
	const float High = FireLook.FlameHeight * Size * Flick;
	Flame->SetRelativeScale3D(FVector(Wide, Wide, High) / 100.f);
	Flame->SetRelativeLocation(FVector(0.f, 0.f, Foot + High * 0.5f));
	const float Ball = FireLook.FlameWidth * 0.8f * Size * (2.f - Flick);
	Heart->SetRelativeScale3D(FVector(Ball) / 100.f);
	Heart->SetRelativeLocation(FVector(0.f, 0.f, Foot + Ball * 0.35f));
	// The beam stands up while it catches and then stands as it is: it is not moved again.
	if (Beam && (Share < 1.f || !bBeamStood))
	{
		bBeamStood = Share >= 1.f;
		const float Tall = FMath::Max(FireLook.BeamHeight * FMath::InterpEaseOut(0.f, 1.f, Share, 2.f), 1.f);
		Beam->SetRelativeScale3D(FVector(FireLook.BeamWidth, FireLook.BeamWidth, Tall) / 100.f);
		Beam->SetRelativeLocation(FVector(0.f, 0.f, Foot + FireLook.FlameHeight * 0.5f + Tall * 0.5f));
	}
	if (Glow)
	{
		// Steady: the flame flickers, its light does not (a light that flickers is seen on everything it reaches). It
		// swells once with the flare while the fire catches, and never past the greatest strength.
		Glow->SetIntensity(FMath::Clamp(FireLook.LightCandelas * Size, 0.f, FBSQuestFire::MaxLightCandelas));
	}
}

void ABSQuestObject::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bFire && !FireLook.bEye)
	{
		FireAge += DeltaSeconds;
		const bool bCatching = FireAge < FireLook.CatchSeconds + DeltaSeconds;
		// How near a player is: near, it flickers every frame; further off ten times a second; far off it stands still.
		const UWorld* World = GetWorld();
		const APlayerController* Viewer = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Watcher = Viewer ? Viewer->GetPawn() : nullptr;
		const double Away = Watcher ? FVector::Dist(Watcher->GetActorLocation(), GetActorLocation()) : 0.0;
		FireWait -= DeltaSeconds;
		if (bCatching || Away < FireLook.FlickerNear)
		{
			bFireStill = false;
			PlaceFire();
		}
		else if (Away < FireLook.StillBeyond)
		{
			bFireStill = false;
			if (FireWait <= 0.f)
			{
				FireWait = 0.1f;
				PlaceFire();
			}
		}
		else if (!bFireStill)
		{
			bFireStill = true;
			PlaceFire(true);
		}
	}
	// A slow turn catches the eye while a quest wants the thing.
	if (bUsable && Look.bTurns && !bOwnMesh)
	{
		Body->AddLocalRotation(FRotator(0.f, 50.f * DeltaSeconds, 0.f));
	}
}

bool ABSQuestObject::GetNameplateInfo(FBSNameplateInfo& Out) const
{
	// A name only while a quest wants it: otherwise it is part of the scenery.
	if (!bUsable || ShownName.IsEmpty())
	{
		return false;
	}
	Out.Name = FBSQuestData::ShownName(DataName, ShownName);
	Out.Level = 0;
	Out.Relation = EBSUnitRelation::Neutral;
	Out.WorldLocation = GetNamePoint();
	Out.OwnModel = ModelUnder;
	Out.VisibleDistance = NeedMarker.IsNone() ? NameVisibleDistance : FMath::Max(NameVisibleDistance, MarkerVisibleDistance);
	Out.Marker = NeedMarker;
	Out.BodyOf = BodyUnder;
	FBox Box;
	Out.AboveTop = GetBodyBox(Box) ? static_cast<float>(FMath::Max(Out.WorldLocation.Z - Box.Max.Z, 0.0)) : NamedAbove;
	return true;
}

float ABSQuestObject::GetNameplateReach() const
{
	if (!bUsable || ShownName.IsEmpty())
	{
		return 0.f;
	}
	return NeedMarker.IsNone() ? NameVisibleDistance : FMath::Max(NameVisibleDistance, MarkerVisibleDistance);
}

void ABSQuestObject::SetNeed(bool bGlow, FName Marker, const FSoftObjectPath& Effect)
{
	NeedMarker = Marker;
	if (bGlow == bNeedGlow)
	{
		return;
	}
	if (bGlow)
	{
		if (!NeedEffect)
		{
			// (The judge's read of 2 Dec 2026: the glow was recorded as on before it was made; one that could not be
			// made stayed off for the rest of the step. Now it is on only when it burns, and it is asked for again,
			// three times at most, the next times the quests look at this thing.)
			if (NeedTries >= 3)
			{
				return;
			}
			++NeedTries;
			if (UNiagaraSystem* System = TSoftObjectPtr<UNiagaraSystem>(Effect).LoadSynchronous())
			{
				NeedEffect = UNiagaraFunctionLibrary::SpawnSystemAttached(System, GetRootComponent(), NAME_None, FVector::ZeroVector, FRotator::ZeroRotator,
					EAttachLocation::KeepRelativeOffset, false);
			}
			if (!NeedEffect)
			{
				if (NeedTries == 3)
				{
					UE_LOG(LogBrokenSky, Warning, TEXT("Quests: the glow of a thing a quest wants (%s) could not be made on %s: it shows none"), *Effect.ToString(), *GetName());
				}
				return;
			}
		}
		else
		{
			NeedEffect->Activate(true);
		}
	}
	else if (NeedEffect)
	{
		// Let its sparks fade: the quest has what it wanted.
		NeedEffect->Deactivate();
	}
	bNeedGlow = bGlow;
}
