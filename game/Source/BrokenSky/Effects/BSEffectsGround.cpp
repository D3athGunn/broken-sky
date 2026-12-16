// What lies on the ground.
//
// The cause. A ring under a unit was ONE flat plane: the ground was asked for at one point under the unit's middle, the
// plane was tilted to the ground's normal there (one triangle's) and lifted 1 to 4 centimetres. A ring is 2 to 15 m
// wide. Ground that bends by more than that lift within the ring is above the plane somewhere: a hollow or a hump of
// the Riftway's road (its ruts are drawn by its material and have no height; its surface still rolls), a slope that
// bends, a step, a rock, a bank. A normal one degree off hides half of a ring 3.4 m wide. And the materials' soft
// fade against what is behind them (6 cm for a mesh) takes more away wherever the plane is close over the ground.
//
// The way, one for all. A flat picture under or round a unit is PROJECTED onto the ground by a deferred decal:
//   - Niagara's flat pictures (a Plane or a Ring of a system that stands on the ground): the decal renderer, a box that
//     is the particle's own (Tools/VFX/niagara_fx.py, "pictures on the ground"). The system stands level at the ground
//     point; the game says how its pictures are drawn with User.Decal, User.Flat and User.Size (SetGroundMode);
//   - the sheet's flat pictures (the ring of a level gained, a quest's ring, a landing's dust ring, a skid's scuff):
//     a small pool of decal components with the sheet's own picture (M_VFX_SheetDecal; AddGroundPicture). Both of
//     the sheet's users ask for them: an effect's instance (BSEffectsPlay.cpp, Draw) and the world's loose pieces
//     (BSEffectsWorld.cpp, DrawMotes: the dust ring of a landing and a mount's skid were still flat quads until the
//     last runs of ground-001 found them without a line of the probe).
// A decal's box is as deep as the ground under the picture asks, and no deeper (GroundDepth): the game walks the
// ground outwards from the picture's middle and sets the box's depth itself (User.Depth for a Niagara system, the
// decal's size for one of the sheet's). So a ring 16 m wide lies whole on a long flight of stairs, and on level
// ground under a bridge it reaches 2 m and leaves the deck alone. (Until the last runs of ground-001 the box was
// as deep as the picture was wide, cut at 4 m: the widest rings lost their two ends on Highcrown's stairs, and a deck
// 3 m over a caster was painted.) The box fades to its two ends; its material fades on a surface steeper than 60
// degrees and is gone at 75 (not up a wall, not on a step's riser). Characters take no decals (TickGroundFigures).
//
// Water takes no decal either (it is see-through). So there are three ways to lie, chosen where the system stands
// (FindGroundSpot):
//   - on the ground: projected;
//   - in water, with water under all it reaches: flat, on the water's surface;
//   - in water, reaching a bank: flat on the surface AND projected (the bank takes the projection, the water the flat
//     picture; under the water the bed takes the projection too, a few centimetres below the flat one).
// What stands on dry ground and reaches over water is projected alone: its far part lies on the bed under the water.
//
// bs.fx.GroundOld 1 draws everything as it was before (one flat, tilted plane), for the pictures of before and after.
//
// The probe (BSVfxGroundProbe 1) measures how much of each picture the ground hides, from the real ground under it,
// for both ways at once: 120 points over each picture. The ground a picture is expected to lie on at a point is the
// ground a walk comes to that goes there from under the picture's middle (WalkGroundTo: the same rule as the depth's
// walk; what stands still, and on a flight of stairs whose steps are seen and not felt, the tread the ground fit
// knows, BSGroundFit.h). It does not depend on the box: a point of that ground the box does not reach is hidden,
// above or below; and a roof over the point is not taken for the ground (the judge's second read: a line from above
// took the first thing it met, and ground lower than the box was left out of the count, so a ring could lose its
// downhill half and read as whole). The old way: the point of the tilted plane is under that ground (hidden), or so
// little above it that the material's soft fade takes part of it (counted for a camera 25 degrees above the ground,
// about the game's: the fade works along the line of sight, so a plane 2.5 cm over the ground is whole from there).
// The new way: the ground there is outside the box or in its fading end, or it is a thing that takes no decals (the
// probe names the first such thing). Counted apart, and written, never as "not hidden" without a word:
//   - what the rule "not up a wall" leaves off a face steeper than 60 degrees (its own limit in BSVfxGroundExpect);
//   - a point no walk comes to: "past a wall" (something stands higher than a walk climbs: a wall's top, a terrace),
//     "past a drop" (ground lower than a walk goes down: under a bridge, a terrace's foot), "over an edge" (nothing);
//   - "on a floor over it": a second floor inside the box over the ground, which the projection paints as well.

#include "BSEffectsSettings.h"
#include "BSEffectsSubsystem.h"
#include "BSGroundFit.h"
#include "BSMoveSubsystem.h"
#include "BrokenSky.h"
#include "Components/DecalComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"

namespace
{
	TAutoConsoleVariable<int32> CVarGroundOld(TEXT("bs.fx.GroundOld"), 0,
		TEXT("1: what lies on the ground is drawn as before ground-001 (one flat plane, tilted to the ground under its middle), for pictures of before and after. 0: projected onto the ground."));

	const FName UserDecal(TEXT("User.Decal"));
	const FName UserFlat(TEXT("User.Flat"));
	const FName UserSize(TEXT("User.Size"));
	const FName UserDepth(TEXT("User.Depth"));
	const TCHAR* GroundMaterialPath = TEXT("/Game/BrokenSky/VFX/Materials/M_VFX_SheetDecal.M_VFX_SheetDecal");
	/** Water shallower than this over the ground is ground (a puddle's edge, a ford's first step): centimetres. */
	constexpr float WaterLeast = 3.f;
	/** A projection's box reaches as far above and below its ground point as the ground under the picture asks
	 *  (GroundDepth), but never less than LeastDepth and never more than MostDepth: centimetres to each side. */
	constexpr float LeastDepth = 30.f;
	constexpr float MostDepth = 1200.f;
	/** Whatever the walk found, a projection lies whole on ground this far above or below its middle, a small picture
	 *  as a wide one (the judge's second read: a small one held less): a stone, a kerb, a hump or the top of a bridge's
	 *  parapet between two of the walk's steps (a wall 40 cm thick is easily missed by steps a metre apart; at 1.2 m
	 *  the tops of Dawnglade's bridge parapets lay in the box's fading end). The box then ends 2 m above and below. */
	constexpr float HoldDepth = 150.f;
	/** The walk over the ground under a picture (GroundDepth): eight ways out from its middle, sixteen for a picture
	 *  that reaches farther than WalkWide (so two ways are about three metres apart at the rim of the widest), a step
	 *  every WalkStep centimetres (two to WalkSteps steps: no step is longer than a metre up to a reach of 16 m; until
	 *  the judge's second read it was eight, and a longer stride reached a higher deck). From one step to the next
	 *  the ground may rise or fall by the step times WalkClimb (55 degrees: steeper is a wall, which takes no picture)
	 *  and WalkSlack more. With steps of a metre that is 1.83 m: a deck a man can walk under is out of the walk's reach. */
	constexpr float WalkStep = 100.f;
	constexpr float WalkWide = 400.f;
	constexpr int32 WalkSteps = 16;
	constexpr double WalkClimb = 1.43;
	constexpr double WalkSlack = 40.0;
	/** A walk is kept for a short while and shared (GroundDepth): by the systems of one cast at one place, and by what
	 *  follows a unit that moves, which walks again only after WalkNear centimetres (to WalkNearMost for a wide one).
	 *  The ground a little way off is taken as far above or below as that way can climb. */
	constexpr int32 WalksKept = 16;
	constexpr double WalkKeptSeconds = 2.0;
	constexpr double WalkNear = 25.0;
	constexpr double WalkNearMost = 60.0;
	/** The ground at the picture's rim is taken this much higher or lower than the walk found it. */
	constexpr double DepthSlack = 15.0;
	/** The decal materials fade on a surface whose normal's up is under WallEnd and are whole above WallEnd + WallSpan
	 *  (Tools/VFX/import_assets.py, DECAL_CODE: gone at 75 degrees, whole at 60). */
	constexpr float WallEnd = 0.26f;
	constexpr float WallSpan = 0.24f;
	/** The engine fades a decal over the outer quarter of each half of its box (DeferredDecal.usf: saturate(4 - 4 * |z|)). */
	constexpr double BoxFade = 4.0;
	/** The probe counts the old materials' soft fade for a camera this far above the ground (the sine of 25 degrees). */
	constexpr double ProbeViewSine = 0.4226;

	bool GroundOld()
	{
		return CVarGroundOld.GetValueOnGameThread() != 0;
	}

	/** The standing ground under a point, between two heights: what stands still in the world, and on a flight whose
	 *  steps are seen and not felt (its collision is a ramp), the tread that is drawn there (BSGroundFit.h). */
	bool StandingGroundAt(const UWorld* World, double X, double Y, double Top, double Bottom, double& OutZ, double& OutUp, const UPrimitiveComponent** OutPart = nullptr)
	{
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(BSEffectsGround), false);
		const FCollisionObjectQueryParams Standing(ECC_WorldStatic);
		FHitResult Hit;
		if (!World || !World->LineTraceSingleByObjectType(Hit, FVector(X, Y, Top), FVector(X, Y, Bottom), Standing, Params))
		{
			return false;
		}
		if (Hit.bStartPenetrating)
		{
			// The look began inside a thing (a wall, a trunk, a rock): that is no ground at the height it began at (the
			// judge's second read: such a hit deepened a box and lifted a walk up the inside of a wall).
			return false;
		}
		OutZ = Hit.ImpactPoint.Z;
		OutUp = FMath::Abs(Hit.ImpactNormal.Z);
		if (OutPart)
		{
			*OutPart = Hit.GetComponent();
		}
		double Tread = 0.0;
		double Line = 0.0;
		if (FBSGroundLibrary::Get().StairAt(Hit.ImpactPoint, OutZ, 60.0, Tread, Line))
		{
			OutZ = Tread;
			OutUp = 1.0;
		}
		return true;
	}

	/** How a walk to a point ended (WalkGroundTo). */
	enum class EWalkEnd : uint8
	{
		/** On ground that is joined to where the walk began: the ground a picture is expected to lie on there. */
		Found,
		/** No such ground, and something stands higher than a walk climbs: the top of a wall or a terrace, a roof. */
		Higher,
		/** No such ground, and there is ground lower than a walk goes down: past a drop. */
		Lower,
		/** Nothing under the point at all: over an edge. */
		Nothing
	};

	/** The ground a picture is expected to lie on at a point: what a walk comes to that goes from the ground under the
	 *  picture's middle (From) to the point, by GroundDepth's own rule (steps no longer than WalkStep, each no farther
	 *  above or below the last ground than WalkClimb and WalkSlack allow; a step that finds nothing is passed over).
	 *  It does not ask how deep the projection's box is: a point of this ground that the box does not reach IS hidden.
	 *  And a roof, a deck or a branch over the point is not taken for the ground under it, as the first thing a line
	 *  from above meets was (the judge's second read of ground-001). Where the walk does not come to the point, the
	 *  point is looked at from above (Top) and below (Bottom) to say what is there instead. */
	EWalkEnd WalkGroundTo(const UWorld* World, const FVector& From, double X, double Y, double Top, double Bottom, double& OutZ, double& OutUp, const UPrimitiveComponent** OutPart = nullptr)
	{
		const double Far = FVector2D(X - From.X, Y - From.Y).Size();
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Far / WalkStep));
		const double Window = Far / Steps * WalkClimb + WalkSlack;
		double Last = From.Z;
		bool bAtPoint = false;
		for (int32 Step = 1; Step <= Steps; ++Step)
		{
			const double Share = static_cast<double>(Step) / Steps;
			double Z = 0.0;
			double Up = 1.0;
			bAtPoint = StandingGroundAt(World, From.X + (X - From.X) * Share, From.Y + (Y - From.Y) * Share, Last + Window, Last - Window, Z, Up, OutPart);
			if (bAtPoint)
			{
				Last = Z;
				OutZ = Z;
				OutUp = Up;
			}
		}
		if (bAtPoint)
		{
			return EWalkEnd::Found;
		}
		double Z = 0.0;
		double Up = 1.0;
		if (Top > Last + Window && StandingGroundAt(World, X, Y, Top, Last + Window, Z, Up))
		{
			OutZ = Z;
			OutUp = Up;
			return EWalkEnd::Higher;
		}
		if (Bottom < Last - Window && StandingGroundAt(World, X, Y, Last - Window, Bottom, Z, Up))
		{
			OutZ = Z;
			OutUp = Up;
			return EWalkEnd::Lower;
		}
		return EWalkEnd::Nothing;
	}
}

float UBSEffectsSubsystem::GroundReach(const FBSFxNiagaraEntry& Entry, float Radius, float Scale)
{
	float Reach = 0.f;
	for (const FBSFxGroundShape& Shape : Entry.Pictures)
	{
		const float Half = Shape.RadiusTimes > 0.f ? Radius * Shape.RadiusTimes : Shape.Half.GetMax();
		Reach = FMath::Max(Reach, (Shape.Offset.Size() + Half) * Scale);
	}
	return Reach;
}

bool UBSEffectsSubsystem::GroundDrawnOld() const
{
	return GroundOld();
}

bool UBSEffectsSubsystem::FindGroundSpot(const FVector& Near, float Reach, FVector& OutPlace, FVector& OutNormal, bool& bOutFlat, bool& bOutDecal, float& OutDepth) const
{
	return FindGroundSpotAs(GroundOld(), Near, Reach, OutPlace, OutNormal, bOutFlat, bOutDecal, OutDepth);
}

bool UBSEffectsSubsystem::FindGroundSpotAs(bool bOld, const FVector& Near, float Reach, FVector& OutPlace, FVector& OutNormal, bool& bOutFlat, bool& bOutDecal, float& OutDepth) const
{
	bOutFlat = bOld;
	bOutDecal = !bOld;
	OutDepth = HoldDepth;
	const bool bFound = FindGround(Near, OutPlace, OutNormal);
	if (bOld)
	{
		return bFound;   // as it was: one plane on the standing ground (also under water), tilted as the ground is there
	}
	if (bFound)
	{
		// The system stands level: its pictures are projected straight down, whatever the ground's tilt.
		OutNormal = FVector::UpVector;
	}
	const UBSMoveSubsystem* Move = UBSMoveSubsystem::Get(this);
	const FVector Middle = bFound ? OutPlace : Near;
	FBSWaterSample Water;
	if (!Move || !Move->WaterAt(Middle, Water) || !Water.bWater || (bFound && Water.SurfaceZ <= Middle.Z + WaterLeast))
	{
		// Dry ground under its middle: projected (what reaches over water lies on the bed under it), as deep as the
		// ground it reaches asks.
		if (bFound)
		{
			OutDepth = GroundDepth(OutPlace, Reach);
		}
		return bFound;
	}
	// It stands in water: flat on the surface. Does it reach a bank? Then the bank takes the projection as well.
	OutPlace = FVector(Near.X, Near.Y, Water.SurfaceZ);
	OutNormal = FVector::UpVector;
	bOutFlat = true;
	bOutDecal = GroundReachesBank(Middle, Reach, Water.SurfaceZ);
	if (bOutDecal)
	{
		OutDepth = GroundDepth(OutPlace, Reach);   // from the water's height, where the projection stands
	}
	return true;
}

float UBSEffectsSubsystem::GroundDepth(const FVector& Place, float Reach) const
{
	// How deep the box of a projection must be HERE. The ground is walked outwards from the place: each step asks for
	// ground no farther above or below the last step's than a slope of 55 degrees allows. So the walk climbs a flight
	// of stairs to the picture's edge, and a floor, a deck or a roof over the place (or a cellar under it) is never
	// found: nothing joins it to the ground the picture stands on. A step that finds nothing (a wall's top, a drop)
	// is passed over; the way goes on from the last ground it had.
	//
	// Why a step that finds nothing is passed over, and the way is not ended there (the judge's second read asked for
	// joined ground only): a picture that stands on a water's surface comes to its bank over water deeper than a step
	// goes down, and one on a bridge comes to the bank past the deck's end over the gap beside it. What is found after
	// such a gap is within one step's rise or fall of the last ground, so it adds little to a box that holds 1.5 m.
	//
	// The box is one size above and below its middle: a slope that falls away deepens it upwards as well. Two sizes
	// would ask one more user parameter of every ground system (the decal renderer's box stands round the particle).
	// It stays the limit that is written in the knowledge: a projection cannot tell two floors apart inside its box.
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetRealTimeSeconds() : 0.0;
	// A walk made a moment ago near here, for a picture that reached as far or a little farther, is shared: the
	// systems of one cast stand at one place, and what follows a unit asks again at every step it takes (the judge's
	// second read: 64 looks at the ground each frame for each such system).
	const double Near = FMath::Clamp(Reach * 0.05, WalkNear, WalkNearMost);
	for (FBSFxGroundWalk& Kept : GroundWalks)
	{
		if (Now - Kept.At > WalkKeptSeconds || Kept.Reach < Reach - 1.f || Kept.Reach > Reach * 1.5f + 50.f)
		{
			continue;
		}
		const double Moved = FVector2D(Place.X - Kept.Place.X, Place.Y - Kept.Place.Y).Size();
		if (Moved <= Near)
		{
			++GroundWalksShared;
			// (The ground that far off may lie higher or lower by what a walk climbs in that distance, and the place itself.)
			const double Most = Kept.Most + Moved * WalkClimb + FMath::Abs(Place.Z - Kept.Place.Z);
			return FMath::Clamp(static_cast<float>(Most * BoxFade / (BoxFade - 1.0)), LeastDepth, MostDepth);
		}
	}
	const double Most = WalkGroundDepth(Place, Reach);
	++GroundWalksMade;
	if (GroundWalks.Num() < WalksKept)
	{
		GroundWalks.AddDefaulted();
	}
	int32 Oldest = 0;
	for (int32 Index = 1; Index < GroundWalks.Num(); ++Index)
	{
		Oldest = GroundWalks[Index].At < GroundWalks[Oldest].At ? Index : Oldest;
	}
	// (the slot just added has the time 0 and is the oldest)
	GroundWalks[Oldest].Place = Place;
	GroundWalks[Oldest].Reach = Reach;
	GroundWalks[Oldest].Most = Most;
	GroundWalks[Oldest].At = Now;
	// The engine fades a decal over the outer quarter of each half of its box: what must be whole lies inside the rest.
	return FMath::Clamp(static_cast<float>(Most * BoxFade / (BoxFade - 1.0)), LeastDepth, MostDepth);
}

double UBSEffectsSubsystem::WalkGroundDepth(const FVector& Place, float Reach, int32* OutLooks) const
{
	// How far above or below the place the ground under a picture is found, and never less than HoldDepth.
	double Most = HoldDepth;
	int32 Looks = 0;
	const UWorld* World = GetWorld();
	if (World && Reach > 1.f)
	{
		const int32 Ways = Reach > WalkWide ? 16 : 8;
		const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Reach / WalkStep), 2, WalkSteps);
		const double Stride = Reach / Steps;
		const double Window = Stride * WalkClimb + WalkSlack;
		for (int32 Way = 0; Way < Ways; ++Way)
		{
			float Sin = 0.f;
			float Cos = 1.f;
			FMath::SinCos(&Sin, &Cos, Way * UE_TWO_PI / Ways);
			double Last = Place.Z;
			for (int32 Step = 1; Step <= Steps; ++Step)
			{
				double Z = 0.0;
				double Up = 1.0;
				++Looks;
				if (StandingGroundAt(World, Place.X + Cos * Stride * Step, Place.Y + Sin * Stride * Step, Last + Window, Last - Window, Z, Up))
				{
					Most = FMath::Max(Most, FMath::Abs(Z - Place.Z) + DepthSlack);
					Last = Z;
				}
			}
		}
	}
	if (OutLooks)
	{
		*OutLooks = Looks;
	}
	return Most;
}

FString UBSEffectsSubsystem::TimeGroundWalk(const FVector& Near, float Reach, int32 Count) const
{
	// What a walk costs here, for the cost table: so many walks one after another, none of them shared. From the ground
	// under the point, as a ground effect's walk begins.
	FVector Ground;
	FVector Normal;
	const FVector Place = FindGround(Near, Ground, Normal) ? Ground : Near;
	Count = FMath::Clamp(Count, 1, 100000);
	int32 Looks = 0;
	double Most = 0.0;
	const double Begin = FPlatformTime::Seconds();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Most = WalkGroundDepth(Place, Reach, &Looks);
	}
	const double Each = (FPlatformTime::Seconds() - Begin) / Count;
	return FString::Printf(TEXT("a walk of the ground for a reach of %.0f cm at %s: %d looks at the ground, %.1f microseconds each walk (the mean of %d); the ground it found asks %.0f cm; since the level began %d walks were made and %d shared"),
		Reach, *Place.ToCompactString(), Looks, Each * 1000000.0, Count, Most, GroundWalksMade, GroundWalksShared);
}

bool UBSEffectsSubsystem::GroundReachesBank(const FVector& Middle, float Reach, double SurfaceZ) const
{
	// Twenty-four points: its rim, and two rings inside it, each turned against the last (the judge's read of
	// ground-001: eight points of the rim alone missed a bank that comes in between two of them, a spit of sand, a
	// stone in a ford). One of them dry, or under less water than WaterLeast: a bank.
	const UBSMoveSubsystem* Move = UBSMoveSubsystem::Get(this);
	if (!Move || Reach <= 1.f)
	{
		return false;
	}
	static const float Shares[] = { 1.f, 0.7f, 0.4f };
	for (int32 Ring = 0; Ring < static_cast<int32>(UE_ARRAY_COUNT(Shares)); ++Ring)
	{
		for (int32 Index = 0; Index < 8; ++Index)
		{
			float Sin = 0.f;
			float Cos = 1.f;
			FMath::SinCos(&Sin, &Cos, (Index + Ring / 3.f) * UE_PI / 4.f);
			const FVector Point(Middle.X + Cos * Reach * Shares[Ring], Middle.Y + Sin * Reach * Shares[Ring], FMath::Max(Middle.Z, SurfaceZ));
			FBSWaterSample Rim;
			FVector Ground;
			FVector Normal;
			const bool bWater = Move->WaterAt(Point, Rim) && Rim.bWater;
			if (FindGround(Point, Ground, Normal) && (!bWater || Ground.Z + WaterLeast >= Rim.SurfaceZ))
			{
				return true;
			}
		}
	}
	return false;
}

void UBSEffectsSubsystem::SetGroundMode(UNiagaraComponent* Component, bool bFlat, bool bDecal, float Scale, float Depth) const
{
	if (!Component)
	{
		return;
	}
	// A decal does not follow its component's scale; the flat mesh does, and so does all else of the system. So:
	//   projected alone: the component keeps the scale, and the decals take it as User.Size;
	//   flat alone: the component's scale does it, User.Size is 1;
	//   both (it stands in water and reaches a bank): the two pictures must be one size, so the component stands at 1
	//   and both take the scale as User.Size. The system's sparks and dust are then as at scale 1; only what lands
	//   far from the camera or by a blow's strength has another scale at all. (Until the judge's read of ground-001
	//   the bank got no projection there, and the flat picture went into it.)
	const bool bBoth = bFlat && bDecal;
	const FVector Wanted(bBoth ? 1.f : Scale);
	if (!Component->GetRelativeScale3D().Equals(Wanted, 0.001))
	{
		Component->SetRelativeScale3D(Wanted);
	}
	Component->SetVariableBool(UserDecal, bDecal);
	Component->SetVariableBool(UserFlat, bFlat);
	Component->SetVariableFloat(UserSize, bDecal ? Scale : 1.f);
	// The whole depth of each picture's box (a decal particle's size is its whole extent): the game's own measure of
	// the ground here, whatever the picture's size, growth or strength (Tools/VFX/niagara_fx.py: the box's X is User.Depth).
	Component->SetVariableFloat(UserDepth, 2.f * FMath::Clamp(Depth, LeastDepth, MostDepth));
	// Over the water it lies on (the sheet's own pictures on water are drawn over it the same way).
	Component->SetTranslucentSortPriority(bFlat && !GroundOld() ? 20 : 0);
}

// ------------------------------------------------------------------------------------------------ the probe

void UBSEffectsSubsystem::SetGroundProbe(bool bOn)
{
	bGroundProbe = bOn;
	if (bOn)
	{
		ProbeCount = 0;
		ProbeAfterCount = 0;
		ProbeBefore = 0.0;
		ProbeAfter = 0.0;
		ProbeWorstBefore = 0.f;
		ProbeWorstAfter = 0.f;
		ProbeWorstWhat.Reset();
		ProbeWall = 0.0;
		ProbeWorstWall = 0.f;
		ProbeWorstWallWhat.Reset();
		ProbeOver = 0.0;
		ProbeWorstOver = 0.f;
		ProbeWorstOverWhat.Reset();
		ProbeKeys.Reset();
	}
}

void UBSEffectsSubsystem::GetGroundProbe(int32& OutCount, float& OutBefore, float& OutAfter, float& OutWorstAfter, float& OutWorstWall) const
{
	// (Count: the effects whose projected pictures were measured. One with no ground under any of its points is not
	// among them: nothing measured is not "nothing hidden".)
	OutCount = ProbeAfterCount;
	OutBefore = ProbeCount > 0 ? static_cast<float>(ProbeBefore / ProbeCount) : 0.f;
	OutAfter = ProbeAfterCount > 0 ? static_cast<float>(ProbeAfter / ProbeAfterCount) : 0.f;
	OutWorstAfter = ProbeWorstAfter;
	OutWorstWall = ProbeWorstWall;
}

FString UBSEffectsSubsystem::DescribeGroundProbe() const
{
	if (ProbeCount == 0)
	{
		return FString::Printf(TEXT("the probe is %s; nothing measured"), bGroundProbe ? TEXT("on") : TEXT("off"));
	}
	return FString::Printf(TEXT("the probe is %s; %d ground effects measured (%d of them projected onto ground it could measure); hidden by the ground, mean: before %.1f%%, after %.1f%%; worst picture: before %.1f%%, after %.1f%% (%s); left off ground steeper than 60 degrees, mean: %.1f%%; worst picture: %.1f%% (%s); on a floor over it, mean: %.1f%%; worst picture: %.1f%% (%s)"),
		bGroundProbe ? TEXT("on") : TEXT("off"), ProbeCount, ProbeAfterCount, ProbeBefore / ProbeCount * 100.0, ProbeAfterCount > 0 ? ProbeAfter / ProbeAfterCount * 100.0 : 0.0,
		ProbeWorstBefore * 100.f, ProbeWorstAfter * 100.f, ProbeWorstWhat.IsEmpty() ? TEXT("none") : *ProbeWorstWhat,
		ProbeAfterCount > 0 ? ProbeWall / ProbeAfterCount * 100.0 : 0.0, ProbeWorstWall * 100.f, ProbeWorstWallWhat.IsEmpty() ? TEXT("none") : *ProbeWorstWallWhat,
		ProbeAfterCount > 0 ? ProbeOver / ProbeAfterCount * 100.0 : 0.0, ProbeWorstOver * 100.f, ProbeWorstOverWhat.IsEmpty() ? TEXT("none") : *ProbeWorstOverWhat);
}

bool UBSEffectsSubsystem::PlayGroundCircle(UBSCombatComponent* Source, FName RowId, const FVector& Place, float Radius, float Seconds)
{
	const FBSFxRow* Row = GetData().Find(RowId);
	if (!bEnabled || !Row || !HasMoment(Row, EBSFxMoment::Ground))
	{
		return false;
	}
	HandleGroundEffect(Source, RowId, Place, Radius, Seconds);
	return true;
}

void UBSEffectsSubsystem::ProbeGround(const FString& What, const FVector& Anchor, const FVector& Forward, TConstArrayView<FBSFxGroundShape> Pictures, float Scale, float Radius, float Lift, float OldFade,
	const FBSFxGroundDrawn* Drawn)
{
	const UWorld* World = GetWorld();
	if (!World || Pictures.Num() == 0)
	{
		return;
	}
	float Reach = 0.f;
	for (const FBSFxGroundShape& Shape : Pictures)
	{
		Reach = FMath::Max(Reach, (Shape.Offset.Size() + (Shape.RadiusTimes > 0.f ? Radius * Shape.RadiusTimes : Shape.Half.GetMax())) * Scale);
	}
	// Where each way stands it, whichever is drawn now.
	FVector OldPlace;
	FVector OldNormal;
	FVector NewPlace;
	FVector NewNormal;
	bool bOldFlat = true;
	bool bOldDecal = false;
	bool bNewFlat = false;
	bool bNewDecal = true;
	float OldDepth = 0.f;
	float NewDepth = 0.f;
	if (!FindGroundSpotAs(true, Anchor, Reach, OldPlace, OldNormal, bOldFlat, bOldDecal, OldDepth))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Effects: ground probe | %s | NOT measured: no ground under %s"), *What, *Anchor.ToCompactString());
		return;
	}
	FindGroundSpotAs(false, Anchor, Reach, NewPlace, NewNormal, bNewFlat, bNewDecal, NewDepth);
	// The projected way as the game DREW it, where it did (the judge's second read: the probe worked the place, the
	// ways to lie and the depth out again by itself, and gave the sheet's decal a lift it does not have). While
	// bs.fx.GroundOld is on, nothing is drawn projected, and the probe says what would be.
	float FlatLift = Lift;
	float DecalLift = Lift;
	if (Drawn)
	{
		NewPlace = Drawn->Place;
		bNewFlat = Drawn->bFlat;
		bNewDecal = Drawn->bDecal;
		NewDepth = Drawn->Depth;
		FlatLift = Drawn->FlatLift;
		DecalLift = Drawn->DecalLift;
	}
	// How far the projection's box reaches above and below its middle.
	const double Box = FMath::Clamp(NewDepth, LeastDepth, MostDepth);
	const FVector Level = FVector(Forward.X, Forward.Y, 0.0).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const FVector OldX = FVector::VectorPlaneProject(Forward, OldNormal).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const FVector OldY = FVector::CrossProduct(OldNormal, OldX);
	const FVector NewY = FVector::CrossProduct(FVector::UpVector, Level);
	const FVector OldOrigin = OldPlace + OldNormal * Lift;
	const double FlatZ = NewPlace.Z + FlatLift;
	const double DecalZ = NewPlace.Z + DecalLift;
	// What a picture lies on must take decals, or the projection shows nothing there (the judge's read of ground-001):
	// the first such thing is named, and its share of the pictures is written.
	FString NoDecalWhat;
	// The soft fade of the old materials, as a height over the ground (see ProbeViewSine).
	const double FadeHeight = OldFade * ProbeViewSine;
	// Another floor counts as one from this far over the ground a picture lies on (centimetres).
	const double OverLeast = 40.0;

	int32 Measured = 0;
	int32 MeasuredAfter = 0;
	double SumBefore = 0.0;
	double SumUnder = 0.0;
	double SumFaded = 0.0;
	double SumAfter = 0.0;
	double SumEdge = 0.0;
	double SumBelow = 0.0;
	double SumPast = 0.0;
	double SumNoDecal = 0.0;
	double SumWall = 0.0;
	double SumOver = 0.0;
	double WorstBefore = 0.0;
	double WorstAfter = 0.0;
	double WorstWall = 0.0;
	double WorstOver = 0.0;
	for (const FBSFxGroundShape& Shape : Pictures)
	{
		const FVector2f Half = (Shape.RadiusTimes > 0.f ? FVector2f(Radius * Shape.RadiusTimes, Radius * Shape.RadiusTimes) : Shape.Half) * Scale;
		if (Half.GetMax() < 1.f)
		{
			continue;   // a picture that takes its size from a radius the moment did not give
		}
		float YawSin = 0.f;
		float YawCos = 1.f;
		FMath::SinCos(&YawSin, &YawCos, FMath::DegreesToRadians(Shape.Yaw));
		const FVector2f Middle = Shape.Offset * Scale;
		// (How far above and below a point is looked at where no walk comes to it.)
		const double Top = FMath::Max(OldOrigin.Z, DecalZ) + FMath::Max(250.0, Box + 150.0);
		const double Bottom = FMath::Min(OldOrigin.Z, DecalZ) - (Box + 300.0);
		double Weights = 0.0;
		double Under = 0.0;
		double Faded = 0.0;
		double After = 0.0;
		double AfterWeights = 0.0;
		double Edge = 0.0;
		double Below = 0.0;
		double Past = 0.0;
		double NoDecal = 0.0;
		double AfterWall = 0.0;
		double Over = 0.0;
		for (int32 Ring = 0; Ring < 5; ++Ring)
		{
			// A ring's band from 0.7 of its half to its edge; a plane's picture from near its middle to its edge.
			const float Share = Shape.bRing ? 0.72f + 0.065f * Ring : 0.2f + 0.195f * Ring;
			for (int32 Step = 0; Step < 24; ++Step)
			{
				float Sin = 0.f;
				float Cos = 1.f;
				FMath::SinCos(&Sin, &Cos, Step * UE_TWO_PI / 24.f + Ring * 0.13f);
				const float Px = Half.X * Share * Cos;
				const float Py = Half.Y * Share * Sin;
				const double Lx = Middle.X + Px * YawCos - Py * YawSin;
				const double Ly = Middle.Y + Px * YawSin + Py * YawCos;
				const double Weight = Share;   // a ring of points farther out stands for more of the picture
				Weights += Weight;
				double Z = 0.0;
				double Up = 1.0;
				// Before: one plane, tilted as the ground is under its middle and lifted. Hidden where the ground it
				// stands on is over it, or so close under it that the soft fade takes part of it.
				const FVector Old = OldOrigin + OldX * Lx + OldY * Ly;
				const EWalkEnd OldEnd = WalkGroundTo(World, OldPlace, Old.X, Old.Y, Top, Bottom, Z, Up);
				if (OldEnd == EWalkEnd::Found)
				{
					const double Above = Old.Z - Z;
					if (Above < 0.0)
					{
						Under += Weight;
					}
					else if (Above < FadeHeight)
					{
						Faded += Weight * (1.0 - Above / FadeHeight);
					}
				}
				else if (OldEnd == EWalkEnd::Higher && Old.Z < Z)
				{
					Under += Weight;   // inside a wall, a rock or a terrace that stands higher than a walk climbs
				}
				// After: projected straight down (and, in water, flat on the surface), onto the ground it is expected to
				// lie on at this point.
				const double X = NewPlace.X + Level.X * Lx + NewY.X * Ly;
				const double Y = NewPlace.Y + Level.Y * Lx + NewY.Y * Ly;
				const UPrimitiveComponent* Part = nullptr;
				const EWalkEnd End = WalkGroundTo(World, NewPlace, X, Y, Top, Bottom, Z, Up, &Part);
				if (End == EWalkEnd::Higher)
				{
					// A wall's top, a rock, a terrace (or a roof over a drop): the picture ends at its foot, by the rule
					// "not up a wall". Counted apart and written; not ground that hides it.
					Past += Weight;
					continue;
				}
				if (End != EWalkEnd::Found)
				{
					if (bNewFlat)
					{
						AfterWeights += Weight;   // deep water, or no bed in reach: the surface carries the flat picture, whole
					}
					else if (End == EWalkEnd::Lower)
					{
						Below += Weight;   // past a drop: the picture ends at the edge above it
					}
					else
					{
						Edge += Weight;   // nothing under it at all
					}
					continue;
				}
				const bool bTakes = !Part || Part->bReceivesDecals;
				if (!bTakes && NoDecalWhat.IsEmpty())
				{
					const AActor* Owner = Part->GetOwner();
					NoDecalWhat = FString::Printf(TEXT("%s of %s"), *Part->GetName(), Owner ? *Owner->GetName() : TEXT("nothing"));
				}
				double Seen = 0.0;
				double WallPart = 0.0;
				if (bNewDecal)
				{
					// What the box shows of the point (whole inside three quarters of its depth, fading to its end; nothing
					// outside it, above or below: on this ground all of that is hidden), and what the material shows of it.
					const double BoxSeen = FMath::Clamp(BoxFade - BoxFade * FMath::Abs((Z - DecalZ) / Box), 0.0, 1.0);
					const double WallSeen = FMath::Clamp((Up - WallEnd) / WallSpan, 0.0, 1.0);
					if (bTakes)
					{
						Seen = BoxSeen * WallSeen;
						// What the rule "not up a wall" takes, of what the box shows. It is not ground that hides the picture:
						// the picture is left off a face steeper than 60 degrees on purpose. Counted apart, with its own limit.
						WallPart = BoxSeen * (1.0 - WallSeen);
					}
					else
					{
						NoDecal += Weight;   // (counted as hidden below: the picture is not seen there)
					}
					// A second floor inside the box over this ground (a deck, a landing, an arch's top) is painted as well:
					// what a projection cannot tell apart. Its share is written.
					double OverZ = 0.0;
					double OverUp = 1.0;
					const UPrimitiveComponent* OverPart = nullptr;
					if (DecalZ + Box > Z + OverLeast && StandingGroundAt(World, X, Y, DecalZ + Box, Z + OverLeast, OverZ, OverUp, &OverPart) && (!OverPart || OverPart->bReceivesDecals))
					{
						Over += Weight * FMath::Clamp(BoxFade - BoxFade * FMath::Abs((OverZ - DecalZ) / Box), 0.0, 1.0) * FMath::Clamp((OverUp - WallEnd) / WallSpan, 0.0, 1.0);
					}
				}
				if (bNewFlat)
				{
					const double Above = FlatZ - Z;
					Seen = FMath::Max(Seen, Above < 0.0 ? 0.0 : (Above < FadeHeight ? Above / FadeHeight : 1.0));
					WallPart = FMath::Min(WallPart, 1.0 - Seen);
				}
				// Hidden: what of this ground lies outside the box or in its fading ends, above or below; or over the flat
				// picture on a water; or on a thing that takes no decals.
				After += Weight * (1.0 - Seen - WallPart);
				AfterWall += Weight * WallPart;
				AfterWeights += Weight;
			}
		}
		if (Weights <= 0.0)
		{
			continue;
		}
		++Measured;
		const double PictureBefore = (Under + Faded) / Weights;
		SumBefore += PictureBefore;
		SumUnder += Under / Weights;
		SumFaded += Faded / Weights;
		SumEdge += Edge / Weights;
		SumBelow += Below / Weights;
		SumPast += Past / Weights;
		SumNoDecal += NoDecal / Weights;
		WorstBefore = FMath::Max(WorstBefore, PictureBefore);
		// A picture counts for "after" only where a tenth of it or more has ground to lie on: one that hangs past an
		// edge altogether was not measured, and nothing measured is not "nothing hidden" (the judge's read).
		if (AfterWeights >= 0.1 * Weights)
		{
			++MeasuredAfter;
			const double PictureAfter = After / AfterWeights;
			const double PictureWall = AfterWall / AfterWeights;
			const double PictureOver = Over / AfterWeights;
			SumAfter += PictureAfter;
			SumWall += PictureWall;
			SumOver += PictureOver;
			WorstAfter = FMath::Max(WorstAfter, PictureAfter);
			WorstWall = FMath::Max(WorstWall, PictureWall);
			WorstOver = FMath::Max(WorstOver, PictureOver);
		}
	}
	if (Measured == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Effects: ground probe | %s | NOT measured: its pictures have no size here (a radius of %.0f)"), *What, Radius);
		return;
	}
	const double Before = SumBefore / Measured;
	const double After = MeasuredAfter > 0 ? SumAfter / MeasuredAfter : 0.0;
	const double Wall = MeasuredAfter > 0 ? SumWall / MeasuredAfter : 0.0;
	const double OverMean = MeasuredAfter > 0 ? SumOver / MeasuredAfter : 0.0;
	++ProbeCount;
	ProbeBefore += Before;
	// The worst of a run is the worst PICTURE, not the worst effect's mean: one ring of three may not hide behind two
	// that lie well (the judge's read).
	ProbeWorstBefore = FMath::Max(ProbeWorstBefore, static_cast<float>(WorstBefore));
	if (MeasuredAfter > 0)
	{
		++ProbeAfterCount;
		ProbeAfter += After;
		if (WorstAfter > ProbeWorstAfter || ProbeWorstWhat.IsEmpty())
		{
			ProbeWorstAfter = static_cast<float>(WorstAfter);
			ProbeWorstWhat = What;
		}
		ProbeWall += Wall;
		if (WorstWall > ProbeWorstWall || ProbeWorstWallWhat.IsEmpty())
		{
			ProbeWorstWall = static_cast<float>(WorstWall);
			ProbeWorstWallWhat = What;
		}
		ProbeOver += OverMean;
		if (WorstOver > ProbeWorstOver || ProbeWorstOverWhat.IsEmpty())
		{
			ProbeWorstOver = static_cast<float>(WorstOver);
			ProbeWorstOverWhat = What;
		}
	}
	// ("after: hidden" of an effect none of whose pictures could be measured is written as "not measured".)
	const FString AfterWords = MeasuredAfter > 0 ? FString::Printf(TEXT("hidden %.1f%%, worst picture %.1f%%"), After * 100.0, WorstAfter * 100.0) : FString(TEXT("not measured"));
	const FString NoDecalWords = NoDecalWhat.IsEmpty() ? FString(TEXT("none")) : FString::Printf(TEXT("%.1f%% (%s)"), SumNoDecal / Measured * 100.0, *NoDecalWhat);
	UE_LOG(LogBrokenSky, Display, TEXT("Effects: ground probe | %s | pictures %d | before: hidden %.1f%% (under the ground %.1f%%, faded %.1f%%), worst picture %.1f%% | after: %s, over an edge %.1f%%, past a drop %.1f%%, past a wall %.1f%%, pictures measured %d | %s | at %s | its box reaches %.0f cm | left off ground steeper than 60 degrees %.1f%%, worst picture %.1f%% | on a floor over it %.1f%%, worst picture %.1f%% | on what takes no decals: %s"),
		*What, Measured, Before * 100.0, SumUnder / Measured * 100.0, SumFaded / Measured * 100.0, WorstBefore * 100.0, *AfterWords, SumEdge / Measured * 100.0, SumBelow / Measured * 100.0, SumPast / Measured * 100.0,
		MeasuredAfter, bNewFlat ? (bNewDecal ? TEXT("flat on the water and projected onto the bank") : TEXT("flat on the water")) : TEXT("projected"), *NewPlace.ToCompactString(), Box, Wall * 100.0, WorstWall * 100.0,
		OverMean * 100.0, WorstOver * 100.0, *NoDecalWords);
}

// ------------------------------------------------------------------------------------------------ the sheet's pictures

void UBSEffectsSubsystem::SetupGround()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	GroundMaterial = LoadObject<UMaterialInterface>(nullptr, GroundMaterialPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!GroundMaterial)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Effects: the sheet's ground material %s is not there (Tools/VFX/import_assets.py makes it): the sheet's pictures on the ground are drawn flat and CAN SINK"), GroundMaterialPath);
	}
	GroundSpawnHandle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &UBSEffectsSubsystem::NoteGroundFigure));
	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		NoteGroundFigure(*It);
	}
}

void UBSEffectsSubsystem::ShutdownGround()
{
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(GroundSpawnHandle);
	}
	GroundSpawnHandle.Reset();
	if (AActor* Old = GroundActor.Get())
	{
		Old->Destroy();
	}
	GroundActor.Reset();
	GroundDecals.Reset();
	GroundDecalMaterials.Reset();
	GroundFigures.Reset();
	GroundFiguresNew.Reset();
	GroundBanks.Reset();
	GroundAsks.Reset();
	GroundWalks.Reset();
}

void UBSEffectsSubsystem::AddGroundPicture(const FVector& Place, const FVector& Normal, float HalfSize, float Turn, const FBSFxCell& Cell, const FBSFxStyle& Style, float LargestHalf, int32 Key, const FString* What,
	float Aspect)
{
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	// The picture as one flat quad (the old way, and on a water's surface): the sheet's own surface quad, with the
	// picture's depth across its width by its aspect.
	const auto Flat = [this, &Cell, &Style, HalfSize, Turn, Aspect](const FVector& Centre, const FVector& Up)
	{
		if (FMath::IsNearlyEqual(Aspect, 1.f))
		{
			Sheet.AddSurfaceQuad(Centre, Up, HalfSize, Turn, Cell, Style);
			return;
		}
		const FVector Level = Up.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		FVector AxisX = FVector::CrossProduct(FVector::RightVector, Level);
		if (!AxisX.Normalize())
		{
			AxisX = FVector::ForwardVector;
		}
		const FVector AxisY = FVector::CrossProduct(Level, AxisX);
		float Sin = 0.f;
		float Cos = 1.f;
		FMath::SinCos(&Sin, &Cos, Turn);
		const FVector Right = (AxisX * Cos + AxisY * Sin) * HalfSize;
		const FVector Front = (AxisY * Cos - AxisX * Sin) * (HalfSize * Aspect);
		const FVector Corners[4] = { Centre - Right + Front, Centre + Right + Front, Centre + Right - Front, Centre - Right - Front };
		Sheet.AddQuad(Corners, Cell, Style);
	};
	// The probe measures each picture once, at its largest, AS IT IS DRAWN: after the ways it lies, its middle and its
	// depth are known (the judge's second read: it ran before them, and gave the decal the flat picture's lift).
	const bool bProbe = bGroundProbe && Key != 0 && !ProbeKeys.Contains(Key);
	const auto Probe = [this, &Place, HalfSize, LargestHalf, Aspect, Turn, What, Key, Settings](const FBSFxGroundDrawn* Drawn)
	{
		ProbeKeys.Add(Key);
		FBSFxGroundShape Shape;
		Shape.Half = FVector2f(FMath::Max(LargestHalf, HalfSize), FMath::Max(LargestHalf, HalfSize) * Aspect);
		Shape.Yaw = FMath::RadiansToDegrees(Turn);
		// (the sheet's material has no soft fade against what is behind it: only what is under the ground is hidden)
		ProbeGround(What ? *What : FString(TEXT("the sheet")), Place, FVector::ForwardVector, MakeArrayView(&Shape, 1), 1.f, 0.f, Settings->GroundLift, 0.f, Drawn);
	};
	if (GroundOld() || !GroundMaterial)
	{
		if (bProbe && GroundMaterial)
		{
			Probe(nullptr);   // the old way is drawn now: the probe says what the projected way would be
		}
		else if (bProbe)
		{
			ProbeKeys.Add(Key);
			UE_LOG(LogBrokenSky, Display, TEXT("Effects: ground probe | %s | NOT measured: the sheet's ground material is not there, the picture is drawn flat"), What ? **What : TEXT("the sheet"));
		}
		Flat(Place + Normal * Settings->GroundLift, Normal);
		return;
	}
	// The same three ways to lie as a Niagara system's pictures (FindGroundSpotAs): Place is the ground already found.
	FVector Middle = Place;
	FBSWaterSample Water;
	const UBSMoveSubsystem* Move = UBSMoveSubsystem::Get(this);
	const bool bWater = Move && Move->WaterAt(Place, Water) && Water.bWater && Water.SurfaceZ > Place.Z + WaterLeast;
	if (bWater)
	{
		Flat(FVector(Place.X, Place.Y, Water.SurfaceZ + Settings->GroundLift), FVector::UpVector);
		// The projection for a bank stands at the water's height, as a Niagara system's does and as the probe has it:
		// from the bed under deep water its box did not reach the bank (the judge's read).
		Middle.Z = Water.SurfaceZ;
	}
	// What the ground under it asks: how deep the projection goes (GroundDepth, for the picture at its largest), and in
	// water whether it reaches a bank at all. Asked again only when the picture has moved or grown: this runs every
	// frame for as long as the picture shows, and the answer is some dozens of looks at the ground and the water (the
	// judge's read).
	bool bBank = false;
	float Depth = HoldDepth;
	FBSFxBankKnown* Known = Key != 0 ? GroundBanks.Find(Key) : nullptr;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (Known && Known->bWater == bWater && FVector::DistSquared(Known->Place, Middle) < FMath::Square(4.0) && FMath::Abs(Known->Half - HalfSize) <= FMath::Max(4.f, Known->Half * 0.1f))
	{
		bBank = Known->bBank;
		Depth = Known->Depth;
		Known->At = Now;
	}
	else
	{
		// (by its longer side: a shape with an aspect reaches farther across than its width says; the judge's second read)
		bBank = bWater && GroundReachesBank(Place, HalfSize * FMath::Max(Aspect, 1.f), Water.SurfaceZ);
		if (!bWater || bBank)
		{
			Depth = GroundDepth(Middle, FMath::Max(LargestHalf, HalfSize) * FMath::Max(Aspect, 1.f));
		}
		if (Key != 0)
		{
			FBSFxBankKnown& Kept = GroundBanks.FindOrAdd(Key);
			Kept.Place = Middle;
			Kept.Half = HalfSize;
			Kept.Depth = Depth;
			Kept.bWater = bWater;
			Kept.bBank = bBank;
			Kept.At = Now;
		}
	}
	if (bProbe)
	{
		FBSFxGroundDrawn Drawn;
		Drawn.Place = Middle;
		Drawn.bFlat = bWater;
		Drawn.bDecal = !bWater || bBank;
		Drawn.Depth = Depth;
		Drawn.FlatLift = Settings->GroundLift;   // the flat picture on a water is lifted; the decal's middle is not
		Drawn.DecalLift = 0.f;
		Probe(&Drawn);
	}
	if (bWater && !bBank)
	{
		return;
	}
	FBSFxGroundAsk& Ask = GroundAsks.AddDefaulted_GetRef();
	Ask.Place = Middle;
	Ask.HalfSize = HalfSize;
	Ask.Aspect = Aspect;
	Ask.Depth = Depth;
	Ask.Turn = Turn;
	Ask.Cell = Cell;
	Ask.Style = Style;
}

void UBSEffectsSubsystem::FlushGroundPictures()
{
	static const FName AtlasName(TEXT("Atlas"));
	static const FName CellName(TEXT("Cell"));
	static const FName TintName(TEXT("Tint"));
	static const FName LookName(TEXT("Look"));
	static const FName ShadeName(TEXT("Shade"));
	UWorld* World = GetWorld();
	if (GroundAsks.Num() > 0 && World && GroundMaterial && !GroundActor.IsValid())
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags = RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AActor* Made = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params))
		{
#if WITH_EDITOR
			Made->SetActorLabel(TEXT("BSEffectsGround"));
#endif
			USceneComponent* Root = NewObject<USceneComponent>(Made, TEXT("Root"), RF_Transient);
			Made->SetRootComponent(Root);
			Root->RegisterComponent();
			GroundActor = Made;
			// A new holder: the decals of the one that went are gone with it (the judge's read: they were kept, and one
			// dead slot then stopped every picture after it).
			GroundDecals.Reset();
			GroundDecalMaterials.Reset();
		}
	}
	AActor* Holder = GroundActor.Get();
	int32 Shown = 0;
	for (const FBSFxGroundAsk& Ask : GroundAsks)
	{
		if (!Holder)
		{
			break;
		}
		if (!GroundDecals.IsValidIndex(Shown))
		{
			GroundDecals.AddDefaulted();
			GroundDecalMaterials.SetNum(GroundDecals.Num());
		}
		// The slot is new, or what it held is gone: made (again) in place, so the pictures after it are not lost. A decal
		// that lives and has only lost its material keeps its component and gets a new material (the judge's second
		// read: a second component was made, and the first stayed where it was, still shown).
		const bool bNewDecal = !IsValid(GroundDecals[Shown]);
		if (bNewDecal)
		{
			GroundDecals[Shown] = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
		}
		if (bNewDecal || !IsValid(GroundDecalMaterials[Shown]))
		{
			UMaterialInstanceDynamic* Fresh = UMaterialInstanceDynamic::Create(GroundMaterial, this);
			if (AtlasTexture)
			{
				Fresh->SetTextureParameterValue(AtlasName, AtlasTexture);
			}
			GroundDecals[Shown]->SetDecalMaterial(Fresh);
			GroundDecalMaterials[Shown] = Fresh;
		}
		if (bNewDecal)
		{
			GroundDecals[Shown]->SetAbsolute(true, true, true);
			GroundDecals[Shown]->SetupAttachment(Holder->GetRootComponent());
			GroundDecals[Shown]->RegisterComponent();
		}
		UDecalComponent* Decal = GroundDecals[Shown];
		UMaterialInstanceDynamic* Instance = GroundDecalMaterials[Shown];
		// The decal projects along its own X: X straight down, Z along the picture's width (its U), then the turn about up.
		const FQuat Turned = FQuat(FVector::UpVector, Ask.Turn) * FRotator(-90.0, 0.0, 0.0).Quaternion();
		// (The box's Z is the picture's width, its Y the picture's depth across it.)
		// Its X, the box's depth, is what the ground under the picture asks (AddGroundPicture, GroundDepth).
		const FVector Size(FMath::Clamp(Ask.Depth, LeastDepth, MostDepth), Ask.HalfSize * Ask.Aspect, Ask.HalfSize);
		// (A decal's size is read when its render state is made: only a size that changed asks for a new one. Its place
		// and its material's numbers go to the renderer by themselves.)
		const bool bResized = !Decal->DecalSize.Equals(Size, 0.01);
		Decal->DecalSize = Size;
		Decal->SetWorldLocationAndRotation(Ask.Place, Turned);
		Instance->SetVectorParameterValue(CellName, FLinearColor(Ask.Cell.Min.X, Ask.Cell.Min.Y, Ask.Cell.Max.X - Ask.Cell.Min.X, Ask.Cell.Max.Y - Ask.Cell.Min.Y));
		Instance->SetVectorParameterValue(TintName, FLinearColor(Ask.Style.Tint.R, Ask.Style.Tint.G, Ask.Style.Tint.B, Ask.Style.Alpha));
		Instance->SetVectorParameterValue(LookName, FLinearColor(Ask.Style.Erode, Ask.Style.Solid, Ask.Style.Glow, Ask.Style.Core));
		Instance->SetScalarParameterValue(ShadeName, Ask.Style.Shade);
		if (!Decal->IsVisible())
		{
			Decal->SetVisibility(true);
		}
		else if (bResized)
		{
			Decal->MarkRenderStateDirty();
		}
		++Shown;
	}
	for (int32 Index = Shown; Index < GroundDecals.Num(); ++Index)
	{
		if (UDecalComponent* Decal = GroundDecals[Index]; Decal && Decal->IsVisible())
		{
			Decal->SetVisibility(false);
		}
	}
	GroundShown = Shown;
	GroundAsks.Reset();
	if (GroundBanks.Num() > 0)
	{
		// What was known of a picture that is no longer asked for is forgotten.
		const double Now = World ? World->GetTimeSeconds() : 0.0;
		for (auto It = GroundBanks.CreateIterator(); It; ++It)
		{
			if (Now - It->Value.At > 2.0)
			{
				It.RemoveCurrent();
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------ characters take none

void UBSEffectsSubsystem::NoteGroundFigure(AActor* Actor)
{
	if (Actor && Actor->IsA<ACharacter>())
	{
		GroundFigures.Add(Actor);
		GroundFiguresNew.Add(Actor);   // looked at on the next frame, when its parts are there
	}
}

int32 UBSEffectsSubsystem::TakeNoDecals(AActor* Figure, TArray<AActor*>& Attached)
{
	int32 Parts = 0;
	Attached.Reset();
	Figure->GetAttachedActors(Attached, true, true);
	Attached.Add(Figure);
	for (const AActor* Each : Attached)
	{
		TInlineComponentArray<UPrimitiveComponent*> Components(Each);
		for (UPrimitiveComponent* Component : Components)
		{
			++Parts;
			if (Component && Component->bReceivesDecals)
			{
				Component->SetReceivesDecals(false);
			}
		}
	}
	return Parts;
}

void UBSEffectsSubsystem::TickGroundFigures(float DeltaTime)
{
	// bs.fx.GroundOld changed (a test's switch between the two ways): what stands still asks its ground again, and so
	// how it lies; else a circle begun the other way would keep that way until its caster moved (the judge's read).
	if (GroundOld() != bGroundOldWas)
	{
		bGroundOldWas = GroundOld();
		for (FBSFxInstance& Instance : Instances)
		{
			for (FVector& Anchor : Instance.FxAnchor)
			{
				Anchor = FVector(UE_BIG_NUMBER);
			}
		}
	}
	// A ring projected onto the ground would paint the legs of whoever stands in it. Every character's parts (the body,
	// the gear worn later, a weapon in the hand, whatever is attached) are told to take no decal.
	// A new character is looked at on its next frame. The others are gone round a few each frame, because gear and
	// weapons come and go: all of them about twice a second. (Until the judge's read of ground-001 every spawn asked
	// for a look at ALL of them on the next frame, and a streamed-in camp was a row of such frames.)
	TArray<AActor*> Attached;
	if (GroundFiguresNew.Num() > 0)
	{
		for (const TWeakObjectPtr<AActor>& Each : GroundFiguresNew)
		{
			if (AActor* Figure = Each.Get())
			{
				TakeNoDecals(Figure, Attached);
			}
		}
		GroundFiguresNew.Reset();
	}
	if (GroundFigures.Num() == 0)
	{
		GroundFigureParts = 0;
		return;
	}
	// So many each frame that all are looked at in half a second, and at least two.
	const int32 Each = FMath::Clamp(FMath::CeilToInt32(GroundFigures.Num() * FMath::Max(DeltaTime, 0.f) / 0.5f), 2, GroundFigures.Num());
	for (int32 Step = 0; Step < Each && GroundFigures.Num() > 0; ++Step)
	{
		if (GroundFigureNext >= GroundFigures.Num())
		{
			GroundFigureNext = 0;
			GroundFigureParts = GroundFigurePartsNow;   // one round is done: what DescribeGroundPictures says
			GroundFigurePartsNow = 0;
		}
		AActor* Figure = GroundFigures[GroundFigureNext].Get();
		if (!Figure)
		{
			GroundFigures.RemoveAtSwap(GroundFigureNext);
			continue;
		}
		GroundFigurePartsNow += TakeNoDecals(Figure, Attached);
		++GroundFigureNext;
	}
}

FString UBSEffectsSubsystem::DescribeGroundPictures() const
{
	int32 Projecting = 0;
	int32 OnGround = 0;
	for (const FBSFxNiagaraEntry& Entry : NiagaraEntries)
	{
		OnGround += Entry.bGround && Entry.Pictures.Num() > 0 ? 1 : 0;
		Projecting += Entry.bGround && Entry.Pictures.Num() > 0 && Entry.bProjects ? 1 : 0;
	}
	return FString::Printf(TEXT("%s; %d of %d ground systems with flat pictures project them; %d of the sheet's pictures projected last frame (%d decals made, the material %s); %d characters with %d parts take no decal; %d walks of the ground made, %d shared"),
		GroundOld() ? TEXT("AS BEFORE ground-001 (bs.fx.GroundOld 1: flat planes)") : TEXT("projected onto the ground"), Projecting, OnGround, GroundShown, GroundDecals.Num(),
		GroundMaterial ? TEXT("is there") : TEXT("is NOT there"), GroundFigures.Num(), GroundFigureParts, GroundWalksMade, GroundWalksShared);
}
