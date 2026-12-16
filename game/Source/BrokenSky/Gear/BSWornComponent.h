#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DeveloperSettings.h"
#include "BSItemTypes.h"
#include "BSWornComponent.generated.h"

class UMaterialInterface;
class USkeletalMesh;
class USkeletalMeshComponent;

/**
 * How a worn item is seen on a body (agents/reports/GEAR-WORN.md): a small skinned mesh cut from that body's own
 * surface, drawn over it and led by its pose, in the item's material. As text in Config/DefaultGame.ini:
 *   [/Script/BrokenSky.BSWornSettings]
 *   +WornLooks=(ItemId="it_wyrmscale_gloves",Slot=Hands,Piece="Med5Hands",bBody=True)
 * The mesh is found by a rule, not by a row: <WornFolder>/<Piece>/SK_<Body>_<Piece>, where <Body> is the name of the
 * mesh the hero wears at that moment without its SK_ (HumanMan, WarPigWoman). Two items may share
 * a Piece and differ in their Material.
 */
USTRUCT(BlueprintType)
struct FBSWornLook
{
	GENERATED_BODY()

	/** The item's id in design/items.json. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	FName ItemId;

	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	EBSEquipSlot Slot = EBSEquipSlot::None;

	/** The shell's name: the folder under WornFolder and the end of each body's mesh name. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	FName Piece;

	UPROPERTY(EditAnywhere, Config, Category = "Worn", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath Material;

	/** This piece is not drawn further from the camera than this. 0: the settings' MaxDrawDistance. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn", meta = (ClampMin = "0", Units = "cm"))
	float DrawDistance = 0.f;

	/**
	 * It casts a shadow of its own nearer than the settings' ShadowDistance: for a piece that changes the outline (a
	 * cloak, which is wider than the legs under it). A shell on the skin (bracers, gloves, a tabard) needs none.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	bool bShadow = false;

	/** Worn by the player's hero from his bag, it takes his guild's colours (+GuildColours=): the guild tabard. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	bool bGuildColours = false;

	/**
	 * It takes a body part's place (the armour, armour-001): on a body in parts (+BodyParts=) the bare part of its
	 * slot is not drawn while it is worn. Such a piece is the body there: it is always made (never "only near"), drawn
	 * as far as the body and casts the body's shadow. With no Material it is drawn in its mesh's own.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	bool bBody = false;

	/**
	 * A piece's shape for what is fitted to it ("Ord2"): over a chest piece, a piece whose row says bFitsChest is the
	 * mesh fitted to it (the cloak); under trousers, a body part OnlyWith=Legs is the cut for them (the shin).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	FName Fit;

	/**
	 * Its mesh is the one fitted to what is worn on the chest (a cloak over a jacket): SK_<Body>_<Piece>_<Fit>, the
	 * chest piece's Fit, or SK_<Body>_<Piece>_Bare over a bare torso. A body that has no such mesh wears
	 * SK_<Body>_<Piece>, as any piece.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	bool bFitsChest = false;

	/**
	 * The item is cloth of its own colours (the ten cloaks, armour-001): Colour on the cloth's field and TrimColour on
	 * its trim, through the cloth master's mask (M_WornCloth: the colour picture's alpha), whoever wears it. A guild's
	 * dye or a test's BSWornDye goes over them while it lasts; taken off, the item's own come back.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	bool bOwnColours = false;

	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	FLinearColor Colour = FLinearColor::White;

	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	FLinearColor TrimColour = FLinearColor::White;
};

/**
 * A part of a body in parts (the heroes, armour-001), as rows in Config/DefaultGame.ini:
 *   +BodyParts=(Part="Torso",Slot=Chest)
 * The body's own mesh SK_<Body> is its head, which leads; beside it, in its folder, lie SK_<Body>_<Part>. A part is
 * drawn, led by the head's pose, until a piece whose row says bBody is worn in its slot. A body with no such meshes is
 * whole and nothing changes for it.
 */
USTRUCT(BlueprintType)
struct FBSBodyPart
{
	GENERATED_BODY()

	/** The end of the part's mesh name: SK_<Body>_<Part>. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	FName Part;

	/** A piece with bBody worn in this slot takes the part's place. None: nothing hides it (a tail). */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	EBSEquipSlot Slot = EBSEquipSlot::None;

	/**
	 * Drawn only while a piece with bBody is worn in this slot, in the mesh cut for that piece: SK_<Body>_<Part>_<Fit>,
	 * the piece's Fit (design point 3: the body's own shin under trousers over bare feet, Part="Shin", Slot=Feet,
	 * OnlyWith=Legs). None: the part is drawn while its own slot is bare.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	EBSEquipSlot OnlyWith = EBSEquipSlot::None;

	/**
	 * A second slot whose piece with bBody takes the part's place too (armour-swap-001, F3: the bare foot's cuff, the
	 * top of the foot above the bare leg's lowest point, Part="Cuff", Slot=Feet, AlsoSlot=Legs: drawn only while the
	 * feet and the legs are both bare; under trousers the shin cut for them carries it). Such a row goes with its Slot's
	 * part and is not counted as a place of its own (CountParts). None: only Slot hides it.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	EBSEquipSlot AlsoSlot = EBSEquipSlot::None;
};

/**
 * Who wears what among the AI players (the crowd), as rows in Config/DefaultGame.ini:
 *   +CrowdWear=(ItemId="it_roadwardens_cloak",Share=0.6,bDye=True)
 * Each row dresses Share of the AI players it may dress, chosen by the hero's name (the same hero wears the same
 * each time he comes into the world); a slot dressed by a row above is left as it is.
 */
USTRUCT(BlueprintType)
struct FBSCrowdWear
{
	GENERATED_BODY()

	/** An item with a +WornLooks= row; its slot is that row's. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	FName ItemId;

	/** Of the AI players this row may dress, this share wears it (0 to 1). */
	UPROPERTY(EditAnywhere, Config, Category = "Worn", meta = (ClampMin = "0", ClampMax = "1"))
	float Share = 0.f;

	/** Only AI players of these levels (armour-001: no cloak before level 2, the dearer cloaks later; lane light's C3). */
	UPROPERTY(EditAnywhere, Config, Category = "Worn", meta = (ClampMin = "1"))
	int32 FromLevel = 1;

	UPROPERTY(EditAnywhere, Config, Category = "Worn", meta = (ClampMin = "1"))
	int32 ToLevel = 99;

	/** Only heroes of these classes (cl_archer); none: every class. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	TArray<FName> Classes;

	/** Only members of these guilds, by the name a hero's identity holds ("Five Hands"); none: anyone. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	TArray<FString> Guilds;

	/** Only a guild's members. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	bool bGuildOnly = false;

	/** In his guild's colours (+GuildColours=), or, in no guild, in one of the +FreeColours= chosen by his name. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	bool bDye = false;

	/** One of these items, chosen by his name, in place of ItemId (the ten cloaks: each its own colour). */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	TArray<FName> OneOf;
};

/**
 * An armour set the AI players wear by their level (armour-001), as rows in Config/DefaultGame.ini:
 *   +CrowdSets=(Items=("it_watchmans_jerkin","it_watchmans_gloves","it_watchmans_breeches","it_watchmans_boots"),FromLevel=1,ToLevel=3)
 * An AI player of a level from FromLevel to ToLevel wears one of the sets of his level whole, chosen by his name, or
 * (CrowdMixedShare of them) a piece of one of them in each place: pieces of two or more sets.
 */
USTRUCT(BlueprintType)
struct FBSCrowdSet
{
	GENERATED_BODY()

	/** The set's pieces, each an item with a +WornLooks= row (its slot is that row's). */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	TArray<FName> Items;

	UPROPERTY(EditAnywhere, Config, Category = "Worn", meta = (ClampMin = "1"))
	int32 FromLevel = 1;

	UPROPERTY(EditAnywhere, Config, Category = "Worn", meta = (ClampMin = "1"))
	int32 ToLevel = 99;
};

/** Two colours of cloth (linear): a guild's, by its name, or one of the colours of those in no guild. */
USTRUCT(BlueprintType)
struct FBSWornColours
{
	GENERATED_BODY()

	/** The guild's name as a hero's identity holds it; for +FreeColours= only a word for the log. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	FString Guild;

	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	FLinearColor Main = FLinearColor::White;

	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	FLinearColor Trim = FLinearColor::White;
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Broken Sky Worn Pieces"))
class BROKENSKY_API UBSWornSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSWornSettings* Get() { return GetDefault<UBSWornSettings>(); }

	/** The item's first row. */
	const FBSWornLook* FindLook(FName ItemId, int32* OutIndex = nullptr) const;
	const FBSWornColours* FindGuildColours(const FString& Guild) const;

	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	TArray<FBSWornLook> WornLooks;

	/** The parts of a body in parts, beside its head (armour-001). */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	TArray<FBSBodyPart> BodyParts;

	/** AI players are dressed by the +CrowdWear= rows when they come into the world. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	bool bDressCrowd = false;

	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	TArray<FBSCrowdWear> CrowdWear;

	/** The armour the AI players wear by their level (armour-001): dressed before the +CrowdWear= rows. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	TArray<FBSCrowdSet> CrowdSets;

	/** Of the AI players a +CrowdSets= row dresses, this share wears pieces of two or more sets of their level. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn", meta = (ClampMin = "0", ClampMax = "1"))
	float CrowdMixedShare = 0.f;

	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	TArray<FBSWornColours> GuildColours;

	/** Cloth dyed for one in no guild: one of these, chosen by his name. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	TArray<FBSWornColours> FreeColours;

	/** The player's hero wears what his bag says is worn (the slots that have +WornLooks= rows). */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	bool bFollowBag = true;

	/**
	 * A camera that moves further than this in one frame has cut: every worn piece looks at its distance at once,
	 * not at its next look a fifth of a second later (UBSWornSubsystem).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Worn", meta = (ClampMin = "0", Units = "cm"))
	float CameraCutDistance = 1000.f;

	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	FString WornFolder = TEXT("/Game/BrokenSky/Gear/Worn");

	/**
	 * A worn piece is not drawn further from the camera than this (a row's own DrawDistance comes first). 0: always.
	 * Small pieces (cuffs, gloves) are a few pixels at 30 m; a cloak or a tabard changes the outline and wants more.
	 * The renderer itself hides and shows it at that distance, every frame.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Worn", meta = (ClampMin = "0", Units = "cm"))
	float MaxDrawDistance = 3000.f;

	/**
	 * A piece whose row says bShadow casts a shadow only nearer than this (0: never); it stops beyond KeepFactor times
	 * this, so that one who stands at the edge does not flicker. The body under it casts its own.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Worn", meta = (ClampMin = "0", Units = "cm"))
	float ShadowDistance = 0.f;

	/**
	 * A piece exists as a component only while its hero is near the camera (looked at five times a second): beyond
	 * that nothing of it is left, no component to move with the body, no draw, and a cloak's chain does not sway. Off:
	 * every worn piece is a component for good and is only not drawn far away.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Worn")
	bool bMakeOnlyNear = true;

	/**
	 * A piece is made when its hero comes within this many times its draw distance, before the renderer shows it at
	 * the draw distance itself: so it is there on time, however the five looks a second fall.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Worn", meta = (ClampMin = "1.0"))
	float MakeAhead = 1.1f;

	/** A piece that exists is kept until its hero is this many times further than where it was made. */
	UPROPERTY(EditAnywhere, Config, Category = "Worn", meta = (ClampMin = "1.0"))
	float KeepFactor = 1.15f;
};

/**
 * What a hero wears, seen on his body. Put on any character whose mesh is on the heroes' skeleton; one skinned mesh
 * component per slot that has something to show, each led by the body's pose (no animation of its own). When the body
 * changes (another race, a class's outfit) the pieces are found again for the new body. Game thread only.
 */
UCLASS(ClassGroup = (BrokenSky), meta = (BlueprintSpawnableComponent))
class BROKENSKY_API UBSWornComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSWornComponent();

	/** Wear an item in its slot (the slot is the item's row's); NAME_None with a slot takes that slot's piece off. */
	UFUNCTION(BlueprintCallable, Category = "Worn")
	bool SetWorn(FName ItemId, EBSEquipSlot Slot = EBSEquipSlot::None);

	/**
	 * The colours of what is worn in a slot (a guild's tabard and cloak on an AI player): given to that slot's piece
	 * as custom primitive data, floats 0 to 3 the main colour (r, g, b, and 1 for "coloured") and 4 to 7 the trim's.
	 * The piece's material shows them where it has vector parameters read from primitive data: WornColour at index
	 * 0 and WornColour2 at index 4. No material is made per hero, so it costs no draw and no object.
	 * Colours given to an empty slot are those of the item put on next; another item in the slot, or none, clears them.
	 */
	void SetColours(EBSEquipSlot Slot, const FLinearColor& Main, const FLinearColor& Trim);

	/** The slot's piece shows its texture's own colours again. */
	void ClearColours(EBSEquipSlot Slot);

	/**
	 * Worn items (slots with an item that has a row), pieces that are components now, of those drawn in the last
	 * quarter of a second, items with no component because he is beyond their distance, and items this body has no
	 * mesh for (worn and never seen: a fault of the content).
	 */
	void Count(int32& OutWorn, int32& OutPieces, int32& OutDrawn, int32& OutFar, int32& OutMissing, int32& OutShadows) const;

	/** One line per slot that has an item: the item, the mesh, the material, or why nothing shows. */
	UFUNCTION(BlueprintCallable, Category = "Worn")
	FString Describe() const;

	/**
	 * A body in parts (armour-001): the parts this body has beside its head, those drawn bare now, and those whose
	 * place a worn piece has taken. OutLine names them ("Torso bare, Legs under Ord2Legs"). False: the body is whole.
	 * OutWrong: the parts that go with another's place (AlsoSlot: the foot's cuff), not counted in the others, drawn
	 * where they should not be or not drawn where they should (a fault of its own: the counts can all hold beside it).
	 */
	bool CountParts(int32& OutParts, int32& OutBare, int32& OutUnder, FString* OutLine = nullptr, int32* OutWrong = nullptr) const;

	/** The item worn in a slot (NAME_None: nothing). */
	FName GetWorn(EBSEquipSlot Slot) const;

	/** The slot has colours of its own (SetColours, the crowd's dye), and whether DressAsCrowd put its item on. */
	bool IsDyed(EBSEquipSlot Slot) const { return Colours.Contains(static_cast<int32>(Slot)); }
	bool IsFromCrowd(EBSEquipSlot Slot) const { return FromCrowd.IsValidIndex(static_cast<int32>(Slot)) && FromCrowd[static_cast<int32>(Slot)]; }

	/**
	 * The item in the slot has a mesh for the body he wears now, made or not (a piece beyond its distance still counts):
	 * the hero stows his shield over a cloak by it.
	 */
	bool HasPiece(EBSEquipSlot Slot) const;

	/**
	 * The fit of the jacket he wears on this body ("Ord2": its row's Fit), None with none: a stowed weapon sits on the
	 * body's "<stow socket><Fit>" where it has one (armour-001: each of the modular bodies has one a jacket, fitted to it).
	 */
	FName ChestFit() const;

	/** Dresses an AI player by the +CrowdWear= rows (the slots those rows fill; others stay as they are). */
	void DressAsCrowd();

	/** Takes off what DressAsCrowd put on, with its colours. */
	void UndressCrowd();

	/**
	 * Arms an AI player with one of the weapons by the players' rules (UBSGearSettings::CrowdWeapon: his class, his
	 * level, a tier drawn by his name; MostTier above 0: the best his class and level have up to that tier). Returns the
	 * weapon's item id, none if he keeps his class's row. A knight carries one of the shields by the same rules
	 * (UBSGearSettings::CrowdShield, shields-001), or Shield where it is given (the cost test's stand).
	 */
	FName ArmAsCrowd(int32 MostTier = 0, FName Shield = NAME_None);

	/** The weapon ArmAsCrowd gave him; none if it gave him none. */
	FName GetCrowdWeapon() const { return CrowdWeapon; }

	/** The shield ArmAsCrowd gave him (shields-001); none if it gave him none. */
	FName GetCrowdShield() const { return CrowdShieldId; }

	/** The camera has cut (UBSWornSubsystem): distances and pieces looked at now. */
	void CameraCut();

	/**
	 * The hero has put on another body (or his first): what is worn and, on a body in parts, its bare parts are found
	 * for it now, not at the next look a fifth of a second later.
	 */
	void BodyChanged();

	/**
	 * The meshes and materials that this list of worn items (by slot, as IBSHeroPawn::ShowGearList takes it) needs on the
	 * body he has now, loaded in the background (piece MM). True: they are in memory, or will not come: he can be dressed
	 * now, and no frame waits for the disk. False: ask again next frame. Nothing is put on here.
	 */
	bool LoadAhead(const TArray<FName>& Ids);

	/** The meshes of a body's bare parts, beside its own (SK_<Body>_<Part>): for loading them ahead (UBSWardrobe). */
	static void PartPaths(const FSoftObjectPath& BodyMesh, TArray<FSoftObjectPath>& Out);

	/** His pieces and bare parts keep up with the body as bs.Worn.FollowerTick asks now (armour-002: the crowd's cost). */
	void FollowersAsAsked();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

private:
	USkeletalMeshComponent* GetBody() const;

	/** LoadAhead: the list and the body it was asked for, and what holds the meshes in memory. */
	TArray<FName> AheadIds;
	TWeakObjectPtr<const USkeletalMesh> AheadOn;
	TSharedPtr<struct FStreamableHandle> Ahead;

	/** Unlinks a slot's piece from its leader and destroys it (if it is still there); bChainsChanged if one went. */
	void RemovePiece(int32 Index, bool& bChainsChanged);
	/** The same for a bare part of a body in parts. */
	void RemovePart(int32 Row, bool& bChainsChanged);
	/** A follower of the body's pose, attached to it, with no collision and the body's bounds. */
	USkeletalMeshComponent* MakeFollower(USkeletalMeshComponent* Body);
	/** The mesh and material of the item in a slot for this body, looked for once and held (KeptMeshes). */
	void FindKept(int32 Index, const FBSWornLook* Look, USkeletalMesh* BodyMesh, const FString& BodyName, FName Fit);
	/** The bare parts' meshes beside this body's head, looked for once a body. */
	void FindParts(USkeletalMesh* BodyMesh);
	/** The meshes of the parts OnlyWith a slot, cut for the piece worn there now (SK_<Body>_<Part>_<Fit>). */
	void FitParts(const USkeletalMesh* BodyMesh);
	/** The slot wears a piece that takes the bare part's place on the body he has now. */
	bool IsBodyPiece(int32 Index) const;
	/** The player's hero: the bag's worn items in the slots that have looks, and the guild tabard's colours. */
	void FollowBag();
	/** The row of the item in a slot, found once when it is put on. */
	const FBSWornLook* LookAt(int32 Index) const;
	/** How far the camera is from the body, if there is a camera. */
	bool CameraDistance(float& OutDistance) const;
	/** bSay: a line in the log for each slot (an item or the body changed; not when a piece only came near or went far). */
	void Refresh(bool bSay = true);
	/** Which slots' pieces are too far to be made now, and the pieces' own shadows; true if a slot changed. */
	bool LookHowFar();
	void ApplyShadow(int32 Index, const FBSWornLook& Look, float Distance);
	void ApplyColours(int32 Index);

	/** By slot: the item worn there. */
	UPROPERTY(Transient)
	TArray<FName> Worn;

	/** By slot: the index of its row in the settings' WornLooks. */
	TArray<int32> LookIndex;

	/** By slot: the piece that shows it, or none. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> Pieces;

	/**
	 * By slot: the mesh and material found for the item on the body he has now, held while it is worn, so that a piece
	 * made again when he comes near loads nothing and asks the disk nothing.
	 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMesh>> KeptMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> KeptMaterials;

	/** By slot: the body and the item the kept mesh was looked for, the chest's fit then, and why there is none. */
	TArray<TWeakObjectPtr<USkeletalMesh>> KeptFor;
	TArray<FName> KeptItem;
	TArray<FName> KeptFit;
	TArray<FString> KeptWhy;

	/** By the settings' BodyParts row: the bare part's mesh for the body he has now (none: this body has no such part). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMesh>> PartMeshes;

	/** By the settings' BodyParts row: the component that draws the bare part, while nothing has taken its place. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> Parts;

	/** By the settings' BodyParts row: for a row OnlyWith a slot, the Fit its mesh in PartMeshes was looked for. */
	TArray<FName> PartFit;

	/** The body the parts' meshes were looked for. */
	TWeakObjectPtr<USkeletalMesh> PartsFor;

	/** By slot: what the last Refresh said. */
	TArray<FString> Said;

	/** By slot: he is too far for the piece to be made. */
	TArray<bool> Far;

	/** By slot: the colours given with SetColours (main, trim), if any. */
	TMap<int32, TPair<FLinearColor, FLinearColor>> Colours;

	/** The body's mesh and the body component itself the pieces were last put on. */
	TWeakObjectPtr<USkeletalMesh> ShownOn;
	TWeakObjectPtr<USkeletalMeshComponent> ShownBody;

	/** The camera's distance at the last look and when, for how fast he and the camera close on each other. */
	float LastDistance = -1.f;
	double LastLookTime = 0.0;
	float ClosingSpeed = 0.f;

	FName CrowdWeapon;
	FName CrowdShieldId;

	/** By slot: put on by DressAsCrowd. */
	TArray<bool> FromCrowd;

	/** The player's bag, once found (looked for once a second on a hero that is not an AI player). */
	TWeakObjectPtr<class UBSInventoryComponent> Bag;
	float BagLookLeft = 0.f;
	/**
	 * By slot: what the bag said at the last look, and his guild then. Only a change is followed, so a piece put on or
	 * dyed by other means (a test's BSWorn and BSWornDye) stays until the bag changes that slot or he changes guild.
	 */
	TArray<FName> BagSeen;
	FString BagGuild;
};
