#pragma once

#include "CoreMinimal.h"

class FJsonObject;

/** What a layer of an effect is made of. */
enum class EBSFxKind : uint8
{
	/** One sprite that faces the camera: a flash, a glow, a rune that flares. */
	Sprite,
	/** One quad lying on the ground under its anchor: a ring, a crack, a circle. */
	Ground,
	/** Small pieces thrown out, once or again and again: sparks, feathers, dust, chips, motes. */
	Crumbs,
	/** A strip swept between two points over time: the arc a blade leaves. */
	Trail,
	/** A quad along the way something flies, on the flyer: the arrow, the bolt's body. */
	Shaft,
	/** A strip behind something that moves: the streak after an arrow, a bolt, a charging boar. */
	Tail,
	/** A shape stretched from its anchor to its "to" anchor, "width" wide, every frame: a line of aim from a shoulder to a target. */
	Span
};

/** Whose point an anchor is. */
enum class EBSFxWho : uint8
{
	Source,
	Target,
	/** What flies (a projectile), in a travel part. */
	Mover
};

/** Which point of a unit. */
enum class EBSFxPoint : uint8
{
	Body,
	Feet,
	Head,
	/** The body's front edge at half height (a boar's snout). */
	Front,
	/** Where a blow from the source meets the body: its near side, a little above its middle. */
	Struck,
	/** The far end of what the main hand holds, from the grip (a blade's point). */
	MainTip,
	/** The end of what the main hand holds that is higher up right now (a staff's head). */
	MainTop,
	MainGrip,
	OffTip,
	OffGrip,
	/** The middle of the face of what the other hand holds: a shield's front (+X in the piece's own space, shields-001). */
	OffFace,
	/** A socket of the body's skeleton, by name. */
	Socket
};

struct FBSFxAnchor
{
	EBSFxWho Who = EBSFxWho::Source;
	EBSFxPoint Point = EBSFxPoint::Body;
	FName Socket;
	/** Forward, right, up from the point, in centimetres, by the way the unit faces. */
	FVector Offset = FVector::ZeroVector;
};

/** Which way crumbs are thrown. */
enum class EBSFxThrow : uint8
{
	/** Every way. */
	Out,
	Up,
	/** Along the blow: from the source through the target. */
	Away,
	/** Back at where the blow came from. */
	Back,
	/** Flat, every way along the ground. */
	Ring,
	/** Against the way the anchor moves (dust kicked up behind a runner). */
	Behind
};

/** How a piece of small life moves (BSEffectsLife.cpp): none is a thrown piece, as crumbs are. */
enum class EBSFxFly : uint8
{
	None,
	/** A butterfly: from flower to flower about its home, bobbing with its beats, now and then a glide. */
	Flutter,
	/** A bird high over a tower: round its home on a circle of its own, beats and glides. */
	Circle,
	/** A flock that crosses the sky in a loose wedge, all one way, and is gone. */
	Cross,
	/** Birds that sit on the road or a roof until somebody comes near, then burst up and climb away. */
	Flush,
	/** Pigeons that walk and peck about their home, scatter when somebody comes near and come down again. */
	Walk,
	/** A petal or a leaf that sways and tumbles down from its tree and is carried by the wind. */
	Drift,
	/** A firefly or a mote in a sunbeam: slow, wandering, hardly moving. */
	Hover,
	/** A dragonfly: stands still in the air, darts to another point, stands again. */
	Dart
};

/** Where a piece of small life may be made: anywhere, only where the sun reaches it, only in shade. */
enum class EBSFxNeeds : uint8
{
	Any,
	Sun,
	Shade
};

/** One layer of an effect, as a row of effects.json writes it. Centimetres, seconds, degrees. */
struct FBSFxLayer
{
	EBSFxKind Kind = EBSFxKind::Sprite;
	FName Cell = TEXT("disc");
	/** A colour of the row's palette ("main", "second", "spark", "dust", "dark"), or a colour of its own. */
	FName TintKey = TEXT("main");
	bool bOwnTint = false;
	FLinearColor OwnTint = FLinearColor::White;
	float Glow = 1.5f;
	float Core = 0.5f;
	float Solid = 0.f;
	float Shade = 0.35f;

	/** When it begins, from the part's own zero (a swing's zero is the blow: negative is before it). */
	float At = 0.f;
	/** How long it lasts; a lasting part's layer lasts as long as the part and Life is not read. */
	float Life = 0.2f;
	float LifeMax = 0.2f;
	float FadeIn = 0.02f;
	/** Negative: six tenths of its life. */
	float FadeOut = -1.f;
	FVector2f Size = FVector2f(40.f, 40.f);
	float Aspect = 1.f;
	FVector2f Erode = FVector2f(0.f, 0.f);
	FBSFxAnchor Anchor;
	/** It goes with its anchor (a glow on a staff) or stays where it began (a flash where the blow fell). */
	bool bFollow = false;
	float Roll = 0.f;
	bool bRollRandom = false;
	float Spin = 0.f;
	/** The size swells by this share, this many times a second. */
	FVector2f Pulse = FVector2f(0.f, 0.f);
	/** A sprite turned to lie along the blow instead of facing the camera squarely. */
	bool bAlongBlow = false;
	/** With bAlongBlow: the blow's line as the camera sees it, at its whole length. An arrow's flight seen from behind
	 *  the archer is a line straight into the picture and a streak along it would be a dot; this one stands up the
	 *  screen through what was struck, and lies level for whoever sees the shot from the side. */
	bool bOnScreen = false;
	/** Its anchor is lifted by Lift.X at its beginning and by Lift.Y when Life is over (a shard that falls: [1100, 0]). */
	FVector2f Lift = FVector2f(0.f, 0.f);
	bool bHasLift = false;
	/** The lift quickens like a fall instead of going evenly. */
	bool bLiftFall = false;
	/** Degrees more of roll for each blow of a skill of several (Twin Cut's second cut crosses its first). */
	float RollStep = 0.f;
	/** A ground layer that lies level at its anchor's own height and looks for no ground (on water). */
	bool bFlat = false;
	/** A sprite drawn as so many upright cards crossed about the world's up through its middle, fixed in the world and
	 *  turning by "spin": a body that holds from any side (a crystal: 2). 0: one card that faces the camera. */
	int32 Cross = 0;

	// The world's loose pieces (BSEffectsWorld.cpp); a skill's effect does not read these.
	/** The share of the zone's wind that carries it (a chimney's smoke: 1). */
	float Wind = 0.f;
	/** The share of what carries the whole burst that it takes (a stream's current under a ring: 1). */
	float Carry = 0.f;
	/** The sun lights it: where the sun does not reach it is dimmer (dust, spray). The one material knows no shade. */
	bool bLit = false;
	/** A piece on a surface is turned so that its shape's width lies along the way the body goes (a skid's mark, a wake);
	 *  in a skill's effect: along the way its source faces (the arc a creature will strike). */
	bool bHeading = false;
	/** A sprite that stands upright and turns only about the world's up to face the camera (a flame, a jet of water). */
	bool bUpright = false;
	/** An upright sprite stands on its foot: its middle is lifted by this share of its half height, so the shape's own
	 *  foot stays on its anchor whatever its size (a splash's crown: 0.62; a flame: 0.7). */
	float Foot = 0.f;
	/** A standing sprite is at least this many centimetres across for each centimetre it is from the camera: a fire on a
	 *  tower keeps a size on the screen and is found from the road below (0.03: 9 m at 300 m). */
	float FarGrow = 0.f;
	/** Thrown "ring" with a radius: only so many ways, evenly round, each piece leaving from the radius (a fountain's five threads). */
	int32 Spokes = 0;
	/** A standing sprite that is drawn only from farther off than this, coming in over the next quarter of it (cm): what
	 *  stands in from far for the loose pieces a place throws only near (a beacon's column of smoke). */
	float FarFrom = 0.f;
	/** 0 to 1: how often a burst has this layer at all (a tuft of grass under some hoof falls, not under each). */
	float Chance = 1.f;

	// Small life (BSEffectsLife.cpp): a piece that flies, walks or drifts by a way of its own.
	EBSFxFly Fly = EBSFxFly::None;
	/** What it is drawn as while it flies: a body of effects_bodies.json (a butterfly's two wings, a bird); none: one quad of Cell. */
	FName Body;
	/** What it is drawn as while it sits or walks: an upright card of this shape, seen from the side (a pigeon). */
	FName Sit;
	/** Wing beats a second (least, most); "flap_deg": how far each wing swings from its rest, up and down. */
	FVector2f Flap = FVector2f(0.f, 0.f);
	float FlapDegrees = 40.f;
	/** Its flight's height over its home (cm): least, most. */
	FVector2f Height = FVector2f(0.f, 0.f);
	/** How far from its home it goes (cm): least, most (a butterfly's flowers, a bird's circle, a pigeon's yard). */
	FVector2f Roam = FVector2f(200.f, 200.f);
	/** Somebody this near makes it fly up and away (cm); 0: nothing frightens it. */
	float Flee = 0.f;
	/** The sway of a drifting petal (cm/s), the bob of a butterfly's beats (cm/s). */
	float Sway = 0.f;
	/** The colours a piece takes, one at random (written as colours, not palette keys); none: the layer's tint. */
	TArray<FLinearColor> Tints;
	/** At most so many pieces of this layer live in the world at once; 0: only the life's own budget. */
	int32 Most = 0;
	EBSFxNeeds Needs = EBSFxNeeds::Any;
	/** A firefly's blink: the share of the time it glows, and blinks a second; 0: steady. */
	FVector2f Blink = FVector2f(0.f, 0.f);
	/** "least_px": the least it is drawn on the screen, its length in pixels; from farther off it is drawn bigger than it is,
	 *  so that a butterfly far off is still a few pixels and never less (a speck under a pixel is not drawn by the screen). */
	float LeastPixels = 0.f;

	// Crumbs.
	int32 Count = 6;
	/** Above 0: another Count every so many seconds while the part lasts. */
	float Every = 0.f;
	FVector2f Speed = FVector2f(200.f, 400.f);
	EBSFxThrow Throw = EBSFxThrow::Out;
	float Spread = 60.f;
	float Gravity = -600.f;
	float Drag = 2.f;
	/** Above 0 a crumb is drawn as a streak this many seconds of its own flight long. */
	float Stretch = 0.f;
	/** Crumbs begin within this distance of the anchor. */
	float Radius = 0.f;
	/** They begin on the radius and are drawn in to the anchor (light gathering before a cast). */
	bool bInward = false;

	// Trail: the strip between Anchor (the grip) and To (the tip).
	FBSFxAnchor To;
	/** The sweep is recorded from Window.X to Window.Y seconds about the blow. */
	FVector2f Window = FVector2f(-0.12f, 0.03f);
	/** The strip begins this share of the way from grip to tip, and ends this share past the tip. */
	float Inner = 0.3f;
	float Reach = 1.05f;

	// Shaft and tail.
	float Length = 80.f;
	float Width = 10.f;
	/** A tail keeps this many seconds of the way behind. */
	float LengthSeconds = 0.08f;
};

/** A part of a row: what plays at one moment of a skill. */
struct FBSFxPart
{
	TArray<FBSFxLayer> Layers;
	bool IsEmpty() const { return Layers.Num() == 0; }
};

/** The moments of a skill an effect can hang on. */
enum class EBSFxMoment : uint8
{
	/** While a cast runs, from its start to its end or its breaking. */
	Cast,
	/** About the blow of a swing: the blade's arc. */
	Swing,
	/** As something leaves the hand: an arrow off the string, a bolt off the staff. */
	Release,
	/** While it flies. */
	Travel,
	/** Where and when the blow lands. */
	Impact,
	/** While a creature shows what is coming. */
	Tell,
	/** While it charges (a creature's rush; a hero carried by his own charge, dash or leap). */
	Rush,
	/** As a skill is used, at whoever uses it: a one-shot whatever its cast time. */
	Begin,
	/** A circle laid on the ground for a time (Quiet Ground). */
	Ground,
	/** A place that breathes, for as long as it is switched on (a chimney's smoke, a fountain, a fire): the world's own. */
	Stand,
	Count
};

/** How hard the camera trembles, as the design names it. */
enum class EBSFxShake : uint8
{
	None,
	Light,
	Medium,
	Heavy
};

/** One skill's effects: a row of effects.json. */
struct FBSFxRow
{
	FName Id;
	FString Name;
	/** The design's sentence for it (effect_look), kept beside the row for whoever reads the file. */
	FString Look;
	FName Palette;
	TMap<FName, FLinearColor> Colours;
	FBSFxPart Parts[static_cast<int32>(EBSFxMoment::Count)];
	/** The hold of both bodies when the blow lands, seconds (the design's hit_stop_ms). */
	float HoldSeconds = 0.f;
	EBSFxShake Shake = EBSFxShake::None;
	/** Only the last blow of several shakes (Six Cuts). */
	bool bShakeOnLastHitOnly = false;
	/** Where what flies is seen to leave from, how high its way arcs (cm at the middle), and how long it takes to join combat's own straight line. */
	FBSFxAnchor TravelFrom;
	float TravelArc = 0.f;
	float TravelBlend = 0.12f;
	/** A fan: so many flyers are always seen to leave, over so many degrees; those combat sent none of fly so far at this speed and strike the ground. */
	int32 FanCount = 0;
	float FanDegrees = 50.f;
	float FanRange = 1400.f;
	float FanSpeed = 5000.f;

	const FBSFxPart& Part(EBSFxMoment Moment) const { return Parts[static_cast<int32>(Moment)]; }
	FLinearColor Colour(FName Key) const;
};

/**
 * Every skill's effects, read once from Content/BrokenSky/Data/effects.json, which Tools/Effects/make_effects.py
 * writes from the design (design/classes.json, creatures.json: the look in words, hit_stop_ms, camera_shake) and
 * the effects' own table (Tools/Effects/effects_table.py: the layers and the colours).
 */
struct BROKENSKY_API FBSEffectsData
{
	TMap<FName, FBSFxRow> Rows;
	bool bLoaded = false;
	int32 NumLayers = 0;
	/** What the file had that this code does not know (a kind, an anchor, a cell): said once in the log, never fatal. */
	TArray<FString> Problems;

	void Load();
	const FBSFxRow* Find(FName Id) const { return Rows.Find(Id); }

	static const TCHAR* MomentWord(EBSFxMoment Moment);
	static bool ParseMoment(const FString& Word, EBSFxMoment& OutMoment);
	static EBSFxShake ParseShake(const FString& Word);
	/** A part of this moment lasts until it is told to end. */
	static bool IsLasting(EBSFxMoment Moment);

	/** "source.feet", "target.struck", "mover.body", "source.socket:hand_r": who and which point of them. */
	bool ReadAnchor(const FString& Text, FBSFxAnchor& OutAnchor, const FString& Where);

private:
	bool ReadLayer(const TSharedPtr<FJsonObject>& Object, FBSFxLayer& OutLayer, const FString& Where, bool bLasting);
};
