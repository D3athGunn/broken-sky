// How an effect is begun, stepped and drawn. The events that begin one are in BSEffectsSubsystem.cpp.

#include "BSCombatComponent.h"
#include "BSEffectsSettings.h"
#include "BSEffectsSubsystem.h"
#include "BSHeroCharacter.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "NiagaraComponent.h"

namespace
{
	bool IsLasting(EBSFxMoment Moment)
	{
		return FBSEffectsData::IsLasting(Moment);
	}

	/** How far a layer's anchor is lifted now. */
	float LiftOf(const FBSFxLayer& Layer, float Local)
	{
		float Share = FMath::Clamp(Local / FMath::Max(Layer.Life, 0.01f), 0.f, 1.f);
		if (Layer.bLiftFall)
		{
			Share *= Share;
		}
		return FMath::Lerp(Layer.Lift.X, Layer.Lift.Y, Share);
	}

	/** How long a layer of a one-shot goes on after its own beginning. */
	float SpanOf(const FBSFxLayer& Layer)
	{
		switch (Layer.Kind)
		{
		case EBSFxKind::Crumbs: return (Layer.Every > 0.f ? Layer.Life : 0.f) + Layer.LifeMax;
		case EBSFxKind::Trail: return Layer.Window.Y + Layer.Life;
		default: return Layer.Life;
		}
	}

	FVector CatmullRom(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, float T)
	{
		const float T2 = T * T;
		const float T3 = T2 * T;
		return 0.5 * ((2.0 * P1) + (P2 - P0) * T + (2.0 * P0 - 5.0 * P1 + 4.0 * P2 - P3) * T2 + (3.0 * P1 - P0 - 3.0 * P2 + P3) * T3);
	}
}

// ------------------------------------------------------------------------------------------------ beginning and ending

FBSFxInstance* UBSEffectsSubsystem::Begin(const FBSFxRow* Row, EBSFxMoment Moment, UBSCombatComponent* Source, UBSCombatComponent* Target, const FVector* TargetPlace)
{
	// (The sheet of flat pictures is needed only by a moment that plays them.)
	if (!bEnabled || !Row || !HasMoment(Row, Moment) || (!HasNiagara(Row, Moment) && !Sheet.IsReady()))
	{
		return nullptr;
	}
	if (!RowsOff.IsEmpty() && Row->Id.ToString().StartsWith(RowsOff))
	{
		return nullptr;   // a measure left these rows out (BSVfxRowsOff)
	}
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	const bool bPlayers = (Source && Source->IsPlayer()) || (Target && Target->IsPlayer());
	const bool bAtSource = Moment == EBSFxMoment::Cast || Moment == EBSFxMoment::Swing || Moment == EBSFxMoment::Release || Moment == EBSFxMoment::Tell || Moment == EBSFxMoment::Rush
		|| Moment == EBSFxMoment::Begin;
	FVector Place = FVector::ZeroVector;
	if (bAtSource && Source)
	{
		Place = Source->GetUnitLocation();
	}
	else if (Target)
	{
		Place = Target->GetUnitLocation();
	}
	else if (TargetPlace)
	{
		Place = *TargetPlace;
	}
	else if (Source)
	{
		Place = Source->GetUnitLocation();
	}
	const float DistanceSquared = static_cast<float>(FVector::DistSquared(Place, CameraPlace));
	if (!bPlayers && DistanceSquared > FMath::Square(Settings->MaxDistance))
	{
		++Counters.SkippedFar;
		return nullptr;
	}
	// The cap: the farthest one that is not the player's makes room, unless the new one is farther still.
	if (Instances.Num() >= Settings->MaxLiveEffects)
	{
		int32 Farthest = INDEX_NONE;
		float FarthestSquared = -1.f;
		for (int32 Index = 0; Index < Instances.Num(); ++Index)
		{
			const float Each = static_cast<float>(FVector::DistSquared(Instances[Index].Place, CameraPlace));
			if (!Instances[Index].bPlayers && Each > FarthestSquared)
			{
				FarthestSquared = Each;
				Farthest = Index;
			}
		}
		++Counters.DroppedByCap;
		if (Farthest == INDEX_NONE || (!bPlayers && DistanceSquared >= FarthestSquared))
		{
			if (!bPlayers || Instances.Num() >= Settings->MaxLiveEffects + 8)
			{
				Note(FString::Printf(TEXT("%s of %s dropped: %d effects are live"), FBSEffectsData::MomentWord(Moment), *Row->Id.ToString(), Instances.Num()));
				return nullptr;
			}
		}
		else
		{
			Instances.RemoveAtSwap(Farthest);
		}
	}

	FBSFxInstance& Instance = Instances.AddDefaulted_GetRef();
	Instance.Serial = NextSerial++;
	Instance.Row = Row;
	Instance.Moment = Moment;
	Instance.Source = Source;
	Instance.Target = Target;
	Instance.bPlayers = bPlayers;
	Instance.bLasting = IsLasting(Moment);
	Instance.Place = Place;
	Instance.Detail = (!bPlayers && DistanceSquared > FMath::Square(Settings->HalfDetailDistance)) ? 0.5f : 1.f;
	Instance.Random.Initialize(Instance.Serial * 7919 + 17);
	if (TargetPlace)
	{
		Instance.TargetPlace = *TargetPlace;
		Instance.bHasTargetPlace = true;
	}
	const AActor* SourceActor = Source ? Source->GetOwner() : nullptr;
	const FVector From = Source ? Source->GetUnitLocation() : Place;
	const FVector To = Target ? Target->GetUnitLocation() : (TargetPlace ? *TargetPlace : Place);
	Instance.Blow = (To - From).GetSafeNormal2D();
	if (Instance.Blow.IsNearlyZero())
	{
		Instance.Blow = SourceActor ? SourceActor->GetActorForwardVector().GetSafeNormal2D() : FVector::ForwardVector;
	}
	const FBSFxPart& Part = Row->Part(Moment);
	BeginNiagara(Instance);
	if (Instance.FxEntries.Num() == 0)
	{
		Instance.States.SetNum(Part.Layers.Num());
		if (!Instance.bLasting)
		{
			for (const FBSFxLayer& Layer : Part.Layers)
			{
				Instance.TotalLife = FMath::Max(Instance.TotalLife, Layer.At + SpanOf(Layer));
			}
		}
	}
	++Counters.Played[static_cast<int32>(Moment)];
	++Counters.PlayedTotal;
	Counters.PeakLive = FMath::Max(Counters.PeakLive, Instances.Num());
	Note(FString::Printf(TEXT("%s of %s%s%s%s (live %d)"), FBSEffectsData::MomentWord(Moment), *Row->Id.ToString(),
		Source ? TEXT(" by ") : TEXT(""), Source ? *Source->GetUnitName() : TEXT(""),
		Target && Target != Source ? *FString::Printf(TEXT(" at %s"), *Target->GetUnitName()) : TEXT(""), Instances.Num()));
	return &Instance;
}

FBSFxInstance* UBSEffectsSubsystem::FindLasting(const UBSCombatComponent* Source, FName RowId, EBSFxMoment Moment)
{
	// One that still lasts before one that is fading out: a state laid again while its last effect fades has two, and
	// whoever ends "the" effect must find the one that lasts (the other is ending already, and to end it does nothing).
	FBSFxInstance* Fading = nullptr;
	for (FBSFxInstance& Instance : Instances)
	{
		if (Instance.Moment == Moment && Instance.Source.Get() == Source && Instance.Row && Instance.Row->Id == RowId)
		{
			if (!Instance.bEnding)
			{
				return &Instance;
			}
			Fading = Fading ? Fading : &Instance;
		}
	}
	return Fading;
}

void UBSEffectsSubsystem::End(FBSFxInstance& Instance)
{
	if (!Instance.bEnding)
	{
		Instance.bEnding = true;
		Instance.EndAge = Instance.Age;
	}
}

bool UBSEffectsSubsystem::PlayAt(FName RowId, const FVector& Place, float Strength)
{
	FBSFxInstance* Instance = Begin(GetData().Find(RowId), EBSFxMoment::Impact, nullptr, nullptr, &Place);
	if (Instance)
	{
		Instance->Strength = Strength;
	}
	return Instance != nullptr;
}

bool UBSEffectsSubsystem::PlayMoment(FName RowId, EBSFxMoment Moment, UBSCombatComponent* Source, UBSCombatComponent* Target, const FVector* TargetPlace, float Seconds, float Strength,
	FName Tint)
{
	const FBSFxRow* Row = GetData().Find(RowId);
	NextTint = Tint;
	FBSFxInstance* Instance = Begin(Row, Moment, Source, Target, TargetPlace);
	NextTint = NAME_None;   // (Begin may give up before it reads it)
	if (!Instance)
	{
		return false;
	}
	Instance->Strength = Strength;
	if (Instance->bLasting)
	{
		// Played by hand nothing will end it: it ends itself.
		Instance->TotalLife = FMath::Max(Seconds, 0.05f);
	}
	if (Moment == EBSFxMoment::Swing)
	{
		Instance->Zero = HitMomentOf(Source, RowId, 0.f);
		Instance->TotalLife += Instance->Zero;
	}
	// Played by hand it shows on this frame: whoever plays it has seen its moment come (the demon's foot is down), and
	// the effects' own tick of this frame may be over: its systems would begin a frame late.
	if (Instance->FxEntries.Num() > 0)
	{
		AdvanceNiagara(*Instance, 0.f);
	}
	return true;
}

bool UBSEffectsSubsystem::FindShown(FName RowId, EBSFxMoment Moment, const UBSCombatComponent* Source, FVector& OutPlace, int32& OutSerial) const
{
	bool bFound = false;
	for (const FBSFxInstance& Instance : Instances)
	{
		if (!Instance.Row || Instance.Row->Id != RowId || Instance.Moment != Moment || Instance.Source.Get() != Source || (bFound && Instance.Serial < OutSerial))
		{
			continue;
		}
		// (With Niagara: a system of it has been spawned. With the flat pictures: its zero has come.)
		const bool bShown = Instance.FxEntries.Num() > 0 ? Instance.FxBegun != 0 : Instance.Age >= Instance.Zero;
		if (!bShown)
		{
			continue;
		}
		OutPlace = Instance.Place;
		for (const TWeakObjectPtr<UNiagaraComponent>& Fx : Instance.Fx)
		{
			if (const UNiagaraComponent* Component = Fx.Get())
			{
				OutPlace = Component->GetComponentLocation();
				break;
			}
		}
		OutSerial = Instance.Serial;
		bFound = true;
	}
	return bFound;
}

// ------------------------------------------------------------------------------------------------ one colour for a skill

FBSFxInstance* UBSEffectsSubsystem::BeginTinted(const FBSFxRow* Row, EBSFxMoment Moment, UBSCombatComponent* Source, UBSCombatComponent* Target, FName Tint)
{
	NextTint = Tint;
	FBSFxInstance* Instance = Begin(Row, Moment, Source, Target, nullptr);
	NextTint = NAME_None;   // (Begin may give up before it reads it)
	return Instance;
}

FName UBSEffectsSubsystem::TintOf(FName SkillId) const
{
	const FBSFxRowColour* Colour = RowColours.Find(SkillId);
	return Colour ? Colour->Family : FName();
}

bool UBSEffectsSubsystem::GivesState(FName SkillId, uint8 Bit) const
{
	const FBSFxRowColour* Colour = RowColours.Find(SkillId);
	return Colour && (Colour->Gives & Bit) != 0;
}

// ------------------------------------------------------------------------------------------------ where things are

bool UBSEffectsSubsystem::FindGround(const FVector& Near, FVector& OutPlace, FVector& OutNormal) const
{
	const UWorld* World = GetWorld();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSEffectsGround), false);
	// Only what stands still is ground: a trace by channel stops on the capsule of whoever stands there (a ring meant
	// for the ground under a boar lay on its back, and one under the hero hung at his waist).
	if (World && World->LineTraceSingleByObjectType(Hit, Near + FVector(0.f, 0.f, 120.f), Near - FVector(0.f, 0.f, 500.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		OutPlace = Hit.ImpactPoint;
		OutNormal = Hit.ImpactNormal;
		return true;
	}
	OutPlace = Near;
	OutNormal = FVector::UpVector;
	return false;
}

bool UBSEffectsSubsystem::ResolveGear(FBSFxInstance& Instance, UBSCombatComponent* Unit, bool bMain, EBSFxPoint Point, FVector& OutPlace)
{
	return ResolveGearPoint(bMain ? Instance.MainGear : Instance.OffGear, Unit, bMain, Point, OutPlace);
}

bool UBSEffectsSubsystem::ResolveGearPoint(FBSFxGear& Gear, UBSCombatComponent* Unit, bool bMain, EBSFxPoint Point, FVector& OutPlace)
{
	if (!Gear.bLooked)
	{
		Gear.bLooked = true;
		AActor* Body = Unit ? Unit->GetOwner() : nullptr;
		const IBSHeroPawn* Hero = Cast<IBSHeroPawn>(Body);
		FBSCarriedPiece Carried;
		if (Hero && Hero->GetCarriedPiece(bMain ? EBSGearSlot::MainHand : EBSGearSlot::OffHand, Carried) && Carried.Mesh)
		{
			TInlineComponentArray<UStaticMeshComponent*> Pieces(Body);
			for (UStaticMeshComponent* Piece : Pieces)
			{
				if (Piece && Piece->GetStaticMesh() == Carried.Mesh && Piece->GetAttachSocketName() == Carried.Socket)
				{
					// The piece's long axis is the blade, the shaft, the bow's stave; its origin is where the hand holds it.
					const FBox Box = Carried.Mesh->GetBoundingBox();
					const FVector Size = Box.GetSize();
					const int32 Axis = Size.X >= Size.Y && Size.X >= Size.Z ? 0 : (Size.Y >= Size.Z ? 1 : 2);
					const FVector Centre = Box.GetCenter();
					FVector Low = Centre;
					FVector High = Centre;
					Low[Axis] = Box.Min[Axis];
					High[Axis] = Box.Max[Axis];
					const bool bHighIsFar = FMath::Abs(Box.Max[Axis]) >= FMath::Abs(Box.Min[Axis]);
					Gear.Piece = Piece;
					Gear.Tip = bHighIsFar ? High : Low;
					Gear.Butt = bHighIsFar ? Low : High;
					Gear.Grip = Centre;
					Gear.Grip[Axis] = 0.0;
					// A shield's face: the box's front (+X) at the middle of its height and width, so an effect on the face
					// sits on each shield's own, whatever its size and shape (shields-001).
					Gear.Face = FVector(Box.Max.X, Centre.Y, Centre.Z);
					const FTransform& World = Piece->GetComponentTransform();
					Gear.TopEnd = World.TransformPosition(Gear.Tip).Z >= World.TransformPosition(Gear.Butt).Z ? 0 : 1;
					break;
				}
			}
		}
	}
	const UStaticMeshComponent* Piece = Gear.Piece.Get();
	if (!Piece)
	{
		return false;
	}
	const FTransform& World = Piece->GetComponentTransform();
	switch (Point)
	{
	case EBSFxPoint::MainTip:
	case EBSFxPoint::OffTip:
		OutPlace = World.TransformPosition(Gear.Tip);
		break;
	case EBSFxPoint::MainTop:
		OutPlace = World.TransformPosition(Gear.TopEnd == 0 ? Gear.Tip : Gear.Butt);
		break;
	case EBSFxPoint::OffFace:
		OutPlace = World.TransformPosition(Gear.Face);
		break;
	default:
		OutPlace = World.TransformPosition(Gear.Grip);
		break;
	}
	return true;
}

bool UBSEffectsSubsystem::ResolveAnchor(FBSFxInstance& Instance, const FBSFxAnchor& Anchor, FVector& OutPlace)
{
	if (Anchor.Who == EBSFxWho::Mover)
	{
		OutPlace = Instance.MoverPlace;
		return true;
	}
	UBSCombatComponent* Unit = Anchor.Who == EBSFxWho::Source ? Instance.Source.Get() : Instance.Target.Get();
	if (!Unit)
	{
		if (Anchor.Who == EBSFxWho::Target && Instance.bHasTargetPlace)
		{
			OutPlace = Instance.TargetPlace;
			if (Anchor.Point == EBSFxPoint::Feet)
			{
				FVector Normal;
				FindGround(Instance.TargetPlace, OutPlace, Normal);
			}
			if (!Anchor.Offset.IsZero())
			{
				// No body to ask which way it faces: forward is the way the blow goes.
				OutPlace += Instance.Blow.ToOrientationQuat().RotateVector(Anchor.Offset);
			}
			return true;
		}
		return false;
	}
	const AActor* Owner = Unit->GetOwner();
	if (!Owner)
	{
		return false;
	}
	const ACharacter* Body = Cast<ACharacter>(Owner);
	const float HalfHeight = Body ? Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	const float Radius = Body ? Body->GetCapsuleComponent()->GetScaledCapsuleRadius() : 40.f;
	const FVector Middle = Owner->GetActorLocation();
	switch (Anchor.Point)
	{
	case EBSFxPoint::Feet:
		OutPlace = Middle - FVector(0.f, 0.f, HalfHeight);
		break;
	case EBSFxPoint::Head:
		OutPlace = Middle + FVector(0.f, 0.f, HalfHeight * 0.8f);
		break;
	case EBSFxPoint::Front:
		OutPlace = Middle + Owner->GetActorForwardVector() * Radius;
		break;
	case EBSFxPoint::Struck:
	{
		// On the side the blow comes from, and drawn out of the body towards the camera: a flash inside a boar's
		// shoulders is hidden by them (a body is wider than its capsule).
		const FVector ToCamera = (CameraPlace - Middle).GetSafeNormal2D();
		OutPlace = Middle - Instance.Blow * (Radius * 0.6f) + ToCamera * (FMath::Max(Radius, 45.f) * 1.1f) + FVector(0.f, 0.f, HalfHeight * 0.15f);
		break;
	}
	case EBSFxPoint::MainTip:
	case EBSFxPoint::MainTop:
	case EBSFxPoint::MainGrip:
		if (!ResolveGear(Instance, Unit, true, Anchor.Point, OutPlace))
		{
			// Nothing in the hand (a creature, a hero with no gear yet): a point before the chest.
			OutPlace = Middle + Owner->GetActorForwardVector() * (Radius + 25.f) + FVector(0.f, 0.f, HalfHeight * 0.3f);
		}
		break;
	case EBSFxPoint::OffTip:
	case EBSFxPoint::OffGrip:
	case EBSFxPoint::OffFace:
		if (!ResolveGear(Instance, Unit, false, Anchor.Point, OutPlace))
		{
			OutPlace = Middle + Owner->GetActorForwardVector() * (Radius + 25.f) + FVector(0.f, 0.f, HalfHeight * 0.3f);
		}
		break;
	case EBSFxPoint::Socket:
		if (Body && Body->GetMesh() && Body->GetMesh()->DoesSocketExist(Anchor.Socket))
		{
			OutPlace = Body->GetMesh()->GetSocketLocation(Anchor.Socket);
		}
		else
		{
			OutPlace = Middle;
		}
		break;
	default:
		OutPlace = Middle;
		break;
	}
	if (!Anchor.Offset.IsZero())
	{
		OutPlace += Owner->GetActorQuat().RotateVector(Anchor.Offset);
	}
	return true;
}

FString UBSEffectsSubsystem::DescribeGear(UBSCombatComponent* Unit)
{
	FBSFxInstance Probe;
	Probe.Source = Unit;
	FVector Grip;
	FVector Tip;
	FVector Top;
	if (!Unit || !ResolveGear(Probe, Unit, true, EBSFxPoint::MainGrip, Grip))
	{
		return TEXT("nothing in the main hand: effects fall back to a point before the chest");
	}
	ResolveGear(Probe, Unit, true, EBSFxPoint::MainTip, Tip);
	ResolveGear(Probe, Unit, true, EBSFxPoint::MainTop, Top);
	const FVector Middle = Unit->GetUnitLocation();
	const UStaticMeshComponent* Piece = Probe.MainGear.Piece.Get();
	return FString::Printf(TEXT("main=%s on %s | grip to tip %.0f cm | from the body's middle: grip %s, tip %s, top %s"),
		Piece && Piece->GetStaticMesh() ? *Piece->GetStaticMesh()->GetName() : TEXT("?"), Piece ? *Piece->GetAttachSocketName().ToString() : TEXT("?"),
		FVector::Dist(Grip, Tip), *(Grip - Middle).ToCompactString(), *(Tip - Middle).ToCompactString(), *(Top - Middle).ToCompactString());
}

FBSFxStyle UBSEffectsSubsystem::MakeStyle(const FBSFxInstance& Instance, const FBSFxLayer& Layer, float Alpha, float Erode) const
{
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	FBSFxStyle Style;
	Style.Tint = Layer.bOwnTint ? Layer.OwnTint : Instance.Row->Colour(Layer.TintKey);
	Style.Alpha = Alpha;
	Style.Glow = Layer.Glow * Settings->GlowScale;
	Style.Core = Layer.Core;
	Style.Solid = Layer.Solid;
	Style.Shade = Layer.Shade * Settings->ShadeScale;
	Style.Erode = Erode;
	return Style;
}

// ------------------------------------------------------------------------------------------------ one step

void UBSEffectsSubsystem::StepCrumbs(FBSFxInstance& Instance, const FBSFxLayer& Layer, FBSFxLayerState& State, float Local, float DeltaTime, bool bEmitting)
{
	if (Local >= 0.f && bEmitting)
	{
		int32 Bursts = 0;
		while (Local >= State.NextEmit && Bursts < 3)
		{
			++Bursts;
			State.NextEmit = Layer.Every > 0.f ? State.NextEmit + Layer.Every : BIG_NUMBER;
			FVector Anchor;
			if (!ResolveAnchor(Instance, Layer.Anchor, Anchor))
			{
				continue;
			}
			const int32 Number = FMath::Max(FMath::RoundToInt(Layer.Count * Instance.Detail), 1);
			const float HalfAngle = FMath::DegreesToRadians(FMath::Clamp(Layer.Spread, 0.f, 180.f));
			for (int32 Index = 0; Index < Number && State.Crumbs.Num() < 48; ++Index)
			{
				FVector Way;
				switch (Layer.Throw)
				{
				case EBSFxThrow::Up: Way = Instance.Random.VRandCone(FVector::UpVector, HalfAngle); break;
				case EBSFxThrow::Away: Way = Instance.Random.VRandCone(Instance.Blow, HalfAngle); break;
				case EBSFxThrow::Back: Way = Instance.Random.VRandCone((-Instance.Blow + FVector(0.f, 0.f, 0.45f)).GetSafeNormal(), HalfAngle); break;
				case EBSFxThrow::Ring:
				{
					const float Angle = Instance.Random.FRandRange(0.f, UE_TWO_PI);
					Way = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.12f).GetSafeNormal();
					break;
				}
				case EBSFxThrow::Behind:
				{
					FVector Back = -State.AnchorVelocity.GetSafeNormal2D();
					if (Back.IsNearlyZero())
					{
						Back = -Instance.Blow;
					}
					Way = Instance.Random.VRandCone((Back + FVector(0.f, 0.f, 0.5f)).GetSafeNormal(), HalfAngle);
					break;
				}
				default: Way = Instance.Random.VRand(); break;
				}
				FBSFxCrumb& Crumb = State.Crumbs.AddDefaulted_GetRef();
				Crumb.Life = Instance.Random.FRandRange(Layer.Life, Layer.LifeMax);
				Crumb.Roll = Instance.Random.FRandRange(0.f, UE_TWO_PI);
				Crumb.Spin = FMath::DegreesToRadians(Layer.Spin) * (Instance.Random.FRand() < 0.5f ? -1.f : 1.f);
				Crumb.SizeScale = Instance.Random.FRandRange(0.75f, 1.25f) * Instance.Strength;
				if (Layer.bInward)
				{
					// It begins on the radius and is at the anchor when its life is over.
					Crumb.Place = Way * Layer.Radius;
					Crumb.Velocity = -Way * (Layer.Radius / FMath::Max(Crumb.Life, 0.01f));
				}
				else
				{
					Crumb.Place = Layer.Radius > 0.f ? Instance.Random.VRand() * Instance.Random.FRandRange(0.f, Layer.Radius) : FVector::ZeroVector;
					Crumb.Velocity = Way * Instance.Random.FRandRange(Layer.Speed.X, Layer.Speed.Y);
				}
				if (!Layer.bFollow)
				{
					Crumb.Place += Anchor;
				}
			}
		}
	}
	const float Keep = FMath::Exp(-Layer.Drag * DeltaTime);
	for (int32 Index = State.Crumbs.Num() - 1; Index >= 0; --Index)
	{
		FBSFxCrumb& Crumb = State.Crumbs[Index];
		Crumb.Age += DeltaTime;
		if (Crumb.Age >= Crumb.Life)
		{
			State.Crumbs.RemoveAtSwap(Index, EAllowShrinking::No);
			continue;
		}
		if (!Layer.bInward)
		{
			Crumb.Velocity.Z += Layer.Gravity * DeltaTime;
			Crumb.Velocity *= Keep;
		}
		Crumb.Place += Crumb.Velocity * DeltaTime;
		Crumb.Roll += Crumb.Spin * DeltaTime;
	}
}

bool UBSEffectsSubsystem::Advance(FBSFxInstance& Instance, float DeltaTime)
{
	if (!Instance.Row)
	{
		return false;
	}
	// A new instance's first step is one frame of thirty a second at most. The frame before it was begun is not its
	// age: after a long frame (a place streamed in) a state's ring with a short life was over before it ever showed,
	// which the hard places test of ground-001 found as an effect cast and not measured.
	Instance.Age += Instance.Age <= 0.f ? FMath::Min(DeltaTime, 1.f / 30.f) : DeltaTime;
	const FBSFxRow& Row = *Instance.Row;
	const FBSFxPart& Part = Row.Part(Instance.Moment);

	if (Instance.Moment == EBSFxMoment::Travel && Instance.bFree)
	{
		// A flyer of the effects' own (an arrow of a fan that combat sent at nobody): a straight way to the ground.
		const float Share = FMath::Clamp(Instance.Age / FMath::Max(Instance.FreeSeconds, 0.01f), 0.f, 1.f);
		const FVector Seen = FMath::Lerp(Instance.FreeFrom, Instance.FreeTo, Share) + FVector(0.f, 0.f, Row.TravelArc * 4.f * Share * (1.f - Share));
		const FVector Step = Seen - Instance.MoverPlace;
		if (Step.SizeSquared() > 1.f)
		{
			Instance.MoverWay = Step.GetSafeNormal();
		}
		Instance.MoverPlace = Seen;
		Instance.Place = Seen;
		if (Share >= 1.f && !Instance.bEnding)
		{
			End(Instance);
			FBSFxDeferred& Landed = Deferred.AddDefaulted_GetRef();
			Landed.RowId = Row.Id;
			Landed.Place = Instance.FreeTo;
			Landed.Strength = 0.75f;
		}
	}
	else if (Instance.Moment == EBSFxMoment::Travel)
	{
		if (const AActor* Flyer = Instance.Mover.Get())
		{
			const FVector Actual = Flyer->GetActorLocation();
			const UBSCombatComponent* Target = Instance.Target.Get();
			const FVector Goal = Target ? Target->GetUnitLocation() : Actual;
			const float Share = Instance.MoverStartDistance > 1.f ? FMath::Clamp(1.f - static_cast<float>(FVector::Dist(Actual, Goal)) / Instance.MoverStartDistance, 0.f, 1.f) : 1.f;
			const float Joined = Row.TravelBlend > 0.f ? FMath::Clamp(Instance.Age / Row.TravelBlend, 0.f, 1.f) : 1.f;
			const FVector Seen = Actual + Instance.MoverStartOffset * (1.f - Joined) + FVector(0.f, 0.f, Row.TravelArc * 4.f * Share * (1.f - Share));
			const FVector Step = Seen - Instance.MoverPlace;
			if (Step.SizeSquared() > 1.f)
			{
				Instance.MoverWay = Step.GetSafeNormal();
			}
			Instance.MoverPlace = Seen;
			Instance.Place = Seen;
		}
		else if (!Instance.bEnding)
		{
			// It arrived (or its target died under it): combat took the dart away.
			End(Instance);
		}
	}
	else if (Instance.bLasting)
	{
		const UBSCombatComponent* Source = Instance.Source.Get();
		if (Instance.Moment == EBSFxMoment::Ground)
		{
			// A circle on the ground stays where it was laid, whatever becomes of who laid it.
		}
		else if (!Source || Source->IsDead())
		{
			End(Instance);
		}
		else
		{
			Instance.Place = Source->GetUnitLocation();
		}
		// One played by hand has nobody to end it.
		if (Instance.TotalLife > 0.f && Instance.Age >= Instance.TotalLife)
		{
			End(Instance);
		}
	}

	if (Instance.FxEntries.Num() > 0)
	{
		// Its Niagara systems play: none of the row's flat pictures is stepped or drawn.
		return AdvanceNiagara(Instance, DeltaTime);
	}

	bool bAnythingLeft = false;
	for (int32 Index = 0; Index < Part.Layers.Num(); ++Index)
	{
		const FBSFxLayer& Layer = Part.Layers[Index];
		FBSFxLayerState& State = Instance.States[Index];
		const float Local = Instance.Age - Instance.Zero - Layer.At;

		// Where its anchor is now, and how fast that moves (dust is kicked up behind a runner).
		if (Local >= 0.f && (Layer.bFollow || Layer.bHasLift || !State.bPlaced || Layer.Kind == EBSFxKind::Tail || Layer.Kind == EBSFxKind::Shaft
			|| (Layer.Kind == EBSFxKind::Crumbs && Layer.Every > 0.f)))
		{
			FVector Anchor = FVector::ZeroVector;
			// What falls, falls to where its anchor was when it began: a body that walks on does not drag it along.
			const bool bKeep = Layer.bHasLift && !Layer.bFollow && State.bPlaced;
			if (bKeep ? true : ResolveAnchor(Instance, Layer.Anchor, Anchor))
			{
				if (Layer.bHasLift)
				{
					if (bKeep)
					{
						Anchor = State.Foot;
					}
					State.Foot = Anchor;
					Anchor.Z += LiftOf(Layer, Local);
				}
				if (State.bHasLastAnchor && DeltaTime > UE_SMALL_NUMBER)
				{
					State.AnchorVelocity = (Anchor - State.LastAnchor) / DeltaTime;
				}
				State.LastAnchor = Anchor;
				State.bHasLastAnchor = true;
				if (!State.bPlaced || Layer.bFollow || Layer.bHasLift)
				{
					State.Place = Anchor;
					State.Normal = FVector::UpVector;
					if (Layer.Kind == EBSFxKind::Ground && !Layer.bFlat)
					{
						FindGround(Anchor, State.Place, State.Normal);
					}
					if (!State.bPlaced)
					{
						State.Roll = FMath::DegreesToRadians(Layer.Roll + Layer.RollStep * Instance.HitIndex) + (Layer.bRollRandom ? Instance.Random.FRandRange(0.f, UE_TWO_PI) : 0.f);
					}
					State.bPlaced = true;
				}
			}
		}

		switch (Layer.Kind)
		{
		case EBSFxKind::Crumbs:
		{
			const bool bEmitting = Instance.bLasting ? !Instance.bEnding : (Layer.Every <= 0.f || Local <= Layer.Life);
			StepCrumbs(Instance, Layer, State, Local, DeltaTime, bEmitting);
			bAnythingLeft |= State.Crumbs.Num() > 0;
			break;
		}
		case EBSFxKind::Trail:
		{
			// The blade's sweep is recorded about the blow, in the swinger's own space: the arc turns and walks with him.
			const float About = Instance.Age - Instance.Zero;
			const UBSCombatComponent* Source = Instance.Source.Get();
			const AActor* Owner = Source ? Source->GetOwner() : nullptr;
			if (Owner && About >= Layer.Window.X && About <= Layer.Window.Y)
			{
				FVector Grip;
				FVector Tip;
				if (ResolveAnchor(Instance, Layer.Anchor, Grip) && ResolveAnchor(Instance, Layer.To, Tip))
				{
					// A new column a hundred times a second at most; between two, the newest one goes with the blade, so
					// the strip's bright edge is always where the blade is, at any frame rate.
					const bool bNew = State.Columns.Num() < 2 || (About >= State.NextRecord && State.Columns.Num() < 40);
					if (bNew)
					{
						State.Columns.AddDefaulted();
						State.NextRecord = About + 0.01f;
					}
					const FTransform& Space = Owner->GetActorTransform();
					FBSFxColumn& Column = State.Columns.Last();
					Column.Base = Space.InverseTransformPosition(Grip + (Tip - Grip) * Layer.Inner);
					Column.Tip = Space.InverseTransformPosition(Grip + (Tip - Grip) * Layer.Reach);
					Column.Born = Instance.Age;
				}
			}
			break;
		}
		case EBSFxKind::Tail:
		{
			if (State.bHasLastAnchor && !Instance.bEnding)
			{
				FBSFxColumn& Column = State.Columns.AddDefaulted_GetRef();
				Column.Base = State.LastAnchor;
				Column.Born = Instance.Age;
			}
			while (State.Columns.Num() > 1 && Instance.Age - State.Columns[1].Born >= Layer.LengthSeconds)
			{
				State.Columns.RemoveAt(0, 1, EAllowShrinking::No);
			}
			break;
		}
		default:
			break;
		}
	}

	if (Instance.bLasting)
	{
		float LongestFade = 0.05f;
		for (const FBSFxLayer& Layer : Part.Layers)
		{
			LongestFade = FMath::Max(LongestFade, Layer.FadeOut);
		}
		return !(Instance.bEnding && Instance.Age - Instance.EndAge > LongestFade && !bAnythingLeft);
	}
	return Instance.Age < Instance.TotalLife || bAnythingLeft;
}

// ------------------------------------------------------------------------------------------------ drawing

void UBSEffectsSubsystem::Draw(FBSFxInstance& Instance, int32 Pass)
{
	const FBSFxPart& Part = Instance.Row->Part(Instance.Moment);
	for (int32 Index = 0; Index < Part.Layers.Num(); ++Index)
	{
		const bool bOnGround = Part.Layers[Index].Kind == EBSFxKind::Ground;
		if (bOnGround == (Pass == 0))
		{
			DrawLayer(Instance, Part.Layers[Index], Instance.States[Index], Pass);
		}
	}
}

void UBSEffectsSubsystem::DrawLayer(FBSFxInstance& Instance, const FBSFxLayer& Layer, FBSFxLayerState& State, int32 Pass)
{
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	const int32 Budget = Settings->MaxQuadsPerEffect;
	const int32 Before = Sheet.GetQuadsThisFrame();
	if (Instance.QuadsThisFrame >= Budget)
	{
		return;
	}
	FBSFxCell Cell;
	Atlas.FindCell(Layer.Cell, Cell);
	const float Local = Instance.Age - Instance.Zero - Layer.At;

	// The layer's own fade and its share of the way from its first size to its last.
	float Fade = 0.f;
	float Share = 0.f;
	if (Local >= 0.f)
	{
		if (Instance.bLasting)
		{
			Share = Layer.FadeIn > 0.f ? FMath::Clamp(Local / Layer.FadeIn, 0.f, 1.f) : 1.f;
			Fade = Share;
			if (Instance.bEnding)
			{
				Fade *= 1.f - FMath::Clamp((Instance.Age - Instance.EndAge) / FMath::Max(Layer.FadeOut, 0.01f), 0.f, 1.f);
			}
		}
		else if (Local <= Layer.Life)
		{
			const float Out = Layer.FadeOut < 0.f ? Layer.Life * 0.6f : Layer.FadeOut;
			Share = Local / Layer.Life;
			Fade = Layer.FadeIn > 0.f ? FMath::Min(Local / Layer.FadeIn, 1.f) : 1.f;
			if (Out > 0.f && Local > Layer.Life - Out)
			{
				Fade *= (Layer.Life - Local) / Out;
			}
		}
	}
	const float Eased = 1.f - FMath::Square(1.f - Share);
	float Size = FMath::Lerp(Layer.Size.X, Layer.Size.Y, Eased) * Instance.Strength;
	if (Layer.Pulse.X != 0.f)
	{
		Size *= 1.f + Layer.Pulse.X * FMath::Sin(Local * Layer.Pulse.Y * UE_TWO_PI);
	}
	const float Erode = FMath::Lerp(Layer.Erode.X, Layer.Erode.Y, Share);

	switch (Layer.Kind)
	{
	case EBSFxKind::Sprite:
	{
		if (Fade <= 0.f || !State.bPlaced)
		{
			break;
		}
		const FBSFxStyle Style = MakeStyle(Instance, Layer, Fade, Erode);
		if (Layer.bAlongBlow)
		{
			FVector Way = Instance.Blow;
			if (Layer.bOnScreen)
			{
				// The blow's line with what runs along the line of sight taken out: what the camera sees of it, made whole.
				const FVector Sight = (State.Place - CameraPlace).GetSafeNormal();
				FVector Seen = Way - Sight * FVector::DotProduct(Way, Sight);
				if (!Seen.Normalize(0.02f))
				{
					Seen = (FVector::UpVector - Sight * Sight.Z).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
				}
				Way = Seen;
			}
			Sheet.AddAxisQuad(State.Place - Way * (Size * 0.5f), State.Place + Way * (Size * 0.5f), Size * 0.5f * Layer.Aspect, Cell, Style);
		}
		else if (Layer.Cross > 0)
		{
			// Upright cards crossed about the world's up, fixed in the world and turning slowly: seen from any side one
			// of them is broad, and the faces of the shape (lit, half lit, dark) pass as it turns.
			const float Turn = State.Roll + FMath::DegreesToRadians(Layer.Spin) * Local;
			const FVector Up(0.0, 0.0, Size * 0.5f * Layer.Aspect);
			for (int32 Card = 0; Card < Layer.Cross && Card < 4; ++Card)
			{
				float Sin = 0.f;
				float Cos = 1.f;
				FMath::SinCos(&Sin, &Cos, Turn + Card * UE_PI / Layer.Cross);
				const FVector Side = FVector(Cos, Sin, 0.0) * (Size * 0.5f);
				const FVector Corners[4] = { State.Place - Side + Up, State.Place + Side + Up, State.Place + Side - Up, State.Place - Side - Up };
				Sheet.AddQuad(Corners, Cell, Style);
			}
		}
		else if (Layer.bUpright)
		{
			AddUpright(State.Place + FVector(0.0, 0.0, Size * 0.5f * Layer.Aspect * Layer.Foot), Size * 0.5f, Size * 0.5f * Layer.Aspect, Cell, Style);
		}
		else
		{
			Sheet.AddBillboard(State.Place, Size * 0.5f, Size * 0.5f * Layer.Aspect, State.Roll + FMath::DegreesToRadians(Layer.Spin) * Local, Cell, Style);
		}
		break;
	}
	case EBSFxKind::Ground:
	{
		if (Fade <= 0.f || !State.bPlaced)
		{
			break;
		}
		float Turn = State.Roll + FMath::DegreesToRadians(Layer.Spin) * Local;
		if (Layer.bHeading)
		{
			// The shape's width lies along the way its source faces: the arc before a creature that is about to strike.
			const UBSCombatComponent* Unit = Instance.Source.Get();
			const AActor* Owner = Unit ? Unit->GetOwner() : nullptr;
			const FVector Facing = Owner ? Owner->GetActorForwardVector() : Instance.Blow;
			Turn += FMath::Atan2(static_cast<float>(Facing.Y), static_cast<float>(Facing.X));
		}
		if (Layer.bFlat)
		{
			// Flat where its anchor is (a ring on a water's surface): nothing to project onto.
			Sheet.AddSurfaceQuad(State.Place + State.Normal * Settings->GroundLift, State.Normal, Size * 0.5f, Turn, Cell, MakeStyle(Instance, Layer, Fade, Erode));
		}
		else
		{
			// ground-001: projected onto the ground it was found on (BSEffectsGround.cpp).
			// (Its key and its largest size: what the ground under it asks is kept by the key and asked for the picture at
			// its largest; the probe measures each picture once, at its largest.)
			const int32 Index = static_cast<int32>(&State - Instance.States.GetData());
			const float Largest = FMath::Max(Layer.Size.X, Layer.Size.Y) * Instance.Strength * 0.5f;
			if (bGroundProbe)
			{
				const FString What = FString::Printf(TEXT("%s | %s | the sheet's %s"), Instance.Row ? *Instance.Row->Id.ToString() : TEXT("?"), FBSEffectsData::MomentWord(Instance.Moment), *Layer.Cell.ToString());
				AddGroundPicture(State.Place, State.Normal, Size * 0.5f, Turn, Cell, MakeStyle(Instance, Layer, Fade, Erode), Largest, Instance.Serial * 64 + Index + 1, &What);
			}
			else
			{
				AddGroundPicture(State.Place, State.Normal, Size * 0.5f, Turn, Cell, MakeStyle(Instance, Layer, Fade, Erode), Largest, Instance.Serial * 64 + Index + 1);
			}
		}
		break;
	}
	case EBSFxKind::Span:
	{
		FVector From;
		FVector To;
		if (Fade > 0.f && ResolveAnchor(Instance, Layer.Anchor, From) && ResolveAnchor(Instance, Layer.To, To) && FVector::DistSquared(From, To) > 100.0)
		{
			Sheet.AddAxisQuad(From, To, Layer.Width * 0.5f, Cell, MakeStyle(Instance, Layer, Fade, Erode));
		}
		break;
	}
	case EBSFxKind::Crumbs:
	{
		float LayerFade = 1.f;
		if (Instance.bLasting && Instance.bEnding && Layer.bFollow)
		{
			LayerFade = 1.f - FMath::Clamp((Instance.Age - Instance.EndAge) / FMath::Max(Layer.FadeOut, 0.01f), 0.f, 1.f);
		}
		for (const FBSFxCrumb& Crumb : State.Crumbs)
		{
			if (Instance.QuadsThisFrame + (Sheet.GetQuadsThisFrame() - Before) >= Budget)
			{
				break;
			}
			const float Lived = Crumb.Age / Crumb.Life;
			const float Alpha = FMath::Min(Lived / 0.1f, 1.f) * (Lived > 0.5f ? (1.f - Lived) / 0.5f : 1.f) * LayerFade;
			const float CrumbSize = FMath::Lerp(Layer.Size.X, Layer.Size.Y, Lived) * Crumb.SizeScale;
			const FVector Place = Layer.bFollow ? State.Place + Crumb.Place : Crumb.Place;
			const FBSFxStyle Style = MakeStyle(Instance, Layer, Alpha, FMath::Lerp(Layer.Erode.X, Layer.Erode.Y, Lived));
			if (Layer.Stretch > 0.f)
			{
				FVector Back = Crumb.Velocity * Layer.Stretch;
				if (Back.SizeSquared() < FMath::Square(CrumbSize))
				{
					Back = Crumb.Velocity.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * CrumbSize;
				}
				Sheet.AddAxisQuad(Place - Back, Place, CrumbSize * 0.5f, Cell, Style);
			}
			else
			{
				Sheet.AddBillboard(Place, CrumbSize * 0.5f, CrumbSize * 0.5f * Layer.Aspect, Crumb.Roll, Cell, Style);
			}
		}
		break;
	}
	case EBSFxKind::Trail:
	{
		const int32 Number = State.Columns.Num();
		const UBSCombatComponent* Source = Instance.Source.Get();
		const AActor* Owner = Source ? Source->GetOwner() : nullptr;
		if (Number < 2 || !Owner)
		{
			break;
		}
		const FTransform& Space = Owner->GetActorTransform();
		const FBSFxStyle Style = MakeStyle(Instance, Layer, 1.f, Erode);
		// Between two recorded moments the sweep is rounded, so a slow frame does not draw a corner into the arc.
		const int32 Steps = FMath::Clamp(24 / (Number - 1), 1, 4);
		FVector LastBase = FVector::ZeroVector;
		FVector LastTip = FVector::ZeroVector;
		float LastLeft = 0.f;
		bool bHasLast = false;
		for (int32 Index = 0; Index < Number - 1; ++Index)
		{
			const FBSFxColumn& C0 = State.Columns[FMath::Max(Index - 1, 0)];
			const FBSFxColumn& C1 = State.Columns[Index];
			const FBSFxColumn& C2 = State.Columns[Index + 1];
			const FBSFxColumn& C3 = State.Columns[FMath::Min(Index + 2, Number - 1)];
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				if (Step == 0 && bHasLast)
				{
					continue;
				}
				const float T = static_cast<float>(Step) / static_cast<float>(Steps);
				const FVector Base = Space.TransformPosition(CatmullRom(C0.Base, C1.Base, C2.Base, C3.Base, T));
				const FVector Tip = Space.TransformPosition(CatmullRom(C0.Tip, C1.Tip, C2.Tip, C3.Tip, T));
				const float Born = FMath::Lerp(C1.Born, C2.Born, T);
				// 1 where the blade is now, 0 where the strip has lived its life.
				const float Left = FMath::Clamp(1.f - (Instance.Age - Born) / Layer.Life, 0.f, 1.f);
				if (bHasLast && (Left > 0.f || LastLeft > 0.f) && Instance.QuadsThisFrame + (Sheet.GetQuadsThisFrame() - Before) < Budget)
				{
					const FVector Corners[4] = { LastTip, Tip, Base, LastBase };
					const float U0 = 0.03f + 0.94f * LastLeft;
					const float U1 = 0.03f + 0.94f * Left;
					const FVector2f UV[4] = { FVector2f(U0, 0.f), FVector2f(U1, 0.f), FVector2f(U1, 1.f), FVector2f(U0, 1.f) };
					const float A0 = FMath::Sqrt(LastLeft);
					const float A1 = FMath::Sqrt(Left);
					const float Alpha[4] = { A0, A1, A1, A0 };
					Sheet.AddQuadFree(Corners, UV, Alpha, Cell, Style);
				}
				LastBase = Base;
				LastTip = Tip;
				LastLeft = Left;
				bHasLast = true;
			}
		}
		break;
	}
	case EBSFxKind::Shaft:
	{
		if (Fade <= 0.f || !State.bHasLastAnchor)
		{
			break;
		}
		FVector Way = Layer.Anchor.Who == EBSFxWho::Mover ? Instance.MoverWay : State.AnchorVelocity.GetSafeNormal();
		if (Way.IsNearlyZero())
		{
			Way = Instance.Blow;
		}
		const float Half = Layer.Length * 0.5f * Instance.Strength;
		Sheet.AddAxisQuad(State.LastAnchor - Way * Half, State.LastAnchor + Way * Half, Layer.Width * 0.5f * Instance.Strength, Cell, MakeStyle(Instance, Layer, Fade, Erode));
		break;
	}
	case EBSFxKind::Tail:
	{
		if (Fade <= 0.f || State.Columns.Num() < 1 || !State.bHasLastAnchor)
		{
			break;
		}
		const FVector Head = State.LastAnchor;
		const FVector Oldest = State.Columns[0].Base;
		if (FVector::DistSquared(Head, Oldest) > 4.f)
		{
			Sheet.AddAxisQuad(Oldest, Head, Layer.Width * 0.5f * Instance.Strength, Cell, MakeStyle(Instance, Layer, Fade, Erode));
		}
		break;
	}
	default:
		break;
	}
	Instance.QuadsThisFrame += Sheet.GetQuadsThisFrame() - Before;
}
