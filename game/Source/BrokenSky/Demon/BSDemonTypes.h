#pragma once

#include "CoreMinimal.h"

/** Why a hero may not do a thing of the demon's quest now (none: he may). */
enum class EBSDemonRefusal : uint8
{
	None,
	NoHero,
	Dead,
	Far,
	/** The stone is dark for him already. */
	Done,
	/** Not all five stones are dark for him yet. */
	NotReady,
	/** He has had the demon's reward: the pentagram is quiet for him. */
	Rewarded,
	/** He is not in the arena, or the way back is not open yet. */
	NotThere,
	/** A trip of his is under way. */
	Busy,
	/** No ground with room for him where he would arrive. */
	Room,
	/** He owes nothing to choose (or chose already). */
	NothingOwed
};

/** Where the fight in the arena is (the same on every machine: the server tells the clients). */
enum class EBSDemonPhase : uint8
{
	/** Nobody is in the arena: no demon stands there. */
	Absent,
	/** He kneels in the middle, his sword on his back, untouchable, until a hero has come. */
	Kneeling,
	/** He rises, roars and draws (Awakening, IntroSeconds): untouchable, he does nothing. */
	Rising,
	/** The fight. */
	Fighting,
	/** He has fallen: flames and the dissolve, the sword flung away. */
	Dying,
	/** He is gone; the sword burns out; the way back is open. */
	Gone
};

/** One of the five red stones (demon.json "stones"; Tools/Demon/make_demon.py chose where). */
struct FBSDemonStone
{
	FName Id;
	/** The stone's pivot (under the ground since demon-stones-001: its foot is seated in it), and the way its carved face
	 *  looks. */
	FVector Location = FVector::ZeroVector;
	float Yaw = 0.f;
	/** The ground at its middle as make_demon.py planned it: where the press's flash plays when no landscape is found. */
	float GroundZ = 0.f;
	/** The nearest place of the design, for the log. */
	FString Near;
};

/** Everything of demon.json. */
struct FBSDemonData
{
	TArray<FBSDemonStone> Stones;
	/** How far from a stone's middle F woke the first stone (a hero's feet, flat), on every bearing. A bigger stone's
	 *  reach on a bearing is this and its edge's growth there (StoneReachTowards). */
	float StoneReachCm = 260.f;
	/** The stones' size: their mesh is drawn and collides at this scale (9 Dec 2026, demon-stones-001: three times
	 *  bigger). make_demon.py grows the in-the-way radius, the ground's rules and the seat with it. */
	float StoneScale = 1.f;
	/** Nothing of the zone stands within this of a stone's middle (BSDemonExpect clear). */
	float StoneClearCm = 120.f;
	/** The stone's mesh at its own size, on bearings from its carved face (+X) towards +Y, evenly apart (72: 5 degrees;
	 *  assets/creatures/demon/props/bl_stone_outline.py through make_demon.py): its edge seen from above (cm from the
	 *  pivot), and the widest point of its foot (X: cm from the pivot, Y: cm over it; BSDemonExpect seated). */
	TArray<float> StoneOutlineCm;
	TArray<FVector2D> StoneFootCm;

	/** A hero's bearing from a stone (feet flat), in degrees from its carved face towards +Y, 0 to 360. */
	double StoneBearingOf(int32 Index, const FVector& Feet) const;
	/** The first stone's edge seen from above on a bearing from its carved face (any degrees; cm from its pivot, between
	 *  the two bearings of its outline round it; 0 with no outline). Times StoneScale: the stone's edge now. */
	float StoneEdgeAt(double BearingDeg) const;
	/** A stone's reach on a bearing from its carved face (any degrees): the first stone's reach and the growth of the
	 *  stone's edge there. The reach of before with no outline. */
	float StoneReachAt(double BearingDeg) const;
	/** How near a stone's middle a hero at Feet must stand to wake it (flat): its reach on his bearing from it, so he
	 *  wakes the bigger stone from as far from its edge as he did the first one (demon-stones-001). */
	float StoneReachTowards(int32 Index, const FVector& Feet) const;
	/** How far (flat, cm) a hero's feet stand outside a stone's reach: 0 within it, else the distance to the nearest
	 *  point of its edge (sampled every half degree). The server's slack is taken from this, so it is the same 150 cm
	 *  on every side, where the reach narrows as well. */
	float StoneGapTo(int32 Index, const FVector& Feet) const;

	/** The pentagram in the wood: its middle on the ground, its turn, its radius, how near its middle a hero stands to
	 *  summon, how near its edge to look at it, and where one who comes back from the arena (or falls there) stands. */
	FVector Pentagram = FVector::ZeroVector;
	float PentagramYaw = 0.f;
	float PentagramRadiusCm = 175.f;
	float CentreReachCm = 70.f;
	float PentagramReachCm = 330.f;
	FVector BackStand = FVector::ZeroVector;
	float BackYaw = 0.f;

	/** The arena: the middle of its floor, its radius (the fire's ring), where a hero arrives and faces, and how near
	 *  the portal (in the middle, when it is open) a hero stands to go back. */
	FVector Arena = FVector::ZeroVector;
	float ArenaRadiusCm = 2400.f;
	FVector ArenaArrive = FVector::ZeroVector;
	float ArenaArriveYaw = 0.f;
	float PortalReachCm = 300.f;

	/** The creature (design/creatures.json) and the reward. */
	FName Creature = TEXT("cr_demon");
	int32 RewardExperience = 0;
	/** A class's id to the demon's weapon for it. */
	TMap<FName, FName> Weapons;
	FName Necklace;

	bool IsValid() const { return Stones.Num() == 5 && !Pentagram.IsZero() && !Arena.IsZero(); }
	int32 FindStone(FName Id) const { return Stones.IndexOfByPredicate([Id](const FBSDemonStone& Each) { return Each.Id == Id; }); }
};
