#include "BSBeaconEye.h"
#include "BSQuestSettings.h"
#include "BSLanterns.h"
#include "BSAudioSubsystem.h"
#include "BrokenSky.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace BSBeaconEye
{
	// Made by Tools/Light/make_beacon_eye.py and Tools/Light/ue_build_beacon_eye.py; all under /Game/BrokenSky, which
	// every build cooks.
	const TCHAR* Folder = TEXT("/Game/BrokenSky/Environment/Quest/Beacon/");

	template <typename T>
	T* Load(const TCHAR* Name)
	{
		return LoadObject<T>(nullptr, *FString::Printf(TEXT("%s%s.%s"), Folder, Name, Name));
	}

	// Its light: a pale gold, the gold of the floating rocks' veins.
	const FLinearColor LightColour(1.f, 0.8f, 0.52f);

	/** The local player's controller: on a listen server the world's first controller may be another player's. */
	APlayerController* LocalController(const UObject* Context)
	{
		const UWorld* World = Context ? Context->GetWorld() : nullptr;
		return (World && GEngine) ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
	}

	float Ease(float T)
	{
		T = FMath::Clamp(T, 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	/** One spring step towards Want, critically damped (Omega a second), in small steps so that a long frame stays stable. */
	void Spring(float& Value, float& Speed, float Want, float Omega, float MaxSpeed, float DeltaTime, bool bAngle)
	{
		float Left = FMath::Min(DeltaTime, 0.25f);
		while (Left > 0.f)
		{
			const float Step = FMath::Min(Left, 1.f / 90.f);
			Left -= Step;
			const float Delta = bAngle ? FMath::FindDeltaAngleDegrees(Value, Want) : Want - Value;
			Speed += (Omega * Omega * Delta - 2.f * Omega * Speed) * Step;
			Speed = FMath::Clamp(Speed, -MaxSpeed, MaxSpeed);
			Value += Speed * Step;
		}
		if (bAngle)
		{
			Value = FRotator::NormalizeAxis(Value);
		}
	}
}

UBSBeaconEyeComponent::UBSBeaconEyeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	Random.Initialize(0x5EE1);
}

UStaticMeshComponent* UBSBeaconEyeComponent::MakePiece(const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Material, USceneComponent* Parent, bool bShadow,
	TObjectPtr<UMaterialInstanceDynamic>& OutDye)
{
	UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(GetOwner(), Name);
	Piece->SetStaticMesh(Mesh);
	Piece->SetMobility(EComponentMobility::Movable);
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Piece->SetGenerateOverlapEvents(false);
	Piece->SetCanEverAffectNavigation(false);
	Piece->SetCastShadow(bShadow);
	// Its glow is its own: nothing of it goes into the bounced light, the distance fields or the ray-traced scene, so it
	// lights nothing round the tower (knowledge/light.md, "A fire's light stays at the fire").
	Piece->bAffectDynamicIndirectLighting = false;
	Piece->bAffectDistanceFieldLighting = false;
	Piece->bVisibleInRayTracing = false;
	Piece->SetupAttachment(Parent);
	Piece->RegisterComponent();
	OutDye = Material ? UMaterialInstanceDynamic::Create(Material, this) : nullptr;
	if (OutDye)
	{
		Piece->SetMaterial(0, OutDye);
	}
	return Piece;
}

void UBSBeaconEyeComponent::Build(const FBSQuestFire& Fire, float FootZ)
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;
	Size = FMath::Max(Fire.EyeSize, 50.f);
	Height = FootZ + FMath::Max(Fire.EyeHeight, 0.f);
	// Dark, it rests just over the bowl, so that the player who brings the lens has it in front of him; high enough that
	// the bowl's lip shows under it.
	Low = FMath::Min(FootZ + Size * 0.5f + 60.f, Height);
	Candelas = FMath::Clamp(Fire.LightCandelas, 0.f, FBSQuestFire::MaxLightCandelas);
	WakeSound = Fire.WakeSound;
	if (GetNetMode() == NM_DedicatedServer)
	{
		// No screen: the state is kept (IsAwake), nothing is drawn.
		return;
	}
	UStaticMesh* BallMesh = BSBeaconEye::Load<UStaticMesh>(TEXT("SM_BeaconEye_Ball"));
	UStaticMesh* RingMesh = BSBeaconEye::Load<UStaticMesh>(TEXT("SM_BeaconEye_Ring"));
	UStaticMesh* DiscMesh = BSBeaconEye::Load<UStaticMesh>(TEXT("SM_BeaconEye_Disc"));
	UStaticMesh* QuadMesh = BSBeaconEye::Load<UStaticMesh>(TEXT("SM_BeaconEye_Quad"));
	UMaterialInterface* EyeMaterial = BSBeaconEye::Load<UMaterialInterface>(TEXT("M_BeaconEye"));
	UMaterialInterface* RingMaterial = BSBeaconEye::Load<UMaterialInterface>(TEXT("M_BeaconEyeRing"));
	UMaterialInterface* RunesMaterial = BSBeaconEye::Load<UMaterialInterface>(TEXT("M_BeaconEyeRunes"));
	UMaterialInterface* GlintMaterial = BSBeaconEye::Load<UMaterialInterface>(TEXT("M_BeaconEyeGlint"));
	UMaterialInterface* EmberMaterial = BSBeaconEye::Load<UMaterialInterface>(TEXT("M_BeaconEyeEmber"));
	if (!BallMesh || !RingMesh || !DiscMesh || !QuadMesh || !EyeMaterial || !RingMaterial || !RunesMaterial || !GlintMaterial || !EmberMaterial)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Beacon eye: its meshes or materials are missing under %s (Tools/Light/ue_build_beacon_eye.py): it shows nothing"), BSBeaconEye::Folder);
		return;
	}
	const float Scale = Size / 100.f;
	Float = NewObject<USceneComponent>(GetOwner(), TEXT("EyeFloat"));
	Float->SetMobility(EComponentMobility::Movable);
	Float->SetupAttachment(this);
	Float->SetRelativeLocation(FVector(0.0, 0.0, Low));
	Float->RegisterComponent();

	Ball = MakePiece(TEXT("EyeBall"), BallMesh, EyeMaterial, Float, true, EyeDye);
	Ball->SetRelativeScale3D(FVector(Scale));
	// A band round the eye's front, turning with it: in the ball's own units (it is 1 m across at scale 1).
	Frame = MakePiece(TEXT("EyeFrame"), RingMesh, RingMaterial, Ball, false, RingDye);
	Frame->SetRelativeLocation(FVector(12.0, 0.0, 0.0));
	Frame->SetRelativeScale3D(FVector(1.0, 1.17, 1.17));
	// A wider ring that lies nearly flat round the eye's lower half (under the iris, seen from any height) and turns
	// slowly by itself; drawn in a little while the eye sleeps (Pose).
	Halo = MakePiece(TEXT("EyeHalo"), RingMesh, RingMaterial, Float, false, HaloDye);
	Halo->SetRelativeLocation(FVector(0.0, 0.0, -0.3 * Size));
	Halo->SetRelativeScale3D(FVector(Scale * 0.8, Scale * 1.25, Scale * 1.25));
	// The ring of runes that spreads out when it wakes: flat, round the eye's middle; hidden until then.
	Burst = MakePiece(TEXT("EyeBurst"), DiscMesh, RunesMaterial, Float, false, BurstDye);
	Burst->SetVisibility(false);
	// The glint from far off: its material turns the quad to the camera and keeps it a few pixels wide.
	Glint = MakePiece(TEXT("EyeGlint"), QuadMesh, GlintMaterial, Float, false, GlintDye);
	Glint->SetBoundsScale(80.f);
	// The embers in the bowl that feed it, once lit.
	Embers = MakePiece(TEXT("EyeEmbers"), BallMesh, EmberMaterial, this, false, EmberDye);
	Embers->SetRelativeLocation(FVector(0.0, 0.0, FootZ + 4.0));
	Embers->SetRelativeScale3D(FVector(0.7, 0.7, 0.14));

	if (Candelas > 0.f)
	{
		// The fire's small light (FBSQuestFire says why), under the eye, steady: shadows, so that the walls keep it in;
		// nothing for the bounced light; not drawn from where nobody sees what it lights. It hangs from the component,
		// not from the bobbing eye, and moves only while the eye climbs (Pose): a shadowed light that moves costs.
		Light = NewObject<UPointLightComponent>(GetOwner(), TEXT("EyeLight"));
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetupAttachment(this);
		LightZ = Low - (Size * 0.5f + 40.f);
		Light->SetRelativeLocation(FVector(0.0, 0.0, LightZ));
		Light->bUseInverseSquaredFalloff = true;
		Light->IntensityUnits = ELightUnits::Candelas;
		Light->SetLightColor(BSBeaconEye::LightColour);
		Light->SetAttenuationRadius(FMath::Clamp(Fire.LightRadius, FBSQuestFire::MinLightRadius, FBSQuestFire::MaxLightRadius));
		Light->SetSourceRadius(40.f);
		Light->SetCastShadows(true);
		Light->SetIndirectLightingIntensity(0.f);
		Light->SetVolumetricScatteringIntensity(0.f);
		Light->MaxDrawDistance = FBSQuestFire::LightDrawDistance;
		Light->MaxDistanceFadeRange = FBSQuestFire::LightDrawDistance * 0.25f;
		Light->SetIntensity(0.f);
		Light->RegisterComponent();
	}
	Yaw = static_cast<float>(GetComponentRotation().Yaw);
	WantYaw = Yaw;
	SetComponentTickEnabled(true);
	UE_LOG(LogBrokenSky, Display, TEXT("Beacon eye: made over %s, %.0f cm across, its middle %.0f cm over the thing's foot while it watches (%.0f cm while it is dark); light %.0f cd reaching %.1f m"),
		*GetNameSafe(GetOwner()), Size, Height, Low, Candelas, Light ? Light->AttenuationRadius / 100.f : 0.f);
}

void UBSBeaconEyeComponent::SetAwake(bool bInAwake, bool bMoment)
{
	// The moment is for the player who lit it, or one near: a player who joins later, or whose camera is far off when
	// the state reaches him, finds it simply awake.
	bMoment = bMoment && bInAwake && CameraDistance() < NearCm;
	bAwake = bInAwake;
	bSounded = !(bInAwake && bMoment);
	WakeStep = 0;
	Age = (bInAwake && bMoment) ? 0.f : 100.f;
	Flare = 0.f;
	BlinkAge = -1.f;
	NarrowAge = -1.f;
	Open = bAwake && !bMoment ? 1.f : 0.f;
	BaseOpen = Open;
	Glow = bAwake && !bMoment ? 1.f : 0.1f;
	RuneSweep = bAwake && !bMoment ? 1.f : 0.f;
	Rise = bAwake && !bMoment ? 1.f : 0.f;
	Lift = 0.f;
	if (!bAwake)
	{
		Gaze = EBSEyeGaze::Land;
		GazeActor.Reset();
	}
	if (Burst)
	{
		Burst->SetVisibility(false);
	}
	if (Light)
	{
		Light->SetIntensity(bAwake && !bMoment ? Candelas : 0.f);
	}
	// Far off (and not waking) only the glint shows, from this frame on, not from the next tick.
	bStill = !bMoment && CameraDistance() >= FarCm;
	ShowPieces();
	Night = NightShare();
	Pose(0.f);
	Paint();
	// Only where it is drawn and shown (a dedicated server has no pieces); every frame from the first, so the moment
	// starts whole.
	SetComponentTickEnabled(bShownSwitch && Ball != nullptr);
	if (bMoment)
	{
		SetComponentTickIntervalAndCooldown(0.f);
		UE_LOG(LogBrokenSky, Display, TEXT("Beacon eye: it wakes (the moment takes %.1f s)"), WakeSeconds);
	}
}

void UBSBeaconEyeComponent::SetShown(bool bOn)
{
	bShownSwitch = bOn;
	if (Burst)
	{
		Burst->SetVisibility(false);
	}
	// Where the camera is now, not where it was when the eye was hidden.
	bStill = !IsWaking() && CameraDistance() >= FarCm;
	ShowPieces();
	SetComponentTickEnabled(bOn && Ball != nullptr);
}

void UBSBeaconEyeComponent::ShowPieces()
{
	// From FarCm on only the glint is drawn: the eye is a pixel or two there, and its meshes, their shadow and the light
	// would cost for nothing.
	const bool bNear = bShownSwitch && !bStill;
	for (UStaticMeshComponent* Piece : { Ball.Get(), Frame.Get(), Halo.Get() })
	{
		if (Piece)
		{
			Piece->SetVisibility(bNear);
		}
	}
	if (Embers)
	{
		Embers->SetVisibility(bNear && bAwake);
	}
	if (Glint)
	{
		Glint->SetVisibility(bShownSwitch && bAwake);
	}
	if (Light)
	{
		Light->SetVisibility(bNear && bAwake);
	}
	if (Burst && !(bNear && bAwake))
	{
		Burst->SetVisibility(false);
	}
}

void UBSBeaconEyeComponent::LookAtPlayer(float Seconds, bool bCount)
{
	const APlayerController* Controller = BSBeaconEye::LocalController(this);
	if (Seconds <= 0.f || !Controller || !Controller->GetPawn())
	{
		ToldUntil = 0.f;
		GazeUntil = Clock;
		return;
	}
	Gaze = EBSEyeGaze::Told;
	GazeActor = Controller->GetPawn();
	ToldUntil = Clock + Seconds;
	GazeUntil = ToldUntil;
	if (bCount)
	{
		++Looks;
		++PlayerLooks;
	}
	LastPlayerLook = Clock;
}

float UBSBeaconEyeComponent::NightShare() const
{
	// The lanterns' own reading of the sun's height: full night below -4 degrees, none from 10 up.
	const UBSLanternSubsystem* Lanterns = UBSLanternSubsystem::Get(this);
	return Lanterns ? 1.f - FMath::SmoothStep(-4.f, 10.f, Lanterns->GetSunDegrees()) : 0.f;
}

double UBSBeaconEyeComponent::CameraDistance() const
{
	const APlayerController* Controller = BSBeaconEye::LocalController(this);
	const FVector At = Float ? Float->GetComponentLocation() : GetComponentLocation();
	if (Controller && Controller->PlayerCameraManager)
	{
		return FVector::Dist(Controller->PlayerCameraManager->GetCameraLocation(), At);
	}
	return (Controller && Controller->GetPawn()) ? FVector::Dist(Controller->GetPawn()->GetActorLocation(), At) : 0.0;
}

bool UBSBeaconEyeComponent::GazeTarget(FVector& OutAt) const
{
	const APawn* Target = GazeActor.Get();
	if (!Target || (Gaze != EBSEyeGaze::Thing && Gaze != EBSEyeGaze::Player && Gaze != EBSEyeGaze::Told))
	{
		return false;
	}
	OutAt = Target->GetPawnViewLocation();
	// The player's own hero: it looks into his camera, so that he sees it look at him.
	const APlayerController* Controller = BSBeaconEye::LocalController(this);
	if (Gaze != EBSEyeGaze::Thing && Controller && Controller->GetPawn() == Target && Controller->PlayerCameraManager)
	{
		OutAt = Controller->PlayerCameraManager->GetCameraLocation();
	}
	return true;
}

void UBSBeaconEyeComponent::PickGaze(float Now)
{
	const UWorld* World = GetWorld();
	const FVector Eye = Float ? Float->GetComponentLocation() : GetComponentLocation();
	const APlayerController* Controller = BSBeaconEye::LocalController(this);
	APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	++Looks;
	// Now and then the player, while he is near; never twice running.
	if (Hero && FVector::Dist(Hero->GetActorLocation(), Eye) < PlayerCm && Now - LastPlayerLook > 7.f && Random.FRand() < 0.35f)
	{
		Gaze = EBSEyeGaze::Player;
		GazeActor = Hero;
		GazeUntil = Now + Random.FRandRange(3.5f, 6.f);
		LastPlayerLook = Now;
		++PlayerLooks;
		return;
	}
	// What moves near the tower: a creature, a person, an AI player.
	if (World && Random.FRand() < 0.45f)
	{
		TArray<APawn*, TInlineAllocator<8>> Near;
		for (TActorIterator<APawn> It(const_cast<UWorld*>(World)); It && Near.Num() < 8; ++It)
		{
			if (*It != Hero && !It->IsHidden() && FVector::Dist(It->GetActorLocation(), Eye) < ThingCm)
			{
				Near.Add(*It);
			}
		}
		if (Near.Num() > 0)
		{
			Gaze = EBSEyeGaze::Thing;
			GazeActor = Near[Random.RandHelper(Near.Num())];
			GazeUntil = Now + Random.FRandRange(2.f, 4.f);
			++ThingLooks;
			return;
		}
	}
	// The land round the tower: a turn of 40 to 150 degrees either way, looking down at it.
	Gaze = EBSEyeGaze::Land;
	GazeActor.Reset();
	WantYaw = FRotator::NormalizeAxis(Yaw + (Random.FRand() < 0.5f ? -1.f : 1.f) * Random.FRandRange(40.f, 150.f));
	WantPitch = Random.FRandRange(-28.f, -6.f);
	GazeUntil = Now + Random.FRandRange(2.5f, 5.5f);
}

void UBSBeaconEyeComponent::Turn(float DeltaTime)
{
	FVector Target;
	if (GazeTarget(Target) && Float)
	{
		const FVector Way = Target - Float->GetComponentLocation();
		WantYaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)));
		WantPitch = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Z, Way.Size2D())));
	}
	// Down to 85 degrees for the player (from over the tower he may stand nearly under it), 60 for the rest.
	const bool bOnPlayer = Gaze == EBSEyeGaze::Player || Gaze == EBSEyeGaze::Told;
	WantPitch = FMath::Clamp(WantPitch, bOnPlayer ? -85.f : -60.f, 30.f);
	// The pupil leads the turn: the iris slides a little towards where it is about to look (M_BeaconEye's ShiftX, Y).
	ShiftX = bAwake ? FMath::Clamp(FMath::FindDeltaAngleDegrees(Yaw, WantYaw) / 45.f, -1.f, 1.f) * 0.16f : 0.f;
	ShiftY = bAwake ? FMath::Clamp((WantPitch - Pitch) / 45.f, -1.f, 1.f) * 0.12f : 0.f;
	// Quick turns that settle (an eye moves in jumps and holds); asleep it drifts slowly.
	const float Omega = bAwake ? 15.f : 2.f;
	BSBeaconEye::Spring(Yaw, YawSpeed, WantYaw, Omega, bAwake ? 280.f : 20.f, DeltaTime, true);
	BSBeaconEye::Spring(Pitch, PitchSpeed, WantPitch, Omega, bAwake ? 200.f : 15.f, DeltaTime, false);
}

void UBSBeaconEyeComponent::Pose(float DeltaTime)
{
	if (!Float || !Ball)
	{
		return;
	}
	// A slow bob; dark it rests over the bowl and bobs less. It climbs to its height as it wakes.
	const float Bob = FMath::Lerp(5.f * FMath::Sin(Clock * 2.f * PI / 7.f), 16.f * FMath::Sin(Clock * 2.f * PI / 4.6f) + 4.f * FMath::Sin(Clock * 2.f * PI / 1.9f + 1.1f), Rise);
	// The lift never goes over the height it climbs to (an EyeHeight set low would make the climb go down).
	const float Z = FMath::Lerp(Low + Lift * FMath::Clamp(Height - Low, 0.f, LiftCm), Height, Rise);
	Float->SetRelativeLocation(FVector(0.0, 0.0, Z + Bob));
	if (Light && FMath::Abs(Z - (Size * 0.5f + 40.f) - LightZ) > 1.f)
	{
		LightZ = Z - (Size * 0.5f + 40.f);
		Light->SetRelativeLocation(FVector(0.0, 0.0, LightZ));
	}
	const float Roll = 3.f * FMath::Sin(Clock * 0.7f) * Rise;
	Ball->SetWorldRotation(FRotator(Pitch, Yaw, Roll));
	if (Halo)
	{
		// Its axis upright, tipped a little, turning about the up axis.
		HaloSpin = FRotator::NormalizeAxis(HaloSpin + (bAwake ? 9.f : 1.5f) * DeltaTime);
		const float Tilt = 12.f + 3.f * FMath::Sin(Clock * 0.4f);
		const FQuat Axis = FRotator(90.f, 0.f, 0.f).Quaternion();
		const FQuat Tip(FVector::ForwardVector, FMath::DegreesToRadians(Tilt));
		const FQuat Spin(FVector::UpVector, FMath::DegreesToRadians(HaloSpin));
		Halo->SetRelativeRotation(Spin * Tip * Axis);
		const float Wide = Size / 100.f * FMath::Lerp(1.25f, 1.55f, Rise);
		Halo->SetRelativeScale3D(FVector(Size / 100.f * 0.8f, Wide, Wide));
	}
	if (Burst && bShownSwitch && !bStill && bAwake && Age >= 0.6f && Age < 2.3f)
	{
		const float Share = (Age - 0.6f) / 1.7f;
		const float Wide = Size / 100.f * FMath::Lerp(1.3f, 3.4f, 1.f - FMath::Square(1.f - Share));
		Burst->SetRelativeScale3D(FVector(Wide, Wide, 1.f));
		Burst->SetVisibility(true);
	}
	else if (Burst && Burst->IsVisible())
	{
		Burst->SetVisibility(false);
	}
}

void UBSBeaconEyeComponent::Paint()
{
	const float Night1 = 1.f + 0.6f * Night;
	if (EyeDye)
	{
		EyeDye->SetScalarParameterValue(TEXT("Open"), Open);
		EyeDye->SetScalarParameterValue(TEXT("PupilW"), PupilW);
		EyeDye->SetScalarParameterValue(TEXT("Glow"), Glow);
		EyeDye->SetScalarParameterValue(TEXT("Flare"), Flare);
		EyeDye->SetScalarParameterValue(TEXT("Night"), Night);
		EyeDye->SetScalarParameterValue(TEXT("ShiftX"), ShiftX);
		EyeDye->SetScalarParameterValue(TEXT("ShiftY"), ShiftY);
	}
	PaintedNight = Night;
	for (UMaterialInstanceDynamic* Dye : { RingDye.Get(), HaloDye.Get() })
	{
		if (Dye)
		{
			Dye->SetScalarParameterValue(TEXT("RuneGlow"), bAwake ? Glow * Night1 : 0.f);
			Dye->SetScalarParameterValue(TEXT("RuneSweep"), RuneSweep);
			Dye->SetScalarParameterValue(TEXT("Flare"), Flare);
		}
	}
	if (BurstDye)
	{
		const float Share = FMath::Clamp((Age - 0.6f) / 1.7f, 0.f, 1.f);
		BurstDye->SetScalarParameterValue(TEXT("Alpha"), bAwake && Age < 2.3f ? FMath::Square(1.f - Share) : 0.f);
	}
	if (GlintDye)
	{
		GlintDye->SetScalarParameterValue(TEXT("Strength"), bAwake ? Rise * Night1 : 0.f);
	}
	if (EmberDye)
	{
		EmberDye->SetScalarParameterValue(TEXT("Glow"), bAwake ? FMath::Max(Rise, 0.3f) * (1.f + 0.3f * Night) : 0.f);
	}
}

void UBSBeaconEyeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Ball)
	{
		return;
	}
	// How often it moves: every frame near or while it wakes, ten times a second further off, still from FarCm.
	const double Away = CameraDistance();
	const bool bMoment = IsWaking();
	const float Interval = (Away < NearCm || bMoment) ? 0.f : Away < FarCm ? 0.1f : 1.f;
	if (!FMath::IsNearlyEqual(GetComponentTickInterval(), Interval))
	{
		SetComponentTickInterval(Interval);
	}
	NightWait -= DeltaTime;
	if (NightWait <= 0.f)
	{
		NightWait = 1.f;
		Night = NightShare();
	}
	if (Away >= FarCm && !bMoment)
	{
		if (!bStill)
		{
			bStill = true;
			ShowPieces();
			Pose(0.f);
			Paint();
		}
		else if (FMath::Abs(Night - PaintedNight) > 0.01f)
		{
			Paint();
		}
		return;
	}
	if (bStill)
	{
		bStill = false;
		ShowPieces();
	}
	Clock += DeltaTime;
	Age += DeltaTime;
	if (bAwake && Age < WakeSeconds)
	{
		// The moment, where the player stands: it lifts over his head while the ring's runes light up one after another;
		// the lids tremble open a crack, then open wide with a flare, and it holds there, looking into his camera, while a
		// ring of runes spreads out. Then it climbs over the tower, glancing round twice on the way, and looks down at
		// the player again.
		Lift = BSBeaconEye::Ease(Age / LiftSeconds);
		RuneSweep = FMath::Clamp(Age / 0.9f, 0.f, 1.f);
		Glow = FMath::Lerp(0.1f, 1.f, BSBeaconEye::Ease((Age - 0.1f) / 0.6f));
		Rise = BSBeaconEye::Ease((Age - ClimbFrom) / ClimbSeconds);
		if (Age < 0.3f)
		{
			BaseOpen = 0.f;
		}
		else if (Age < 0.6f)
		{
			BaseOpen = 0.18f * BSBeaconEye::Ease((Age - 0.3f) / 0.15f) * (0.8f + 0.2f * FMath::Sin(Age * 60.f));
		}
		else if (Age < 0.85f)
		{
			BaseOpen = FMath::Lerp(0.18f, 1.15f, BSBeaconEye::Ease((Age - 0.6f) / 0.25f));
		}
		else
		{
			BaseOpen = FMath::Lerp(1.15f, 1.f, BSBeaconEye::Ease((Age - 0.85f) / 0.75f));
		}
		Flare = Age < 0.6f ? 0.f : FMath::Exp(-(Age - 0.6f) * 2.2f);
		const float WantPupil = Age < 0.7f ? 0.3f : Age < 1.4f ? 0.05f : 0.12f;
		PupilW = FMath::FInterpTo(PupilW, WantPupil, DeltaTime, 6.f);
		if (!bSounded && Age >= 0.55f)
		{
			bSounded = true;
			// The waking's sound, when the row names one (FBSQuestFire::WakeSound; none yet: a task for sfx-001).
			UBSAudioSubsystem* Audio = WakeSound.IsNone() ? nullptr : UBSAudioSubsystem::Get(this);
			if (Audio)
			{
				Audio->PlayEventAt(WakeSound, Float->GetComponentLocation());
			}
		}
		// It looks at the player from the start, glances round twice as it climbs, and looks down at him from the top.
		if (WakeStep == 0)
		{
			WakeStep = 1;
			LookAtPlayer(ClimbFrom + 0.4f);
		}
		else if (Age >= ClimbFrom + 0.5f && WakeStep == 1)
		{
			WakeStep = 2;
			ToldUntil = 0.f;
			Gaze = EBSEyeGaze::Land;
			GazeActor.Reset();
			WantYaw = FRotator::NormalizeAxis(Yaw + (Random.FRand() < 0.5f ? -1.f : 1.f) * Random.FRandRange(70.f, 130.f));
			WantPitch = Random.FRandRange(-20.f, -8.f);
			GazeUntil = Clock + 0.8f;
			++Looks;
		}
		else if (Age >= ClimbFrom + 1.3f && WakeStep == 2)
		{
			WakeStep = 3;
			WantYaw = FRotator::NormalizeAxis(Yaw + (Random.FRand() < 0.5f ? -1.f : 1.f) * Random.FRandRange(90.f, 160.f));
			WantPitch = Random.FRandRange(-24.f, -10.f);
			GazeUntil = Clock + 0.8f;
			++Looks;
		}
		else if (Age >= ClimbFrom + ClimbSeconds && WakeStep == 3)
		{
			WakeStep = 4;
			LookAtPlayer(3.f);
		}
		Open = BaseOpen;
		if (Light)
		{
			Light->SetIntensity(FMath::Min(Candelas * Glow * (1.f + 1.2f * Flare), FBSQuestFire::MaxLightCandelas));
		}
	}
	else if (bAwake)
	{
		WakeStep = 0;
		if (Rise < 1.f || Flare > 0.f || RuneSweep < 1.f || Glow < 1.f)
		{
			Rise = 1.f;
			Flare = 0.f;
			RuneSweep = 1.f;
			Glow = 1.f;
			BaseOpen = 1.f;
			if (Light)
			{
				Light->SetIntensity(Candelas);
			}
		}
		// It blinks now and then (sometimes twice), and now and then its pupil narrows to a slit.
		NextBlink -= DeltaTime;
		if (BlinkAge < 0.f && NextBlink <= 0.f)
		{
			BlinkAge = 0.f;
			++Blinks;
			NextBlink = Random.FRand() < 0.2f ? 0.4f : Random.FRandRange(3.5f, 8.f);
		}
		float Lid = 0.f;
		if (BlinkAge >= 0.f)
		{
			BlinkAge += DeltaTime;
			Lid = BlinkAge < 0.07f ? BlinkAge / 0.07f : BlinkAge < 0.11f ? 1.f : 1.f - (BlinkAge - 0.11f) / 0.14f;
			if (BlinkAge > 0.25f)
			{
				BlinkAge = -1.f;
				Lid = 0.f;
			}
		}
		Open = BaseOpen * (1.f - FMath::Clamp(Lid, 0.f, 1.f));
		NextNarrow -= DeltaTime;
		if (NarrowAge < 0.f && NextNarrow <= 0.f)
		{
			NarrowAge = 0.f;
			++Narrows;
			NextNarrow = Random.FRandRange(7.f, 14.f);
		}
		if (NarrowAge >= 0.f)
		{
			NarrowAge += DeltaTime;
			if (NarrowAge > 1.6f)
			{
				NarrowAge = -1.f;
			}
		}
		const bool bOnPlayer = Gaze == EBSEyeGaze::Player || Gaze == EBSEyeGaze::Told;
		const float WantPupil = NarrowAge >= 0.f ? 0.045f : bOnPlayer ? 0.07f : 0.12f;
		PupilW = FMath::FInterpTo(PupilW, WantPupil, DeltaTime, 8.f);
		if (Clock >= GazeUntil || (Gaze != EBSEyeGaze::Land && !GazeActor.IsValid()))
		{
			PickGaze(Clock);
		}
	}
	else
	{
		// Asleep: shut and dim. It turns slowly towards a player who comes near, as if it sensed him, so that he sees its
		// shut lids and their seam of light; with nobody near it drifts.
		Open = 0.f;
		BaseOpen = 0.f;
		Glow = 0.1f;
		const APlayerController* Controller = BSBeaconEye::LocalController(this);
		const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
		if (Hero && Float && Controller->PlayerCameraManager && FVector::Dist(Hero->GetActorLocation(), Float->GetComponentLocation()) < PlayerCm)
		{
			const FVector Way = Controller->PlayerCameraManager->GetCameraLocation() - Float->GetComponentLocation();
			WantYaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)));
			WantPitch = FMath::Clamp(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Z, Way.Size2D()))), -22.f, 10.f);
		}
		else
		{
			WantYaw = FRotator::NormalizeAxis(WantYaw + 2.f * DeltaTime);
			WantPitch = -22.f;
		}
	}
	Turn(DeltaTime);
	Pose(DeltaTime);
	Paint();
}

bool UBSBeaconEyeComponent::IsShown(FString& OutWhat) const
{
	if (!Ball)
	{
		OutWhat = bBuilt ? TEXT("no eye is drawn (a server, or its meshes are missing)") : TEXT("no eye was made");
		return false;
	}
	TArray<FString> Shown;
	TArray<FString> Missing;
	auto Piece = [&Shown, &Missing](const TCHAR* Name, const UStaticMeshComponent* Mesh, bool bWanted)
	{
		const bool bThere = Mesh && Mesh->IsRegistered() && Mesh->IsVisible() && Mesh->GetStaticMesh() && Mesh->GetComponentScale().GetMin() > 0.001;
		if (bThere == bWanted)
		{
			Shown.Add(bThere ? FString::Printf(TEXT("%s %.0f cm"), Name, Mesh->Bounds.SphereRadius * 2.0) : FString::Printf(TEXT("no %s"), Name));
		}
		else
		{
			Missing.Add(bWanted ? FString(Name) : FString::Printf(TEXT("%s (it should not show)"), Name));
		}
	};
	// From FarCm on only the glint is drawn (ShowPieces). What should show is found from the camera itself, not from
	// bStill, so a flag that is stuck is caught.
	const bool bFar = !IsWaking() && CameraDistance() >= FarCm;
	if (bFar != bStill)
	{
		Missing.Add(bFar ? FString(TEXT("the far state (the camera is beyond 600 m)")) : FString(TEXT("the near state (the camera is within 600 m)")));
	}
	Piece(TEXT("eye"), Ball.Get(), !bFar);
	Piece(TEXT("frame"), Frame.Get(), !bFar);
	Piece(TEXT("halo"), Halo.Get(), !bFar);
	Piece(TEXT("glint"), Glint.Get(), bAwake);
	Piece(TEXT("embers"), Embers.Get(), bAwake && !bFar);
	if (Candelas > 0.f)
	{
		// A light counts only as the small one: with a strength, and within the greatest strength and reach a fire may have.
		const bool bOn = Light && Light->IsRegistered() && Light->IsVisible() && Light->Intensity > 0.f;
		const bool bSmall = bOn && Light->Intensity <= FBSQuestFire::MaxLightCandelas + 0.01f && Light->AttenuationRadius <= FBSQuestFire::MaxLightRadius + 0.01f
			&& Light->IntensityUnits == ELightUnits::Candelas;
		if (bAwake && bFar)
		{
			(bOn ? Missing : Shown).Add(bOn ? FString(TEXT("light (it should be off from far)")) : FString(TEXT("no light (far off)")));
		}
		else if (bAwake)
		{
			(bSmall ? Shown : Missing).Add(bOn ? FString::Printf(TEXT("light %.0f cd reaching %.1f m%s"), Light->Intensity, Light->AttenuationRadius / 100.f, bSmall ? TEXT("") : TEXT(" (too strong or reaching too far)"))
				: FString(TEXT("light")));
		}
		else
		{
			(bOn ? Missing : Shown).Add(bOn ? FString(TEXT("light (it should be off)")) : FString(TEXT("no light")));
		}
	}
	const bool bOpen = bAwake ? BaseOpen > 0.5f : Open < 0.01f;
	if (!bOpen)
	{
		Missing.Add(bAwake ? TEXT("open lids") : TEXT("shut lids"));
	}
	OutWhat = FString::Printf(TEXT("the eye is %s; shown: %s; not as it should be: %s"), bAwake ? (IsWaking() ? TEXT("waking") : TEXT("awake")) : TEXT("asleep"),
		Shown.Num() ? *FString::Join(Shown, TEXT(", ")) : TEXT("nothing"), Missing.Num() ? *FString::Join(Missing, TEXT(", ")) : TEXT("nothing"));
	return bAwake && Missing.Num() == 0;
}

FString UBSBeaconEyeComponent::Describe() const
{
	const TCHAR* What = TEXT("the land");
	FString Whom;
	if (const AActor* Target = GazeActor.Get())
	{
		Whom = Target->GetName();
	}
	switch (Gaze)
	{
	case EBSEyeGaze::Thing: What = TEXT("a thing near the tower"); break;
	case EBSEyeGaze::Player: What = TEXT("the player"); break;
	case EBSEyeGaze::Told: What = TEXT("the player (told)"); break;
	default: break;
	}
	const double Away = CameraDistance();
	return FString::Printf(TEXT("%s; open %.2f (blinks %d), pupil %.3f (narrowed %d times); gaze yaw %.0f pitch %.0f, at %s%s%s; looks %d (the player %d, things %d); glow %.2f, flare %.2f, runes %.2f, rise %.2f, night %.2f; the camera %.0f m off: %s"),
		bAwake ? (IsWaking() ? TEXT("waking") : TEXT("awake")) : TEXT("asleep"), Open, Blinks, PupilW, Narrows, Yaw, Pitch, What, Whom.IsEmpty() ? TEXT("") : TEXT(" "), *Whom,
		Looks, PlayerLooks, ThingLooks, Glow, Flare, RuneSweep, Rise, Night, Away / 100.0,
		bStill ? TEXT("still") : (Away < NearCm || IsWaking()) ? TEXT("moving every frame") : TEXT("moving ten times a second"));
}
