#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSItemTypes.h"
#include "BSItemSubsystem.generated.h"

class FBSCombatSaveSection;
class FJsonObject;
class UBSCombatComponent;
class UBSInventoryComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBSInventoryReady, UBSInventoryComponent*, Inventory);

/**
 * The items of the design (Content/BrokenSky/Data/items.json), the player's inventory, and trade: what a vendor
 * sells and buys and what a trainer teaches (who does which is npcs.json's "sells" and "teaches"). It gives the
 * player's hero a UBSInventoryComponent as soon as combat has made him a unit, and owns the save's section
 * "combat". The windows are the interface's; they call the functions here with the person's design id.
 * The contract: agents/reports/INVENTORY.md.
 */
UCLASS()
class BROKENSKY_API UBSItemSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSItemSubsystem* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	// ------------------------------------------------------------------ the items

	/** One item's row, or null. */
	const FBSItemSpec* FindItem(FName ItemId) const { return Items.Find(ItemId); }

	UFUNCTION(BlueprintCallable, Category = "Items")
	bool GetItemSpec(FName ItemId, FBSItemSpec& OutSpec) const;

	UFUNCTION(BlueprintPure, Category = "Items")
	int32 GetItemCount() const { return Items.Num(); }

	/** Every item in the design's order. */
	const TArray<FName>& GetItemOrder() const { return ItemOrder; }

	/** The design's weapon of a tier for a class; none if it has none. */
	FName FindWeaponFor(FName ClassId, int32 Tier) const;

	/** The pieces a new hero of a class wears from the start (items.json start_for: the start armour, design/armour.md). */
	void FindStartPieces(FName ClassId, TArray<FName>& OutItems) const;

	/** The pieces a new hero may choose for a place in the New Hero window (chest, hands, legs or feet): the Ordinary
	 *  sets' pieces of that place (armour_set Ord1 to Ord6; design point 5), in the design's order. Empty for any other
	 *  place. The server checks a new hero's choice against the same list (UBSNetPlayerComponent::CheckHero). */
	void FindBasicPieces(EBSEquipSlot Place, TArray<FName>& OutItems) const;

	/** Is this item one a new hero may choose for its place (FindBasicPieces)? */
	bool IsBasicPiece(FName ItemId) const;

	/**
	 * A new hero's chosen basic pieces, kept until he has a bag (armour-swap-001, piece B). Online the server takes
	 * his choice with his hero, and his unit of the fight and his bag are made only afterwards. His bag wears the kept
	 * pieces when it gives him his class's kit (UBSInventoryComponent::HandleHeroSetup), before his class's own start
	 * armour fills what places are left, so no other piece is ever worn or sent on the way. For is the player's state:
	 * it is there before his body's bag. An empty list forgets what was kept. Taken once.
	 */
	void KeepStartChoice(const UObject* For, const TArray<FName>& Pieces);
	bool TakeStartChoice(const UObject* For, TArray<FName>& OutPieces);

	/** Does any item of the design go in this place? A place stays out of the window until one does. */
	bool IsSlotUsed(EBSEquipSlot Slot) const;

	/** The item an old id became (items.json "replaced": the old weapons, weapons-001); none if it was not replaced. */
	FName ReplacedBy(FName OldId) const;

	/** The silver an old save's item is paid for when it cannot become its new item (items.json "replaced_paid": the
	 *  Guild Tabard of a hero who has his Guild Emblem already; the armour's swap, armour-swap-light-001); 0 without a row. */
	int32 PaidForReplaced(FName OldId) const;

	/** The rarity of a tier, as the tooltip's colour and FBSItemSpec::Quality name it: common, rare, epic, legendary. */
	static FName QualityOfTier(int32 Tier);

	/** The player's inventory; null until the player's hero is a unit of combat (OnInventoryReady fires then). */
	UFUNCTION(BlueprintPure, Category = "Items")
	UBSInventoryComponent* GetPlayerInventory() const { return PlayerInventory.Get(); }

	/** A bag for this unit's hero (none if he has one already: his own comes back), set up as a new hero's. The
	 *  player's own hero gets his this way; online, the server gives every player's hero his (task online-003). */
	UBSInventoryComponent* GiveInventory(UBSCombatComponent* Unit);

	/** The inventory of any actor that has one, or null. */
	UFUNCTION(BlueprintPure, Category = "Items")
	static UBSInventoryComponent* GetInventoryOf(const AActor* Actor);

	/** The player's hero has his inventory: bind to it now. */
	UPROPERTY(BlueprintAssignable, Category = "Items")
	FBSInventoryReady OnInventoryReady;

	// ------------------------------------------------------------------ a vendor

	/** A person who sells, and sells to the player now: one whose shop opens only after a quest (npcs.json "sells_after":
	 *  the dreamer under the bridge, dreamer-001) is no vendor until the player has handed it in. */
	UFUNCTION(BlueprintPure, Category = "Vendor")
	/** For: on a server, the hero who asks (a trader may open to him only after a quest of his); elsewhere the player. */
	bool IsVendor(FName NpcId, const AActor* For = nullptr) const { return StockOf(NpcId) && VendorOpen(NpcId, For); }

	/** The person's stock in the design's order, each with its price and what the player could buy now. False: not a vendor. */
	UFUNCTION(BlueprintCallable, Category = "Vendor")
	bool GetVendorStock(FName NpcId, TArray<FBSVendorOffer>& OutOffers) const;

	/** Buy Count of an item: all or nothing. Done, NotAVendor, NotSold, TooPoor, BagFull. Online, on a joined client,
	 *  the server is asked (Done: asked; its refusal comes back to the window). */
	UFUNCTION(BlueprintCallable, Category = "Vendor")
	EBSItemResult Buy(FName NpcId, FName ItemId, int32 Count = 1);

	/** The same for this bag; OutSilver: what it cost. */
	EBSItemResult BuyFor(UBSInventoryComponent& Inventory, FName NpcId, FName ItemId, int32 Count, int32* OutSilver = nullptr);

	/** What a vendor gives for one of an item; 0: he will not take it. */
	UFUNCTION(BlueprintPure, Category = "Vendor")
	int32 GetSellPrice(FName ItemId) const;

	/** Sell Count out of a bag slot (-1: the whole stack). Any vendor buys anything with a price. Done, NotAVendor, Empty, NotSellable. */
	UFUNCTION(BlueprintCallable, Category = "Vendor")
	EBSItemResult Sell(FName NpcId, int32 BagSlot, int32 Count = -1);

	/** The same for this bag; OutCount and OutSilver: how many were sold, for how much. */
	EBSItemResult SellFor(UBSInventoryComponent& Inventory, FName NpcId, int32 BagSlot, int32 Count, int32* OutCount = nullptr, int32* OutSilver = nullptr);

	/** After a purchase or a sale: Silver is the whole sum that changed hands. */
	UPROPERTY(BlueprintAssignable, Category = "Vendor")
	FBSItemTraded OnTraded;

	// ------------------------------------------------------------------ a trainer

	UFUNCTION(BlueprintPure, Category = "Trainer")
	bool IsTrainer(FName NpcId) const { return Trainers.Contains(NpcId); }

	/** The class's skills in slot order with what he can teach now. Done; NotATrainer; OtherClass with nothing in OutOffers. */
	UFUNCTION(BlueprintCallable, Category = "Trainer")
	EBSItemResult GetTrainerOffers(FName NpcId, TArray<FBSTrainerOffer>& OutOffers) const;

	/** The same for this unit. */
	EBSItemResult GetTrainerOffersFor(const UBSCombatComponent* Unit, FName NpcId, TArray<FBSTrainerOffer>& OutOffers) const;

	/** Learn one skill. Done, NotATrainer, OtherClass, NoSuchItem (no such skill), LevelTooLow, AlreadyKnown, TooPoor. */
	UFUNCTION(BlueprintCallable, Category = "Trainer")
	EBSItemResult Learn(FName NpcId, FName SkillId);

	/** Learn everything he can teach now but the choice at level 6, which is the player's own; returns how many that was.
	 *  Online, on a joined client, the server is asked to teach them, and this is how many his window shows he can learn. */
	UFUNCTION(BlueprintCallable, Category = "Trainer")
	int32 LearnAll(FName NpcId);

	/** The same for this unit, who pays from this bag (none: nothing to pay with). */
	EBSItemResult LearnFor(UBSCombatComponent& Unit, UBSInventoryComponent* Inventory, FName NpcId, FName SkillId);
	int32 LearnAllFor(UBSCombatComponent& Unit, UBSInventoryComponent* Inventory, FName NpcId);

	/**
	 * The row that undoes the level 6 choice: what it costs and the branch it would undo. False when there is nothing to
	 * undo (no choice made, or this is not his class's trainer). OutBranchId: the way it would undo (none when false):
	 * the window keeps it with the button it draws, and a click gives it to UndoChoice.
	 */
	bool GetUndoChoice(FName NpcId, int32& OutCostSilver, FString& OutBranchName, FName* OutBranchId = nullptr) const;

	/** The same for this unit. */
	bool GetUndoChoiceFor(const UBSCombatComponent* Unit, FName NpcId, int32& OutCostSilver, FString& OutBranchName) const;

	/** Undo the choice for its silver: both branch talents are forgotten, their silver is not given back. Done, NotATrainer, OtherClass, NoSuchItem (no choice made), TooPoor.
	 *  Online, on a joined client, the server is asked (Done: asked; its refusal comes back to the window).
	 *  ShownBranch: the way the button he clicked showed as chosen (the window keeps it with the button: GetUndoChoice's
	 *  OutBranchId). If he holds another way by now (online, the server's word came after the window drew), nothing is
	 *  undone and nothing is asked: Changed. None (no window: a test's command, a script): the way he holds now. */
	UFUNCTION(BlueprintCallable, Category = "Trainer")
	EBSItemResult UndoChoice(FName NpcId, FName ShownBranch = NAME_None);

	/** The same for this unit, who pays from this bag (none: nothing to pay with); OutSilver: what it cost. */
	EBSItemResult UndoChoiceFor(UBSCombatComponent& Unit, UBSInventoryComponent* Inventory, FName NpcId, int32* OutSilver = nullptr);

	/** After the player's hero had his choice undone: here in single player; on a joined client when the server has done
	 *  it (the network code tells it, as it tells a trade). The window says so then, never before. */
	UPROPERTY(BlueprintAssignable, Category = "Trainer")
	FBSChoiceUndone OnChoiceUndone;

	// ------------------------------------------------------------------ used by the inventory and the tests

	/** A line for the log when the combat log is on (BSCombatLog 1). */
	void Note(const FString& Text) const;

	/** Ask the save for a write soon (nothing while it reads, nothing where there is no save). */
	void AskSave(const TCHAR* Why) const;

	/** The save's section "combat": what the frame calls, and what a test calls where there is no frame. */
	void WriteSection(FJsonObject& Out) const;
	void ReadSection(const FJsonObject& In);
	void ResetSection();

	/**
	 * The four armour places the hero in the save slot wears (chest, hands, legs, feet; None where bare), read from
	 * the file now: for the title, which shows him before Continue reads his bag. False without a readable slot, or for
	 * a save that has not had its class's start armour (UBSInventoryComponent::ReadSavedArmour).
	 */
	bool ReadSavedArmour(TArray<FName>& OutFour) const;

	/** The person's name in the design, or the id. */
	FString NpcName(FName NpcId) const;

	/** A test of the saved hero (BSNetStopInPurchase, only on a server started for tests): the server's program ends at once
	 *  in the middle of the purchase this number of purchases from now, the silver taken and the goods not given. 0: never. */
	static int32 TestStopInPurchase;

private:
	UFUNCTION()
	void HandlePlayerReady(UBSCombatComponent* Unit);

	void Load();
	UBSCombatComponent* GetPlayerUnit() const;

	TMap<FName, FBSItemSpec> Items;
	TArray<FName> ItemOrder;
	/** items.json "replaced": an old item id -> the item it is now. */
	TMap<FName, FName> Replaced;
	/** items.json "replaced_paid": an old item id -> the silver it is paid for when it cannot become its new item. */
	TMap<FName, int32> ReplacedPaid;
	/** By the person's id: what they sell; the class they teach; their name. */
	TMap<FName, TArray<FName>> Vendors;
	/** KeepStartChoice: by the player's state. */
	TMap<TWeakObjectPtr<const UObject>, TArray<FName>> StartChoices;
	/** What the person sells: his row of Vendors, or none. */
	const TArray<FName>* StockOf(FName NpcId) const;
	/** By the person's id: the quest the player hands in before they sell to him (npcs.json "sells_after"). */
	TMap<FName, FName> VendorAfter;
	/** The person's shop is open to the player: no quest to wait for, or it is handed in. Quests run only in single player
	 *  so far (stage 1, server/README.md), so on a server such a shop stays shut until they run there too. */
	bool VendorOpen(FName NpcId, const AActor* For = nullptr) const;
	TMap<FName, FName> Trainers;
	TMap<FName, FString> NpcNames;

	TWeakObjectPtr<UBSInventoryComponent> PlayerInventory;

	/** A save read before the hero had his inventory: put back as soon as he has. */
	TSharedPtr<FJsonObject> PendingSave;
	TSharedPtr<FBSCombatSaveSection> SaveSection;

	/** Online, on a realm server: what each hero carries, as a section of his record (BSItemRealm.cpp). Null elsewhere. */
	void RegisterWithRealm();
	TSharedPtr<class FBSItemHeroSection> RealmPart;
	bool bLoaded = false;
};
