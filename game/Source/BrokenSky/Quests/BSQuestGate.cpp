#include "BSQuestGate.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ABSQuestGate::ABSQuestGate()
{
	PrimaryActorTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Shape(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Unlit(TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial"));
	Cylinder = Shape.Object;
	LightMaterial = Unlit.Object;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

UStaticMeshComponent* ABSQuestGate::MakePiece(const TCHAR* Name, UStaticMesh* Mesh, UMaterialInstanceDynamic* Dye)
{
	UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this, Name);
	Piece->SetStaticMesh(Mesh);
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Piece->SetCanEverAffectNavigation(false);
	Piece->SetCastShadow(false);
	Piece->SetMobility(EComponentMobility::Movable);
	if (Dye)
	{
		Piece->SetMaterial(0, Dye);
	}
	return Piece;
}

void ABSQuestGate::Setup(const FBSQuestGateLook& InLook, bool bInRing)
{
	Look = InLook;
	bRing = bInRing;
	ArchDye = LightMaterial ? UMaterialInstanceDynamic::Create(LightMaterial, this) : nullptr;
	BeamDye = LightMaterial ? UMaterialInstanceDynamic::Create(LightMaterial, this) : nullptr;

	// The arch stands in the plane across the way (the actor's own X is the way): a half ellipse from foot to foot, or
	// a whole one in the air. It hangs on a part of its own, so that the burst can widen it about its middle.
	Arch = NewObject<USceneComponent>(this, TEXT("Arch"));
	Arch->SetMobility(EComponentMobility::Movable);
	Arch->SetupAttachment(Root);
	Arch->RegisterComponent();
	const float Half = Look.Width * 0.5f;
	const float High = bRing ? Half : Look.Height;
	const float MiddleZ = bRing ? Look.RingRise : 0.f;
	Arch->SetRelativeLocation(FVector(0.0, 0.0, bRing ? MiddleZ : High * 0.5f));
	const FVector ArchOrigin(0.0, 0.0, bRing ? 0.0 : -High * 0.5);
	const int32 Count = FMath::Clamp(Look.Pieces, 6, 48) * (bRing ? 2 : 1);
	const float Sweep = bRing ? 2.f * PI : PI;
	auto At = [Half, High, ArchOrigin](float Angle) { return ArchOrigin + FVector(0.0, Half * FMath::Cos(Angle), High * FMath::Sin(Angle)); };
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector From = At(Sweep * static_cast<float>(Index) / static_cast<float>(Count));
		const FVector To = At(Sweep * static_cast<float>(Index + 1) / static_cast<float>(Count));
		UStaticMeshComponent* Piece = MakePiece(*FString::Printf(TEXT("Arch%02d"), Index), Cylinder, ArchDye);
		Piece->SetupAttachment(Arch);
		Piece->RegisterComponent();
		// The engine's cylinder is 100 cm long along its own Z and 100 cm thick: laid from one point to the next, a little
		// longer than the gap, so that the pieces close at the bends.
		Piece->SetRelativeLocation((From + To) * 0.5);
		Piece->SetRelativeRotation(FRotationMatrix::MakeFromZ(To - From).Rotator());
		Piece->SetRelativeScale3D(FVector(Look.Tube / 100.f, Look.Tube / 100.f, static_cast<float>((To - From).Size()) * 1.06f / 100.f));
		Pieces.Add(Piece);
	}
	if (Look.BeamHeight > 0.f)
	{
		Beam = MakePiece(TEXT("Beam"), Cylinder, BeamDye);
		Beam->SetupAttachment(Root);
		Beam->RegisterComponent();
		const float Foot = bRing ? MiddleZ + Half : High;
		Beam->SetRelativeLocation(FVector(0.0, 0.0, Foot + Look.BeamHeight * 0.5f));
		Beam->SetRelativeScale3D(FVector(Look.BeamWidth / 100.f, Look.BeamWidth / 100.f, Look.BeamHeight / 100.f));
	}
	if (Look.LightIntensity > 0.f)
	{
		Glow = NewObject<UPointLightComponent>(this, TEXT("Glow"));
		Glow->SetMobility(EComponentMobility::Movable);
		Glow->SetupAttachment(Root);
		Glow->SetLightColor(Look.Colour);
		Glow->SetAttenuationRadius(Look.LightRadius);
		Glow->SetCastShadows(false);
		Glow->SetIntensity(0.f);
		Glow->RegisterComponent();
		Glow->SetRelativeLocation(FVector(0.0, 0.0, bRing ? MiddleZ : High * 0.6f));
	}
	Age = 0.f;
	Shine(0.f, 1.f);
}

void ABSQuestGate::Shine(float Share, float Size)
{
	const FLinearColor Bright = Look.Colour * (Look.Brightness * Share);
	if (ArchDye)
	{
		ArchDye->SetVectorParameterValue(TEXT("Color"), Bright);
	}
	if (BeamDye)
	{
		BeamDye->SetVectorParameterValue(TEXT("Color"), Bright * Look.BeamShare);
	}
	if (Glow)
	{
		Glow->SetIntensity(Look.LightIntensity * Share);
	}
	if (Arch)
	{
		Arch->SetRelativeScale3D(FVector(1.0, Size, Size));
	}
	if (Beam)
	{
		// The column thins out as it goes; its height stays.
		const float Thick = Look.BeamWidth / 100.f * FMath::Clamp(Share, 0.05f, 1.6f);
		Beam->SetRelativeScale3D(FVector(Thick, Thick, Look.BeamHeight / 100.f));
	}
}

void ABSQuestGate::Burst()
{
	if (!bBursting)
	{
		bBursting = true;
		BurstAge = 0.f;
	}
}

void ABSQuestGate::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (bBursting)
	{
		BurstAge += DeltaSeconds;
		const float Done = FMath::Clamp(BurstAge / FMath::Max(Look.BurstSeconds, 0.05f), 0.f, 1.f);
		if (Done >= 1.f)
		{
			Destroy();
			return;
		}
		// A flash at once, then it widens and fades.
		const float Flash = Done < 0.2f ? FMath::Lerp(1.f, 2.6f, Done / 0.2f) : FMath::Lerp(2.6f, 0.f, (Done - 0.2f) / 0.8f);
		Shine(Flash, FMath::Lerp(1.f, Look.BurstScale, FMath::InterpEaseOut(0.f, 1.f, Done, 2.f)));
		return;
	}
	const float Up = FMath::Clamp(Age / FMath::Max(Look.LightSeconds, 0.05f), 0.f, 1.f);
	const float Breath = 1.f - Look.PulseShare * (0.5f + 0.5f * FMath::Sin(2.f * PI * Look.PulseHz * Age));
	Shine(Up * Breath, 1.f);
}

bool ABSQuestGate::IsShown(FString& OutWhat) const
{
	int32 Shown = 0;
	for (const UStaticMeshComponent* Piece : Pieces)
	{
		Shown += Piece && Piece->IsRegistered() && Piece->IsVisible() && Piece->GetStaticMesh() ? 1 : 0;
	}
	const bool bBeam = Look.BeamHeight <= 0.f || (Beam && Beam->IsRegistered() && Beam->IsVisible() && Beam->GetStaticMesh());
	OutWhat = FString::Printf(TEXT("%s of %d pieces of light, %.0f cm wide and %.0f cm high; the column %s; %s"), bRing ? TEXT("a ring") : TEXT("an arch"), Shown,
		Look.Width, bRing ? Look.Width : Look.Height, Look.BeamHeight <= 0.f ? TEXT("not asked for") : bBeam ? *FString::Printf(TEXT("%.0f m high"), Look.BeamHeight / 100.f) : TEXT("MISSING"),
		bBursting ? TEXT("bursting") : TEXT("lit"));
	return Shown == Pieces.Num() && Shown > 0 && bBeam;
}
