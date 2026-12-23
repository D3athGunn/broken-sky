#include "BSActionSubsystem.h"
#include "BrokenSky.h"
#include "BSActionAnimator.h"
#include "BSCombatComponent.h"
#include "BSCombatSettings.h"
#include "BSCombatSubsystem.h"
#include "BSEffectsSubsystem.h"
#include "BSHeroPawn.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "BSNet.h"
#include "BSProjectile.h"
#include "BSSaveSubsystem.h"
#include "BSShelter.h"
#include "BSText.h"
#include "BSUISettings.h"
#include "BSUISubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/RootMotionSource.h"
#include "Misc/CommandLine.h"

namespace
{
	constexpr float ReadySeconds = 3.f;       // how long after a blow he still faces where he aims
	constexpr float HoverSeconds = 3.f;       // how long the target's frame stays after the crosshair has left it
	constexpr float MuzzleUp = 38.f;

	FVector FeetOf(const UBSCombatComponent& Unit)
	{
		FVector At = Unit.GetUnitLocation();
		if (const ACharacter* Body = Cast<ACharacter>(Unit.GetOwner()))
		{
			At = Body->GetActorLocation();
			At.Z -= Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		}
		return At;
	}

	/** The skill waits as long as its weapon says, where the weapon says. */
	void OwnCooldown(const FBSActWeapon& Weapon, FBSSkillSpec& Skill)
	{
		const FBSActMove* Move = Weapon.Moves.Find(Skill.Id);
		if (Move && Move->Cooldown >= 0.f) { Skill.Cooldown = Move->Cooldown; }
	}
	IBSActionAnimator* AnimatorOf(const UBSCombatComponent& Unit)
	{
		const ACharacter* Body = Cast<ACharacter>(Unit.GetOwner());
		return Body && Body->GetMesh() ? Cast<IBSActionAnimator>(Body->GetMesh()->GetAnimInstance()) : nullptr;
	}

	/** The head's place, by the skeleton's own bone; false for a body with none. */
	bool HeadOf(const UBSCombatComponent& Unit, FVector& Out)
	{
		const ACharacter* Body = Cast<ACharacter>(Unit.GetOwner());
		const USkeletalMeshComponent* Mesh = Body ? Body->GetMesh() : nullptr;
		if (!Mesh || !Mesh->GetSkinnedAsset())
		{
			return false;
		}
		static TMap<TWeakObjectPtr<const USkinnedAsset>, FName> Known;
		FName* Bone = Known.Find(Mesh->GetSkinnedAsset());
		if (!Bone)
		{
			FName Found;
			for (int32 Index = 0; Index < Mesh->GetNumBones(); ++Index)
			{
				const FName Name = Mesh->GetBoneName(Index);
				const FString Word = Name.ToString();
				if (Word.Equals(TEXT("head"), ESearchCase::IgnoreCase))
				{
					Found = Name;
					break;
				}
				if (Found.IsNone() && Word.EndsWith(TEXT("head"), ESearchCase::IgnoreCase))
				{
					Found = Name;
				}
			}
			Bone = &Known.Add(Mesh->GetSkinnedAsset(), Found);
		}
		if (Bone->IsNone())
		{
			return false;
		}
		Out = Mesh->GetBoneLocation(*Bone);
		return true;
	}

}

// ------------------------------------------------------------------------------------------------ whether it is on

UBSActionSubsystem* UBSActionSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UBSActionSubsystem>() : nullptr;
}

UBSActionSubsystem* UBSActionSubsystem::For(const UBSCombatComponent* Unit)
{
	if (!Unit || !Unit->IsPlayer())
	{
		return nullptr;
	}
	UBSActionSubsystem* Action = Get(Unit);
	return Action && Action->bApplied && Action->Bound.Get() == Unit ? Action : nullptr;
}

bool UBSActionSubsystem::IsOnIn(const UObject* WorldContext)
{
	const UBSActionSubsystem* Action = Get(WorldContext);
	return Action && Action->WantsOn();
}

FString UBSActionSubsystem::WeaponWord(const UObject* WorldContext, FName ClassId)
{
	const FBSActWeapon* Weapon = IsOnIn(WorldContext) ? FBSActionData::Get().FindByClass(ClassId) : nullptr;
	return Weapon ? Weapon->Name : FString();
}

bool UBSActionSubsystem::WantsOn() const
{
	const UWorld* World = GetWorld();
	if (!World || !FBSNet::IsSinglePlayer(World) || IsRunningDedicatedServer() || FBSActionData::Get().Weapons.Num() < 2 || FBSActionData::Get().Faults.Num() > 0)
	{
		return false;
	}
	if (SessionMode >= 0)
	{
		return SessionMode > 0;
	}
	// The scripts written for the old combat go on testing it (one for this combat says BSAction 1).
	static const bool bTest = []() { FString File; return FParse::Value(FCommandLine::Get(), TEXT("BSTest="), File); }();
	return bActionCombat && !bTest;
}

void UBSActionSubsystem::SetOnForSession(int32 Mode)
{
	SessionMode = FMath::Clamp(Mode, 0, 2);
}

bool UBSActionSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UBSActionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBSActionSubsystem, STATGROUP_Tickables);
}

void UBSActionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	UBSActionCheats::RegisterWithCheatManagers();
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this); Save && !bSectionRegistered)
	{
		// After the items (100): what he holds is read by then.
		bSectionRegistered = true;
		Save->RegisterSection(this, this, 130);
	}
}

void UBSActionSubsystem::Deinitialize()
{
	if (bSectionRegistered)
	{
		if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
		{
			Save->UnregisterSection(this);
		}
		bSectionRegistered = false;
	}
	bApplied = false;
	Super::Deinitialize();
}

UBSCombatComponent* UBSActionSubsystem::GetPlayer() const
{
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	return Combat ? Combat->GetPlayerCombat() : nullptr;
}

const FBSActWeapon* UBSActionSubsystem::GetWeapon(int32 Slot) const
{
	return Slot >= 0 && Slot < 2 ? FBSActionData::Get().Find(Slots[Slot]) : nullptr;
}

const FBSActWeapon* UBSActionSubsystem::WeaponOfSkill(FName SkillId) const
{
	for (const FBSActWeapon& Weapon : FBSActionData::Get().Weapons)
	{
		if (Weapon.BasicId == SkillId || Weapon.SkillIds.Contains(SkillId))
		{
			return &Weapon;
		}
	}
	return GetActive();
}

void UBSActionSubsystem::FreshWeapons(FName ClassId)
{
	const FBSActionData& Data = FBSActionData::Get();
	const FBSActWeapon* First = Data.FindByClass(ClassId);
	First = First ? First : &Data.Weapons[0];
	// A blade in one place and something that reaches in the other.
	const FBSActWeapon* Second = Data.FindByClass(First->Light.Speed > 0.f ? FName(TEXT("cl_knight")) : FName(TEXT("cl_archer")));
	Slots[0] = First->Id;
	Slots[1] = Second && Second != First ? Second->Id : Data.Weapons[Data.Weapons.Num() - 1].Id;
	ActiveSlot = 0;
}

void UBSActionSubsystem::NewProgress(const FBSActWeapon& Weapon)
{
	if (Progress.Contains(Weapon.Id))
	{
		return;
	}
	// The first skill of each branch is known from the start: two of the three points a weapon begins with.
	FBSActProgress& Mine = Progress.Add(Weapon.Id);
	for (int32 Branch = 0; Branch < 2; ++Branch)
	{
		if (const FBSActNode* First = Weapon.Nodes.FindByPredicate([Branch](const FBSActNode& Node) { return Node.bActive && Node.Branch == Branch; }))
		{
			Mine.Learned.Add(First->Id);
		}
	}
	FillKeys(Weapon, Mine);
}

/** Learned skills that have no key take the empty ones, in the tree's order. */
void UBSActionSubsystem::FillKeys(const FBSActWeapon& Weapon, FBSActProgress& Mine) const
{
	int32 Key = 0;
	for (const FName& Skill : Weapon.SkillIds)
	{
		if (!Mine.Learned.Contains(Skill) || MakeArrayView(Mine.Keys).Contains(Skill))
		{
			continue;
		}
		while (Key < FBSActionData::KeyCount && !Mine.Keys[Key].IsNone()) { ++Key; }
		if (Key >= FBSActionData::KeyCount)
		{
			return;
		}
		Mine.Keys[Key] = Skill;
	}
}

void UBSActionSubsystem::Begin(UBSCombatComponent& Player)
{
	for (const FBSActWeapon& Weapon : FBSActionData::Get().Weapons)
	{
		NewProgress(Weapon);
	}
	if (bFresh || !GetWeapon(0) || !GetWeapon(1))
	{
		FreshWeapons(Player.GetClassId());
		bFresh = false;
	}
	// Every skill has a picture of its own, the action combat's skills too.
	UBSUISettings* Pictures = GetMutableDefault<UBSUISettings>();
	for (const FBSActWeapon& Weapon : FBSActionData::Get().Weapons)
	{
		for (const FBSActNode& Node : Weapon.Nodes)
		{
			if (Node.bActive && !Node.Icon.IsNone()) { Pictures->SkillIcons.Add(Node.Id, Node.Icon); }
		}
		if (!Weapon.ClassLike.IsNone()) { Pictures->SkillIcons.Add(Weapon.BasicId, Weapon.Icon); }
	}
	Bound = &Player;
	bApplied = true;
	bReapply = false;
	Phase = EBSActPhase::Idle;
	Buffs.Reset();
	Falls.Reset();
	bRushing = false;
	Player.SetAutoAttack(false);
	UseWeapon(Player, ActiveSlot, false);
	Stamina = GetMaxStamina();
	UE_LOG(LogBrokenSky, Display, TEXT("Action: on. %s"), *Describe());
}

void UBSActionSubsystem::End()
{
	if (!bApplied)
	{
		return;
	}
	EndMove(true);
	bBlocking = bAiming = false;
	bApplied = false;
	if (UBSCombatComponent* Player = Bound.Get())
	{
		if (IBSActionAnimator* Anim = AnimatorOf(*Player)) { Anim->CarryAs(NAME_None); }
		Player->RefreshForAction();
		if (IBSHeroPawn* Body = Cast<IBSHeroPawn>(Player->GetOwner()))
		{
			Body->SetShoulderCamera(FVector::ZeroVector, 0.f);
			Body->KeepWeaponsOut(false);
		}
	}
	GiveMouse(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, false);
	bPointerFree = true;
	UE_LOG(LogBrokenSky, Display, TEXT("Action: off, the old combat"));
}

/** The weapon in this place comes into his hands: the skills, the pieces he carries, the words others read. */
void UBSActionSubsystem::UseWeapon(UBSCombatComponent& Player, int32 Slot, bool bStore)
{
	const FBSActWeapon* Before = FBSActionData::Get().FindByClass(Player.GetClassId());
	const FBSActWeapon* Weapon = GetWeapon(Slot);
	if (!Weapon)
	{
		return;
	}
	UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	UBSInventoryComponent* Bag = Items ? Items->GetPlayerInventory() : nullptr;
	if (Bag && Before && (bStore || Before != Weapon))
	{
		FBSActProgress& Old = Progress.FindOrAdd(Before->Id);
		Old.Main = Bag->GetWorn(EBSEquipSlot::MainHand);
		Old.Off = Bag->GetWorn(EBSEquipSlot::OffHand);
		Old.bHasPieces = true;
	}
	ActiveSlot = Slot;
	if (IBSHeroPawn* Body = Cast<IBSHeroPawn>(Player.GetOwner()))
	{
		Body->EditIdentity().ClassId = Weapon->ClassId;
	}
	Player.ChangeWeaponClass(Weapon->ClassId);
	if (Bag && Before != Weapon)
	{
		const FBSActProgress& New = Progress.FindOrAdd(Weapon->Id);
		Bag->SwapHands(Weapon->ClassId, New.bHasPieces, New.Main, New.Off);
	}
	Refresh();
}

void UBSActionSubsystem::Refresh()
{
	if (UBSCombatComponent* Player = Bound.Get())
	{
		Player->RefreshForAction();
	}
	Stamina = FMath::Min(Stamina, GetMaxStamina());
}

bool UBSActionSubsystem::SetWeapon(int32 Slot, FName WeaponId, FString* OutWhy)
{
	UBSCombatComponent* Player = Bound.Get();
	auto No = [OutWhy](const TCHAR* Why) { if (OutWhy) { *OutWhy = Why; } return false; };
	if (!bApplied || !Player || Slot < 0 || Slot > 1 || !FBSActionData::Get().Find(WeaponId))
	{
		return No(TEXT("No such weapon."));
	}
	if (Slots[Slot] == WeaponId)
	{
		return true;
	}
	if (Player->IsInCombat() || Phase != EBSActPhase::Idle)
	{
		return No(TEXT("You cannot change weapons in a fight."));
	}
	const int32 Other = 1 - Slot;
	if (Slots[Other] == WeaponId)
	{
		Slots[Other] = Slots[Slot];   // the two change places
	}
	Slots[Slot] = WeaponId;
	UseWeapon(*Player, ActiveSlot, false);
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		Save->RequestSave(TEXT("another weapon was chosen"));
	}
	return true;
}

// ------------------------------------------------------------------------------------------------ the trees

const FBSActProgress& UBSActionSubsystem::GetProgress(FName WeaponId) const
{
	static const FBSActProgress None;
	const FBSActProgress* Found = Progress.Find(WeaponId);
	return Found ? *Found : None;
}

int32 UBSActionSubsystem::GetPoints(FName WeaponId) const
{
	const FBSActProgress& Mine = GetProgress(WeaponId);
	return FBSActionData::Get().Rules.StartPoints + Mine.Mastery - Mine.Learned.Num();
}

bool UBSActionSubsystem::CanLearn(FName WeaponId, FName NodeId, FString* OutWhy) const
{
	auto No = [OutWhy](const FString& Why) { if (OutWhy) { *OutWhy = Why; } return false; };
	const FBSActWeapon* Weapon = FBSActionData::Get().Find(WeaponId);
	const FBSActNode* Node = Weapon ? Weapon->FindNode(NodeId) : nullptr;
	if (!Node)
	{
		return No(TEXT("No such skill."));
	}
	const FBSActProgress& Mine = GetProgress(WeaponId);
	if (Mine.Learned.Contains(NodeId))
	{
		return No(TEXT("Learned"));
	}
	if (GetPoints(WeaponId) <= 0)
	{
		return No(TEXT("No points left. Fight with this weapon to earn more."));
	}
	return true;
}

bool UBSActionSubsystem::Learn(FName WeaponId, FName NodeId, FString* OutWhy)
{
	if (!CanLearn(WeaponId, NodeId, OutWhy))
	{
		return false;
	}
	FBSActProgress& Mine = Progress.FindOrAdd(WeaponId);
	Mine.Learned.Add(NodeId);
	// A new active goes onto the first empty key by itself; with all five taken he chooses.
	const FBSActNode* Node = FBSActionData::Get().Find(WeaponId)->FindNode(NodeId);
	const int32 Empty = MakeArrayView(Mine.Keys).Find(FName());
	if (Node && Node->bActive && Empty != INDEX_NONE) { Mine.Keys[Empty] = NodeId; }
	UE_LOG(LogBrokenSky, Display, TEXT("Action: %s learned for %s, %d points left"), *NodeId.ToString(), *WeaponId.ToString(), GetPoints(WeaponId));
	Refresh();
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		Save->RequestSave(TEXT("a weapon skill was learned"));
	}
	return true;
}

bool UBSActionSubsystem::Respec(FName WeaponId, FString* OutWhy)
{
	const UBSCombatComponent* Player = Bound.Get();
	const FBSActWeapon* Weapon = FBSActionData::Get().Find(WeaponId);
	if (!Player || !Weapon || Player->IsInCombat())
	{
		if (OutWhy) { *OutWhy = TEXT("You cannot do that in a fight."); }
		return false;
	}
	FBSActProgress& Mine = Progress.FindOrAdd(WeaponId);
	Mine.Learned.Reset();
	for (FName& Key : Mine.Keys) { Key = NAME_None; }
	Refresh();
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		Save->RequestSave(TEXT("a weapon tree was reset"));
	}
	return true;
}

int32 UBSActionSubsystem::GetKeyOf(FName WeaponId, FName SkillId) const
{
	return SkillId.IsNone() ? INDEX_NONE : MakeArrayView(GetProgress(WeaponId).Keys).Find(SkillId);
}

bool UBSActionSubsystem::SetKey(FName WeaponId, int32 Key, FName SkillId, FString* OutWhy, bool bEvenInAFight)
{
	auto No = [OutWhy](const TCHAR* Why) { if (OutWhy) { *OutWhy = Why; } return false; };
	const UBSCombatComponent* Player = Bound.Get();
	const FBSActWeapon* Weapon = FBSActionData::Get().Find(WeaponId);
	if (!Player || !Weapon || Key < 0 || Key >= FBSActionData::KeyCount)
	{
		return No(TEXT("No such key."));
	}
	if (Player->IsInCombat() && !bEvenInAFight)
	{
		return No(TEXT("You cannot change your skills in a fight."));
	}
	FBSActProgress& Mine = Progress.FindOrAdd(WeaponId);
	if (!SkillId.IsNone() && (!Weapon->SkillIds.Contains(SkillId) || !Mine.Learned.Contains(SkillId)))
	{
		return No(TEXT("Learn it first."));
	}
	if (const int32 Had = GetKeyOf(WeaponId, SkillId); Had != INDEX_NONE)
	{
		Mine.Keys[Had] = Mine.Keys[Key];   // the two change places
	}
	Mine.Keys[Key] = SkillId;
	UE_LOG(LogBrokenSky, Display, TEXT("Action: key %d of %s is %s"), Key + 1, *WeaponId.ToString(), SkillId.IsNone() ? TEXT("empty") : *SkillId.ToString());
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		Save->RequestSave(TEXT("a skill was put on a key"));
	}
	return true;
}

void UBSActionSubsystem::GiveXp(FName WeaponId, float Xp)
{
	const FBSActionData& Data = FBSActionData::Get();
	const FBSActWeapon* Weapon = Data.Find(WeaponId);
	if (!Weapon || Xp <= 0.f)
	{
		return;
	}
	FBSActProgress& Mine = Progress.FindOrAdd(WeaponId);
	if (Mine.Mastery >= Data.Rules.MaxMastery)
	{
		return;
	}
	Mine.Xp += Xp;
	bool bUp = false;
	while (Mine.Mastery < Data.Rules.MaxMastery && Mine.Xp >= Data.XpToNext(Mine.Mastery))
	{
		Mine.Xp -= Data.XpToNext(Mine.Mastery);
		++Mine.Mastery;
		bUp = true;
	}
	if (bUp)
	{
		if (Mine.Mastery >= Data.Rules.MaxMastery)
		{
			Mine.Xp = 0.f;
		}
		Toast(FString::Printf(TEXT("%s: mastery %d"), *Weapon->Name, Mine.Mastery), TEXT("A point to spend. Press P."));
		if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
		{
			Save->RequestSave(TEXT("a weapon's mastery went up"));
		}
	}
}

void UBSActionSubsystem::SetMasteryForTest(int32 Mastery)
{
	if (const FBSActWeapon* Weapon = GetActive())
	{
		FBSActProgress& Mine = Progress.FindOrAdd(Weapon->Id);
		Mine.Mastery = FMath::Clamp(Mastery, 0, FBSActionData::Get().Rules.MaxMastery);
		Mine.Xp = 0.f;
	}
}

void UBSActionSubsystem::Toast(const FString& Title, const FString& Line) const
{
	if (UBSUISubsystem* UI = UBSUISubsystem::Get(this))
	{
		const FBSActWeapon* Weapon = GetActive();
		UI->QueueToast(Title, Line, Weapon ? Weapon->Icon : FName(), 4.f);
	}
}

FName UBSActionSubsystem::GetSkillOnKey(int32 Index) const
{
	const FBSActWeapon* Weapon = GetActive();
	if (Index >= 0 && Index < FBSActionData::KeyCount)
	{
		return Weapon ? GetProgress(Weapon->Id).Keys[Index] : FName();
	}
	const UBSCombatComponent* Player = Bound.Get();
	const FBSRaceSpec* Race = Index == 5 && Player ? Player->GetRace() : nullptr;
	return Race ? Race->Ability.Id : FName();
}

bool UBSActionSubsystem::KnowsSkill(const FBSSkillSpec& Skill) const
{
	const FBSActWeapon* Weapon = GetActive();
	return Skill.bRacial || (Weapon && (Skill.Id == Weapon->BasicId || IsLearned(Weapon->Id, Skill.Id)));
}

/** One of the action combat's own skills: the game's skill it is like, emptied of its power and filled with its own. */
bool UBSActionSubsystem::MakeOwn(FName SkillId, FBSSkillSpec& Out) const
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const FBSActWeapon* Weapon = WeaponOfSkill(SkillId);
	const FBSActMade* Made = Weapon ? Weapon->Made.Find(SkillId) : nullptr;
	const FBSActMove* Move = Weapon ? Weapon->Moves.Find(SkillId) : nullptr;
	if (!Combat || !Made || !Move)
	{
		return false;
	}
	const FBSSkillSpec* Like = nullptr;
	for (const FBSActWeapon& Each : FBSActionData::Get().Weapons)
	{
		const FBSClassSpec* Class = Combat->GetData().FindClass(Each.ClassId);
		Like = Class ? Class->Skills.FindByPredicate([Made](const FBSSkillSpec& Skill) { return Skill.Id == Made->Like; }) : nullptr;
		if (const FBSSkillTree* Tree = Like ? nullptr : Combat->GetData().FindTree(Each.ClassId))
		{
			const FBSTreeNode* Node = Tree->FindNode(Made->Like);
			Like = Node ? &Node->Skill : nullptr;
		}
		if (Like)
		{
			break;
		}
	}
	if (!Like)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Action: %s is like %s, which the game does not have"), *SkillId.ToString(), *Made->Like.ToString());
		return false;
	}
	Out = FBSSkillSpec();
	Out.Id = SkillId;
	Out.Name = Made->Name;
	Out.Does = Made->Does;
	Out.DamageKind = Like->DamageKind;
	Out.Range = Like->Range;
	Out.ProjectileSpeed = Move->How == TEXT("shot") || Move->How == TEXT("fan") ? Like->ProjectileSpeed : 0.f;
	Out.Clip = Like->Clip;
	Out.Slot = 20 + Weapon->SkillIds.IndexOfByKey(SkillId);   // behind the game's own; the action combat asks by id
	const FName How = Move->How;
	Out.Target = How == TEXT("self") ? EBSSkillTarget::Self : How == TEXT("ring") ? EBSSkillTarget::SelfArea : How == TEXT("ground") ? EBSSkillTarget::Ground
		: How == TEXT("line") ? EBSSkillTarget::Line : How == TEXT("friend") ? EBSSkillTarget::AllyOrSelf : EBSSkillTarget::Enemy;
	FBSCombatData::SetSkillFields(Out, Made->Fields);
	return true;
}

bool UBSActionSubsystem::FindSkillSpec(FName SkillId, FBSSkillSpec& Out) const
{
	if (const UBSCombatComponent* Player = Bound.Get())
	{
		if (const FBSSkillSpec* Mine = Player->FindSkillById(SkillId))
		{
			Out = *Mine;
			return true;
		}
	}
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const FBSActWeapon* Weapon = WeaponOfSkill(SkillId);
	if (!Combat || !Weapon)
	{
		return false;
	}
	if (Weapon->Made.Contains(SkillId))
	{
		return MakeOwn(SkillId, Out);
	}
	if (const FBSClassSpec* Class = Combat->GetData().FindClass(Weapon->ClassId))
	{
		if (const FBSSkillSpec* Found = Class->Skills.FindByPredicate([SkillId](const FBSSkillSpec& Each) { return Each.Id == SkillId; }))
		{
			Out = *Found;
			OwnCooldown(*Weapon, Out);
			return true;
		}
	}
	if (const FBSSkillTree* Tree = Combat->GetData().FindTree(Weapon->ClassId))
	{
		if (const FBSTreeNode* Node = Tree->FindNode(SkillId))
		{
			Out = Node->Skill;
			OwnCooldown(*Weapon, Out);
			return true;
		}
	}
	return false;
}

void UBSActionSubsystem::ShapeSkills(TArray<FBSSkillSpec>& Skills) const
{
	const FBSActWeapon* Weapon = GetActive();
	if (!Weapon)
	{
		return;
	}
	for (const FName& Id : Weapon->SkillIds)
	{
		FBSSkillSpec Own;
		if (Weapon->Made.Contains(Id) && MakeOwn(Id, Own))
		{
			// (one of the game's own ids is that skill made over: it takes its place)
			FBSSkillSpec* Same = Skills.FindByPredicate([Id](const FBSSkillSpec& Each) { return Each.Id == Id; });
			if (Same) { Own.Slot = Same->Slot; *Same = Own; } else { Skills.Add(Own); }
		}
	}
	for (FBSSkillSpec& Skill : Skills)
	{
		OwnCooldown(*Weapon, Skill);
	}
	const FBSActProgress& Mine = GetProgress(Weapon->Id);
	for (const FBSActNode& Node : Weapon->Nodes)
	{
		if (!Mine.Learned.Contains(Node.Id))
		{
			continue;
		}
		for (const FBSActSet& Set : Node.Sets)
		{
			if (FBSSkillSpec* Skill = Skills.FindByPredicate([&Set](const FBSSkillSpec& Each) { return Each.Id == Set.SkillId; }))
			{
				FBSCombatData::SetSkillFields(*Skill, Set.Fields);
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------ the passives

/** Everything learned and every short boost that bears on this number now, added up. */
float UBSActionSubsystem::SumFor(EBSActStat Stat, FName WeaponId, FName SkillId, const UBSCombatComponent* Target) const
{
	const FBSActWeapon* Weapon = FBSActionData::Get().Find(WeaponId);
	const UBSCombatComponent* Player = Bound.Get();
	if (!Weapon || !Player)
	{
		return 0.f;
	}
	const double Time = GetWorld()->GetTimeSeconds();
	float Sum = 0.f;
	const FBSActProgress& Mine = GetProgress(WeaponId);
	for (const FBSActNode& Node : Weapon->Nodes)
	{
		if (Node.Mods.IsEmpty() || !Mine.Learned.Contains(Node.Id))
		{
			continue;
		}
		for (const FBSActMod& Mod : Node.Mods)
		{
			if (Mod.Stat != Stat || (!Mod.SkillId.IsNone() && Mod.SkillId != SkillId))
			{
				continue;
			}
			bool bHolds = true;
			switch (Mod.When)
			{
			case EBSActWhen::Held: bHolds = Target && (Target->IsRooted() || Target->GetSlowLeft() > 0.f); break;
			case EBSActWhen::Low: bHolds = Target && Target->GetHealthShare() < 0.35f; break;
			case EBSActWhen::Full: bHolds = Target && Target->GetHealthShare() > 0.95f; break;
			case EBSActWhen::Far: bHolds = Target && Player->GetDistanceTo(Target) > 1500.f; break;
			case EBSActWhen::Near: bHolds = Target && Player->GetDistanceTo(Target) < 500.f; break;
			case EBSActWhen::SelfLow: bHolds = Player->GetHealthShare() < 0.4f; break;
			case EBSActWhen::Dodged: bHolds = Time - DodgedAt < 3.0; break;
			case EBSActWhen::Swapped: bHolds = Time - SwappedAt < 5.0; break;
			case EBSActWhen::Fresh: bHolds = Stamina > 80.f; break;
			case EBSActWhen::Blocking: bHolds = bBlocking; break;
			default: break;
			}
			Sum += bHolds ? Mod.Add : 0.f;
		}
	}
	for (const FBuff& Buff : Buffs)
	{
		Sum += Buff.Stat == Stat ? Buff.Add : 0.f;
	}
	return Sum;
}

float UBSActionSubsystem::GetMaxStamina() const
{
	const FBSActWeapon* Weapon = GetActive();
	return FBSActionData::Get().Rules.Stamina * (1.f + (Weapon ? SumFor(EBSActStat::Stamina, Weapon->Id) : 0.f));
}

float UBSActionSubsystem::GetHealthShare() const
{
	const FBSActWeapon* Weapon = GetActive();
	return Weapon ? SumFor(EBSActStat::Health, Weapon->Id) : 0.f;
}

void UBSActionSubsystem::AddBuff(EBSActStat Stat, float Add, float Seconds, FName From)
{
	if (FBuff* Same = Buffs.FindByPredicate([From, Stat](const FBuff& Each) { return Each.From == From && Each.Stat == Stat; }))
	{
		Same->Left = Seconds;
		return;
	}
	Buffs.Add({ Stat, Add, Seconds, From });
}

void UBSActionSubsystem::FireRules(EBSActEvent Event, const FBSActWeapon& Weapon, FName SkillId, UBSCombatComponent* Target)
{
	UBSCombatComponent* Player = Bound.Get();
	if (!Player || bInRules)
	{
		return;
	}
	TGuardValue<bool> Guard(bInRules, true);   // a rule's own heal sets off no rule
	const double Time = GetWorld()->GetTimeSeconds();
	const TSet<FName> Learned = GetProgress(Weapon.Id).Learned;
	for (const FBSActNode& Node : Weapon.Nodes)
	{
		if (Node.Rules.IsEmpty() || !Learned.Contains(Node.Id))
		{
			continue;
		}
		for (const FBSActRule& Rule : Node.Rules)
		{
			if (Rule.Event != Event || (!Rule.SkillId.IsNone() && Rule.SkillId != SkillId))
			{
				continue;
			}
			double& Last = RuleTimes.FindOrAdd(Node.Id, -1000.0);
			if (Rule.Every > 0.f && Time - Last < Rule.Every)
			{
				continue;
			}
			Last = Time;
			UE_LOG(LogBrokenSky, Verbose, TEXT("Action: %s answers"), *Node.Id.ToString());
			if (Rule.HealShare > 0.f) { Player->ApplyHeal(FMath::RoundToFloat(Player->GetMaxHealth() * Rule.HealShare), Player, Node.Id); }
			if (Rule.Stamina > 0.f) { Stamina = FMath::Min(Stamina + Rule.Stamina, GetMaxStamina()); }
			if (Rule.CooldownCut > 0.f) { Player->CutCooldowns(Rule.CooldownCut); }
			if (Rule.Slow > 0.f && Target && !Target->IsDead()) { Target->ApplySlowFor(Rule.Slow, Rule.SlowSeconds, Node.Id); }
			if (Rule.bBuff) { AddBuff(Rule.Buff, Rule.Add, Rule.Seconds, Node.Id); }
		}
	}
}

void UBSActionSubsystem::ShapeHit(FBSPendingHit& Hit, UBSCombatComponent& Struck)
{
	UBSCombatComponent* Player = Bound.Get();
	const FBSActWeapon* Weapon = WeaponOfSkill(Hit.Skill.Id);
	if (!Player || !Weapon)
	{
		return;
	}
	if (Hit.Heal > 0.f)
	{
		Hit.Heal = FMath::RoundToFloat(Hit.Heal * (1.f + SumFor(EBSActStat::Heal, Weapon->Id, Hit.Skill.Id)));
	}
	if (Hit.Damage <= 0.f)
	{
		return;
	}
	const FBSActRules& Rules = FBSActionData::Get().Rules;
	const EBSActBlow Blow = static_cast<EBSActBlow>(Hit.ActionBlow);
	const FName Skill = Hit.Skill.Id;
	float Factor = 1.f + SumFor(EBSActStat::Damage, Weapon->Id, Skill, &Struck)
		+ SumFor(Blow == EBSActBlow::Light ? EBSActStat::Light : Blow == EBSActBlow::Heavy ? EBSActStat::Heavy : EBSActStat::Skill, Weapon->Id, Skill, &Struck);
	const FVector ToHim = (Player->GetUnitLocation() - Struck.GetUnitLocation()).GetSafeNormal2D();
	const AActor* Body = Struck.GetOwner();
	Hit.bBack = Body && FVector::DotProduct(Body->GetActorForwardVector().GetSafeNormal2D(), ToHim) < -0.35;
	if (Hit.bBack)
	{
		Factor *= Rules.BackMultiplier + SumFor(EBSActStat::Back, Weapon->Id, Skill, &Struck);
	}
	if (Hit.bHead)
	{
		Factor *= Rules.HeadMultiplier + SumFor(EBSActStat::Head, Weapon->Id, Skill, &Struck);
	}
	// The game's own chance has been rolled already; what the passives add is rolled on what is left of it.
	const float CritMultiplier = UBSCombatSettings::Get()->CritMultiplier;
	const float CritMore = CritMultiplier + SumFor(EBSActStat::CritDamage, Weapon->Id, Skill, &Struck);
	const FBSActMove* How = Blow == EBSActBlow::Skill ? Weapon->Moves.Find(Skill) : nullptr;
	if (bSplash || (How && (How->How == TEXT("ring") || IsForGround(*How))))
	{
		// What strikes a whole place is never critical.
		if (Hit.bCritical) { Factor /= FMath::Max(CritMultiplier, 0.01f); }
		Hit.bCritical = false;
	}
	else if (Hit.bCritical)
	{
		Factor *= CritMore / FMath::Max(CritMultiplier, 0.01f);
	}
	else if (UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this))
	{
		const float Base = Player->GetCritChanceFor(Hit.Skill);
		const float More = SumFor(EBSActStat::Crit, Weapon->Id, Skill, &Struck);
		if (More > 0.f && Combat->GetRandom().FRand() < More / FMath::Max(1.f - Base, 0.01f))
		{
			Hit.bCritical = true;
			Factor *= CritMore;
		}
	}
	Hit.Damage = FMath::Max(FMath::RoundToFloat(Hit.Damage * Factor), 1.f);
}

void UBSActionSubsystem::AfterHit(const FBSPendingHit& Hit, UBSCombatComponent& Struck, float Dealt, float Healed, bool bKilled)
{
	UBSCombatComponent* Player = Bound.Get();
	const FBSActWeapon* Weapon = WeaponOfSkill(Hit.Skill.Id);
	if (!Player || !Weapon)
	{
		return;
	}
	const FBSActRules& Rules = FBSActionData::Get().Rules;
	const FName Skill = Hit.Skill.Id;
	UBSCombatComponent* Target = &Struck;
	if (Healed > 0.f)
	{
		GiveXp(Weapon->Id, Healed * Rules.XpPerDamage);
	}
	if (Hit.Heal > 0.f)
	{
		FireRules(EBSActEvent::Heal, *Weapon, Skill, Target);
	}
	if (Dealt <= 0.f)
	{
		return;
	}
	HitTime = GetWorld()->GetTimeSeconds();
	bLastHead = Hit.bHead;
	HitKind = bKilled ? 2 : (Hit.bHead || Hit.bCritical) ? 1 : 0;
	Hovered = Target;
	HoverLeft = HoverSeconds;
	GiveXp(Weapon->Id, Dealt * Rules.XpPerDamage + (bKilled ? Rules.XpPerKill : 0.f));
	const float Steal = SumFor(EBSActStat::Steal, Weapon->Id, Skill, Target);
	if (Steal > 0.f && Player->GetHealthShare() < 1.f)
	{
		Player->ApplyHeal(FMath::Max(FMath::RoundToFloat(Dealt * Steal), 1.f), Player, TEXT("steal"));
	}
	const EBSActBlow Blow = static_cast<EBSActBlow>(Hit.ActionBlow);
	if (Weapon->bBlocks) { Bite(*Player, *Target, *Weapon, Blow); }
	FireRules(Blow == EBSActBlow::Light ? EBSActEvent::Light : Blow == EBSActBlow::Heavy ? EBSActEvent::Heavy : EBSActEvent::Skill, *Weapon, Skill, Target);
	if (Hit.bCritical) { FireRules(EBSActEvent::Crit, *Weapon, Skill, Target); }
	if (Hit.bHead) { FireRules(EBSActEvent::Head, *Weapon, Skill, Target); }
	if (Hit.bBack) { FireRules(EBSActEvent::Back, *Weapon, Skill, Target); }
	if (bKilled) { FireRules(EBSActEvent::Kill, *Weapon, Skill, Target); }
}

// ------------------------------------------------------------------------------------------------ what comes at him

bool UBSActionSubsystem::Avoids(UBSCombatComponent* Source, const FBSSkillSpec& Skill)
{
	UBSCombatComponent* Player = Bound.Get();
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (!Player || !Combat || !Source || Source == Player)
	{
		return false;
	}
	const FBSActRules& Rules = FBSActionData::Get().Rules;
	const bool bSafe = Phase == EBSActPhase::Dodge && PhaseTime >= Rules.SafeFrom && PhaseTime <= Rules.SafeTo;
	// A bite that began when he stood there finds nothing if he has stepped well away by the time it lands.
	const bool bGone = Skill.ProjectileSpeed <= 0.f && Skill.Radius <= 0.f && Skill.Range > 0.f && Player->GetGapTo(Source) > Skill.Range + 90.f;
	if (!bSafe && !bGone)
	{
		return false;
	}
	Combat->Note(FString::Printf(TEXT("%s %s %s's %s"), *Player->GetUnitName(), bSafe ? TEXT("dodges") : TEXT("is out of reach of"), *Source->GetUnitName(), *Skill.Id.ToString()));
	Combat->NoteMiss(Source, Player, Skill.Id, EBSMissKind::Miss);
	Source->TouchCombat();
	Player->TouchCombat();
	return true;
}

float UBSActionSubsystem::MeetDamage(float Amount, UBSCombatComponent* Source, FName SkillId)
{
	UBSCombatComponent* Player = Bound.Get();
	const FBSActWeapon* Weapon = GetActive();
	if (!Player || !Weapon || !Source || Source == Player)
	{
		return Amount;
	}
	const FBSActRules& Rules = FBSActionData::Get().Rules;
	if (Phase == EBSActPhase::Dodge && PhaseTime >= Rules.SafeFrom && PhaseTime <= Rules.SafeTo)
	{
		if (UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this))
		{
			Combat->NoteMiss(Source, Player, SkillId, EBSMissKind::Miss);
		}
		Player->TouchCombat();
		return 0.f;
	}
	Amount *= FMath::Max(1.f + SumFor(EBSActStat::Taken, Weapon->Id, NAME_None, Source), 0.1f);
	if (CounterLeft > 0.f && Player->GetOwner()
		&& FVector::DotProduct((bHasAim ? AimWay : Player->GetOwner()->GetActorForwardVector()).GetSafeNormal2D(), (Source->GetUnitLocation() - Player->GetUnitLocation()).GetSafeNormal2D()) > 0.17f)
	{
		// Turned aside, and answered before he knows it.
		CounterLeft = 0.f;
		BlockedFrame = GFrameCounter;
		ReadyLeft = ReadySeconds;
		if (UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this))
		{
			Combat->Note(FString::Printf(TEXT("%s turns %s's %s aside and answers"), *Player->GetUnitName(), *Source->GetUnitName(), *SkillId.ToString()));
			Combat->NoteMiss(Source, Player, SkillId, EBSMissKind::Miss);
		}
		Player->TouchCombat();
		if (Player->GetGapTo(Source) <= 380.f)
		{
			FaceAim(*Player);
			if (!CounterClip.IsNone()) { Player->PlayForAction(CounterClip, 1.6f); }
			FBSSkillSpec Answer = CounterSkill;
			Answer.CounterSeconds = 0.f;
			Player->StrikeForAction(Source, Answer, 1.f, static_cast<uint8>(EBSActBlow::Skill), false);
		}
		return 0.f;
	}
	if (!bBlocking || !Player->GetOwner())
	{
		return Amount;
	}
	const FVector To = (Source->GetUnitLocation() - Player->GetUnitLocation()).GetSafeNormal2D();
	const FVector Ahead = bHasAim ? AimWay.GetSafeNormal2D() : Player->GetOwner()->GetActorForwardVector();
	if (FVector::DotProduct(Ahead, To) < FMath::Cos(FMath::DegreesToRadians(Weapon->BlockAngle * 0.5f)))
	{
		return Amount;   // from behind the guard
	}
	BlockedFrame = GFrameCounter;
	ReadyLeft = ReadySeconds;
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (BlockTime <= Rules.PerfectBlock)
	{
		if (Combat)
		{
			Combat->Note(FString::Printf(TEXT("%s blocks %s's %s perfectly"), *Player->GetUnitName(), *Source->GetUnitName(), *SkillId.ToString()));
			Combat->NoteMiss(Source, Player, SkillId, EBSMissKind::Miss);
		}
		Player->TouchCombat();
		Source->TouchCombat();
		if (Player->GetGapTo(Source) < 400.f)
		{
			Source->ApplyStun(Rules.ParryStun, TEXT("perfect_block"));
		}
		FireRules(EBSActEvent::Parry, *Weapon, NAME_None, Source);
		FireRules(EBSActEvent::Block, *Weapon, NAME_None, Source);
		return 0.f;
	}
	const float Share = FMath::Clamp(Weapon->BlockShare + SumFor(EBSActStat::Block, Weapon->Id), 0.f, 0.95f);
	Spend(FMath::Max(Amount * Weapon->BlockCost * (1.f + SumFor(EBSActStat::BlockCost, Weapon->Id)), 4.f));
	if (Combat)
	{
		Combat->Note(FString::Printf(TEXT("%s blocks %.0f of %.0f from %s, %.0f stamina left"), *Player->GetUnitName(), Amount * Share, Amount, *Source->GetUnitName(), Stamina));
	}
	if (Stamina <= 0.f)
	{
		bBlocking = false;
		NoBlockLeft = 1.5f;
		if (Combat) { Combat->Note(FString::Printf(TEXT("%s's guard is broken"), *Player->GetUnitName())); }
	}
	FireRules(EBSActEvent::Block, *Weapon, NAME_None, Source);
	return Amount * (1.f - Share);
}

// ------------------------------------------------------------------------------------------------ asking and doing

void UBSActionSubsystem::Ask(EBSActAsk What, int32 SkillIndex)
{
	if (!bApplied)
	{
		return;
	}
	Asked = What;
	AskedSkill = SkillIndex;
	AskedLeft = FBSActionData::Get().Rules.Buffer;
	if (What == EBSActAsk::Skill)
	{
		// A skill that cannot come says why at once; it does not wait in silence.
		const UBSCombatComponent* Player = Bound.Get();
		UBSUISubsystem* UI = UBSUISubsystem::Get(this);
		const FName Id = GetSkillOnKey(SkillIndex);
		const FBSSkillSpec* Skill = Player ? Player->FindSkillById(Id) : nullptr;
		const TCHAR* Why = Id.IsNone() ? TEXT("No skill on this key. Press P.") : !Skill || !KnowsSkill(*Skill) ? TEXT("Not learned yet. Press P.") : Player->GetOwnCooldownLeft(Id) > AskedLeft ? TEXT("Not ready yet") : nullptr;
		if (Why)
		{
			Asked = EBSActAsk::None;
			if (UI) { UI->ShowError(Why); }
			CancelPlace();
			return;
		}
		const FBSActWeapon* Weapon = GetActive();
		const FBSActMove* Move = Weapon ? Weapon->Moves.Find(Id) : nullptr;
		if (Move && IsForGround(*Move))
		{
			// First the circle, then the click. Its own key again is a click too.
			Asked = EBSActAsk::None;
			if (Placing == SkillIndex)
			{
				ConfirmPlace();
				return;
			}
			Placing = SkillIndex;
			PlacingRadius = FMath::Max3(Skill->Radius, Move->Burst, 100.f);
			PlacingAt = FindPlace(*Player, *Skill);
			return;
		}
	}
	if (What != EBSActAsk::None)
	{
		CancelPlace();
	}
	bPlaced = false;
}

void UBSActionSubsystem::ConfirmPlace()
{
	if (Placing == INDEX_NONE)
	{
		return;
	}
	Asked = EBSActAsk::Skill;
	AskedSkill = Placing;
	AskedLeft = FBSActionData::Get().Rules.Buffer;
	bPlaced = true;
	PlacedAt = PlacingAt;
	Placing = INDEX_NONE;
}

bool UBSActionSubsystem::CancelPlace()
{
	const bool bWas = Placing != INDEX_NONE;
	Placing = INDEX_NONE;
	return bWas;
}

bool UBSActionSubsystem::GetPlacing(FVector& OutAt, float& OutRadius) const
{
	OutAt = PlacingAt;
	OutRadius = PlacingRadius;
	return bApplied && Placing != INDEX_NONE;
}

void UBSActionSubsystem::TickPlace(UBSCombatComponent& Player)
{
	if (Placing == INDEX_NONE)
	{
		return;
	}
	const FBSSkillSpec* Skill = Player.FindSkillById(GetSkillOnKey(Placing));
	const FBSActWeapon* Weapon = GetActive();
	const FBSActMove* Move = Weapon && Skill ? Weapon->Moves.Find(Skill->Id) : nullptr;
	const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Player.GetOwner());
	if (!Move || !IsForGround(*Move) || Player.IsDead() || Player.IsStunned() || !Body || Body->IsOffHisFeet() || Body->IsSeatLocked())
	{
		CancelPlace();
		return;
	}
	ReadyLeft = ReadySeconds;   // he faces where he means to throw it
	PlacingAt = FindPlace(Player, *Skill);
}

FVector UBSActionSubsystem::FindPlace(const UBSCombatComponent& Player, const FBSSkillSpec& Skill) const
{
	const FVector Here = Player.GetUnitLocation();
	FVector At = bHasAim ? AimPoint : Here + Player.GetOwner()->GetActorForwardVector() * 500.0;
	const float Range = FMath::Max(Skill.Range, 500.f);
	const FVector Off = FVector(At.X - Here.X, At.Y - Here.Y, 0.0);
	if (Off.Size() > Range)
	{
		At = Here + Off.GetSafeNormal() * Range;
	}
	// Down onto what is under it, from a little above: not onto a roof over his head.
	FHitResult Ground;
	FCollisionQueryParams Params(TEXT("BSActionGround"), false, Player.GetOwner());
	const double Top = FMath::Max(At.Z, Here.Z) + 250.0;
	if (GetWorld()->LineTraceSingleByObjectType(Ground, FVector(At.X, At.Y, Top), FVector(At.X, At.Y, Top - 4000.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		At = Ground.ImpactPoint;
	}
	return At;
}

void UBSActionSubsystem::HoldRight(bool bDown)
{
	if (bDown && CancelPlace())
	{
		return;   // this press put the circle away; the next one blocks or aims
	}
	bRightHeld = bDown;
}

float UBSActionSubsystem::GetSightZoom() const
{
	const FBSActWeapon* Weapon = GetActive();
	return bAiming && Weapon && Weapon->ZoomMost > 0.f ? FMath::Clamp(SightZoom, SightZoomLeast, Weapon->ZoomMost) : 0.f;
}

void UBSActionSubsystem::Wheel(int32 Notches)
{
	if (const float Zoom = GetSightZoom(); Zoom > 0.f)
	{
		SightZoom = FMath::Clamp(Zoom + Notches * SightZoomStep, SightZoomLeast, GetActive()->ZoomMost);
		return;
	}
	Ask(EBSActAsk::Swap);
}

void UBSActionSubsystem::HoldAttack(bool bDown)
{
	if (bDown == bAttackHeld)
	{
		return;
	}
	if (bDown && Placing != INDEX_NONE)
	{
		ConfirmPlace();   // this press is the second click, not a blow (its release finds nothing held)
		return;
	}
	bAttackHeld = bDown;
	if (bDown)
	{
		AttackHeldFor = 0.f;
		bHeavyAsked = false;
		bLooseWhenFull = false;
		if (const FBSActWeapon* Weapon = GetActive(); Weapon && Weapon->Heavy.bFromPress)
		{
			// The arrow is on the string from the first moment, and stays there till the hand opens.
			bHeavyAsked = true;
			Ask(EBSActAsk::Heavy);
		}
	}
	else if (!bHeavyAsked)
	{
		Ask(EBSActAsk::Light);
	}
}

void UBSActionSubsystem::ChargeFull()
{
	HoldAttack(true);
	bHeavyAsked = true;
	bLooseWhenFull = true;
	Ask(EBSActAsk::Heavy);
}

bool UBSActionSubsystem::MayFight(const UBSCombatComponent& Player) const
{
	const ACharacter* Hero = Cast<ACharacter>(Player.GetOwner());
	const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Player.GetOwner());
	return Hero && Body && !Player.IsDead() && !Player.IsStunned() && !Player.IsDashing() && !Body->IsSeatLocked() && !Body->IsOffHisFeet() && !FBSShelter::Shelters(&Player);
}

void UBSActionSubsystem::Spend(float Amount)
{
	Stamina = FMath::Max(Stamina - Amount, 0.f);
	StaminaWaitLeft = FBSActionData::Get().Rules.StaminaWait;
}

void UBSActionSubsystem::FaceAim(UBSCombatComponent& Player)
{
	IBSHeroPawn* Body = Cast<IBSHeroPawn>(Player.GetOwner());
	if (Body && bHasAim)
	{
		const float Yaw = static_cast<float>(AimWay.Rotation().Yaw);
		Body->SetFacingYaw(Yaw);
		Player.GetOwner()->SetActorRotation(FRotator(0.f, Yaw, 0.f));
	}
}

/** A clip timed so that its own moment of the blow comes HitAt seconds from now. */
void UBSActionSubsystem::PlayTimed(UBSCombatComponent& Player, FName Clip, float HitAt) const
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const float* Moment = Combat ? Combat->GetData().ClipHitSeconds.Find(Clip) : nullptr;
	const float Rate = Moment && *Moment > 0.f && HitAt > 0.02f ? FMath::Clamp(*Moment / HitAt, 0.4f, 3.f) : 1.f;
	Player.PlayForAction(Clip, Rate);
}

void UBSActionSubsystem::StartMove(UBSCombatComponent& Player, const FBSActMove& Move, const FBSSkillSpec& Skill, EBSActBlow Blow, float Factor, bool bGoesOn)
{
	const FBSActWeapon* Weapon = GetActive();
	const float Speed = FMath::Max(1.f + (Weapon ? SumFor(EBSActStat::Speed, Weapon->Id) : 0.f), 0.3f);
	Now = FMoveNow();
	Now.Move = Move;
	Now.Skill = Skill;
	Now.Blow = Blow;
	Now.Factor = Factor;
	Now.Windup = Move.Windup / Speed;
	Now.Total = FMath::Max(Move.Total / Speed, Now.Windup + 0.05f);
	Phase = EBSActPhase::Windup;
	PhaseTime = 0.f;
	ReadyLeft = ReadySeconds;
	bBlocking = false;
	Player.HoldReady(Now.Total);
	FaceAim(Player);
	bPlanted = TakesWholeBody(Player, Move, Blow);
	PlantedLeft = Now.Total + 1.f;
	if (Blow == EBSActBlow::Heavy && Weapon && Weapon->bBlocks) { Player.GiveGrit(Now.Windup + 0.1f); }   // a heavy blow is not staggered out of
	if (IBSActionAnimator* Whole = AnimatorOf(Player)) { Whole->UseWholeBody(bPlanted); }
	// The skill's own clip, unless the weapon's file names another; the light attack has the class's.
	const bool bTurns = Move.Clips.Num() > 0;
	const FName Clip = bTurns ? Move.Clips[(Blow == EBSActBlow::Skill ? 0 : Combo) % Move.Clips.Num()]
		: Blow == EBSActBlow::Light ? (Skill.Clip.IsNone() ? Move.Clip : Skill.Clip) : (Move.Clip.IsNone() ? Skill.Clip : Move.Clip);
	IBSActionAnimator* Anim = bGoesOn ? AnimatorOf(Player) : nullptr;
	const float* Moment = Anim && UBSCombatSubsystem::Get(this) ? UBSCombatSubsystem::Get(this)->GetData().ClipHitSeconds.Find(Move.Clip) : nullptr;
	if (bGoesOn && !Move.Loose.IsNone())
	{
		// He is aiming already: the shot's own clip begins as it goes (ReleaseMove).
	}
	else if (!Moment || !Anim->LetActionGo(FMath::Clamp((*Moment - Move.HoldAt) / FMath::Max(Now.Windup, 0.03f), 0.4f, 4.f)))
	{
		PlayTimed(Player, Clip, Move.How == TEXT("flurry") && !bTurns ? 0.f : Now.Windup);
	}
	if (bPlanted)
	{
		// Into the blow with his feet, too: as the clip steps, if it is known how; else a push till the blow lands.
		const bool bCarries = Blow == EBSActBlow::Heavy || Move.How == TEXT("arc") || Move.How == TEXT("flurry");
		StepIn(Player, (Move.Step >= 0.f ? Move.Step : bCarries && Weapon && Weapon->bBlocks ? 90.f : 0.f) * (MoveKeys.X > 0.1f ? 1.35f : 1.f), Now.Windup);
	}
	// Whoever draws and sounds a skill hears of it; a long wind-up shows as a cast.
	Now.bTold = Blow == EBSActBlow::Skill && Now.Windup >= 0.4f;
	Player.OnCastStarted.Broadcast(&Player, Skill.Id, Now.bTold ? Now.Windup : 0.f);
	if (!Now.bTold)
	{
		Player.OnCastEnded.Broadcast(&Player, Skill.Id, true);
	}
	if (Now.Windup <= 0.f)
	{
		ReleaseMove(Player);
	}
}

void UBSActionSubsystem::EndMove(bool bBroken)
{
	UBSCombatComponent* Player = Bound.Get();
	if (Player && Now.bTold && !Now.bReleased && Phase == EBSActPhase::Windup)
	{
		Player->OnCastEnded.Broadcast(Player, Now.Skill.Id, false);
		Player->RemoveCooldown(Now.Skill.Id);   // broken before it came: it costs nothing
	}
	if (bBroken)
	{
		StopStep();
	}
	if (Player && bBroken && (Phase == EBSActPhase::Draw || Phase == EBSActPhase::Windup))
	{
		Player->PlayForAction(NAME_None, 0.f);
	}
	Phase = EBSActPhase::Idle;
	PhaseTime = 0.f;
}

bool UBSActionSubsystem::StartLight(UBSCombatComponent& Player)
{
	const FBSActWeapon* Weapon = GetActive();
	const FBSSkillSpec* Basic = Weapon ? Player.FindSkillById(Weapon->BasicId) : nullptr;
	if (!Basic)
	{
		return false;
	}
	if (Weapon->Chain.Num() > 0)
	{
		// Blows of their own, each with its clip, its time and its reach.
		Combo = ComboLeft > 0.f ? (Combo + 1) % Weapon->Chain.Num() : 0;
		const FBSActMove Blow = Weapon->Chain[Combo];
		StartMove(Player, Blow, *Basic, EBSActBlow::Light, Blow.Factor);
		ComboLeft = Now.Total + FBSActionData::Get().Rules.ComboKeep;
		return true;
	}
	const TArray<float>& Steps = FBSActionData::Get().Rules.Combo;
	Combo = ComboLeft > 0.f ? (Combo + 1) % Steps.Num() : 0;
	StartMove(Player, Weapon->Light, *Basic, EBSActBlow::Light, Weapon->Light.Factor * Steps[Combo]);
	ComboLeft = Now.Total + FBSActionData::Get().Rules.ComboKeep;
	return true;
}

bool UBSActionSubsystem::TakesWholeBody(const UBSCombatComponent& Player, const FBSActMove& Move, EBSActBlow Blow) const
{
	const FBSActWeapon* Weapon = GetActive();
	const ACharacter* Hero = Cast<ACharacter>(Player.GetOwner());
	if (!Weapon || !Hero || !Hero->GetCharacterMovement()->IsMovingOnGround())
	{
		return false;
	}
	if (Move.bPlant)
	{
		return true;
	}
	if (Blow == EBSActBlow::Skill && (Move.How == TEXT("self") || Move.How == TEXT("friend")))
	{
		return false;   // said or drunk on the run
	}
	// Whatever is struck with a blade, a haft or a fist. A bow and a musket shoot walking; a great spell says that it plants him.
	return Weapon->bBlocks;
}

void UBSActionSubsystem::TickPlanted(UBSCombatComponent& Player, float DeltaTime)
{
	IBSActionAnimator* Anim = AnimatorOf(Player);
	PlantedLeft -= DeltaTime;
	const bool bBlow = Phase == EBSActPhase::Windup || Phase == EBSActPhase::Recover;
	if (bPlanted && (PlantedLeft <= 0.f || bBlocking || (!bBlow && Phase != EBSActPhase::Idle)))
	{
		bPlanted = false;
	}
	if (bPlanted && !MoveKeys.IsNearlyZero() && !bAttackHeld && Asked == EBSActAsk::None)
	{
		// The follow-through is his to cut short: he runs out of it, and his legs are the run's again.
		const float Over = Phase == EBSActPhase::Recover ? (Now.Time - Now.Windup) / FMath::Max(Now.Total - Now.Windup, 0.01f) : 0.f;
		if (Phase == EBSActPhase::Idle || Over >= (Now.Move.How == TEXT("flurry") ? 0.92f : 0.7f))
		{
			bPlanted = false;
			if (Anim) { Anim->UseWholeBody(false); }
			if (!Anim || !Anim->PutAway()) { Player.PlayForAction(NAME_None, 0.f); }
		}
	}
	if (Anim && !bPlanted) { Anim->UseWholeBody(false); }
}

void UBSActionSubsystem::StepIn(UBSCombatComponent& Player, float Far, float Seconds)
{
	StopStep();
	ACharacter* Hero = Cast<ACharacter>(Player.GetOwner());
	UCharacterMovementComponent* Legs = Hero ? Hero->GetCharacterMovement() : nullptr;
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	FName Clip;
	const IBSActionAnimator* Anim = AnimatorOf(Player);
	const float At = Anim ? Anim->ActionAt(Clip) : -1.f;
	const FBSClipStep* Feet = At >= 0.f ? FBSClipStep::Find(Clip) : nullptr;
	const float Whole = Feet ? Feet->At.Last() - Feet->Gone(At) : 0.f;
	if (Feet) { Far = Whole; }
	if (Far <= 0.f || !Legs || !Combat || !Legs->IsMovingOnGround() || Player.IsRooted() || MoveKeys.X < -0.1f)
	{
		return;
	}
	const FVector Ahead = (bHasAim ? AimWay : Hero->GetActorForwardVector()).GetSafeNormal2D();
	const FVector Here = Player.GetUnitLocation();
	// Up to a foe, never into it.
	TArray<UBSCombatComponent*> Near;
	Combat->GetHostilesNear(&Player, Far + 600.f, Near);
	for (const UBSCombatComponent* Unit : Near)
	{
		const FBSFootprint Print = Unit->GetFootprint();
		const FVector2D On = FMath::ClosestPointOnSegment2D(FVector2D(Here), Print.Start, Print.End);
		if (FVector::DotProduct(Ahead, (FVector(On, Here.Z) - Here).GetSafeNormal2D()) > 0.6)
		{
			Far = FMath::Min(Far, static_cast<float>(FBSFootprint::Gap(FBSFootprint::Circle(Here, 45.f), Print)) - 45.f);
		}
	}
	if (Far < (Feet ? 5.f : 15.f))
	{
		return;
	}
	Seconds = FMath::Max(Seconds, 0.1f);
	TSharedPtr<FRootMotionSource_ConstantForce> Push = MakeShared<FRootMotionSource_ConstantForce>();
	Push->InstanceName = TEXT("BSActionStep");
	Push->AccumulateMode = ERootMotionAccumulateMode::Override;
	Push->Priority = 4;
	Push->Force = Feet ? FVector::ZeroVector : Ahead * (Far / Seconds);
	Push->Duration = Feet ? Now.Total + 2.f : Seconds;
	Push->Settings.SetFlag(ERootMotionSourceSettingsFlags::UseSensitiveLiftoffCheck);
	Push->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
	Push->FinishVelocityParams.ClampVelocity = 150.f;
	StepId = Legs->ApplyRootMotionSource(Push);
	if (Feet)
	{
		StepClip = Clip;
		StepShare = FMath::Min(Far / Whole, 1.f);
		StepFrom = Feet->Gone(At);
		StepGone = StepSpeed = 0.f;
		StepWay = Ahead;
	}
}

void UBSActionSubsystem::TickStep(UBSCombatComponent& Player, float DeltaTime)
{
	if (StepClip.IsNone() || DeltaTime <= 0.f)
	{
		return;
	}
	const FBSClipStep* Feet = FBSClipStep::Find(StepClip);
	const ACharacter* Hero = Cast<ACharacter>(Player.GetOwner());
	const IBSActionAnimator* Anim = AnimatorOf(Player);
	const TSharedPtr<FRootMotionSource> Push = Hero ? Hero->GetCharacterMovement()->GetRootMotionSourceByID(StepId) : nullptr;
	FName Clip;
	const float At = Anim ? Anim->ActionAt(Clip) : -1.f;
	StepGone += StepSpeed * DeltaTime;
	const float Left = Feet ? (Feet->At.Last() - StepFrom) * StepShare - StepGone : 0.f;
	if (!Feet || !Push.IsValid() || !bPlanted || At < 0.f || Clip != StepClip || Left < 0.5f || Player.IsRooted())
	{
		StopStep();
		return;
	}
	// Where the clip has him by now, against where he is. A body held by the blow holds the clip, and so the step.
	StepSpeed = FMath::Clamp(((Feet->Gone(At) - StepFrom) * StepShare - StepGone) / DeltaTime, 0.f, 1400.f);
	static_cast<FRootMotionSource_ConstantForce*>(Push.Get())->Force = StepWay * StepSpeed;
}

void UBSActionSubsystem::Bite(UBSCombatComponent& Player, UBSCombatComponent& Target, const FBSActWeapon& Weapon, EBSActBlow Blow)
{
	UBSEffectsSubsystem* Effects = GetWorld()->GetSubsystem<UBSEffectsSubsystem>();
	const bool bStruck = Phase == EBSActPhase::Windup || Phase == EBSActPhase::Recover;
	if (!Effects || !bStruck || (Blow != EBSActBlow::Light && Blow != EBSActBlow::Heavy && Blow != EBSActBlow::Skill))
	{
		return;
	}
	const bool bLast = Blow == EBSActBlow::Light && Weapon.Chain.Num() > 1 && Combo == Weapon.Chain.Num() - 1;
	const bool bMany = Now.Move.How == TEXT("flurry");
	const float Still = Weapon.Weight * (Blow == EBSActBlow::Heavy ? HeavyHoldStill : bLast ? FinishHold : Blow == EBSActBlow::Skill && !bMany ? SkillHold : LightHold);
	Effects->HoldUnit(&Target, Still, (Target.GetUnitLocation() - Player.GetUnitLocation()).GetSafeNormal2D());
	// However many it meets, one blow stops him once and shakes the picture once.
	const double Time = GetWorld()->GetTimeSeconds();
	if (Time - BitAt < 0.06)
	{
		return;
	}
	BitAt = Time;
	Effects->HoldUnit(&Player, Still);
	const bool bHard = Blow == EBSActBlow::Heavy || bLast;
	Effects->ShakeCamera(bHard ? EBSFxShake::Medium : EBSFxShake::Light, Weapon.Weight * (Blow == EBSActBlow::Heavy ? 1.25f : 1.f));
}

void UBSActionSubsystem::StopStep()
{
	const UBSCombatComponent* Player = Bound.Get();
	const ACharacter* Hero = Player ? Cast<ACharacter>(Player->GetOwner()) : nullptr;
	if (StepId != 0 && Hero)
	{
		Hero->GetCharacterMovement()->RemoveRootMotionSourceByID(StepId);
	}
	StepId = 0;
	StepClip = NAME_None;
	StepSpeed = 0.f;
}

bool UBSActionSubsystem::StartHeavy(UBSCombatComponent& Player)
{
	const FBSActWeapon* Weapon = GetActive();
	const FBSSkillSpec* Basic = Weapon ? Player.FindSkillById(Weapon->BasicId) : nullptr;
	if (!Basic || (Stamina <= 0.f && !Weapon->Heavy.bFromPress))
	{
		return false;
	}
	// Charged while the button is held; the blow comes when it goes up.
	Phase = EBSActPhase::Draw;
	PhaseTime = 0.f;
	ChargeTime = 0.f;
	ReadyLeft = ReadySeconds;
	bBlocking = false;
	Player.HoldReady(0.5f);
	FaceAim(Player);
	return true;
}

float UBSActionSubsystem::GetDrawShare() const
{
	const FBSActWeapon* Weapon = GetActive();
	if (Phase != EBSActPhase::Draw || !Weapon)
	{
		return 0.f;
	}
	const float Speed = FMath::Max(1.f + SumFor(EBSActStat::Draw, Weapon->Id) + SumFor(EBSActStat::Speed, Weapon->Id), 0.3f);
	// A bow draws from the button's first moment, but only a hold longer than a tap begins to charge.
	const float Held = ChargeTime - (Weapon->Heavy.bFromPress ? FBSActionData::Get().Rules.HeavyHold : 0.f);
	return FMath::Clamp(Held * Speed / FMath::Max(Weapon->Heavy.DrawSeconds, 0.05f), 0.f, 1.f);
}

void UBSActionSubsystem::LooseDraw(UBSCombatComponent& Player)
{
	const FBSActWeapon* Weapon = GetActive();
	const FBSSkillSpec* Basic = Weapon ? Player.FindSkillById(Weapon->BasicId) : nullptr;
	const float Share = GetDrawShare();
	Phase = EBSActPhase::Idle;
	bLooseWhenFull = false;
	if (!Basic)
	{
		return;
	}
	const FBSActRules& Rules = FBSActionData::Get().Rules;
	const bool bHeavy = !Weapon->Heavy.bFromPress || Share >= 0.35f;
	float Factor = FMath::Lerp(Weapon->Light.Factor, Weapon->Heavy.Factor, Share);
	if (bHeavy)
	{
		Combo = 0;
		ComboLeft = 0.f;
		Spend(Rules.HeavyCost);
	}
	else
	{
		// A bow's tap: a light shot, one of a row like any other weapon's.
		Combo = ComboLeft > 0.f ? (Combo + 1) % Rules.Combo.Num() : 0;
		Factor *= Rules.Combo[Combo];
	}
	StartMove(Player, Weapon->Heavy, *Basic, bHeavy ? EBSActBlow::Heavy : EBSActBlow::Light, Factor, true);
	if (!bHeavy)
	{
		ComboLeft = Now.Total + Rules.ComboKeep;
	}
}

void UBSActionSubsystem::StartWait(UBSCombatComponent& Player, const FBSSkillSpec& Skill)
{
	const FBSActWeapon* Weapon = GetActive();
	const float Seconds = Skill.Cooldown * (Skill.bRacial || !Weapon ? 1.f : FMath::Max(1.f + SumFor(EBSActStat::Cooldown, Weapon->Id, Skill.Id), 0.2f));
	Player.StartCooldown(Skill.Id, Seconds);
}

bool UBSActionSubsystem::StartSkill(UBSCombatComponent& Player, int32 Index)
{
	const FBSActWeapon* Weapon = GetActive();
	const FName Id = GetSkillOnKey(Index);
	const FBSSkillSpec* Found = Player.FindSkillById(Id);
	if (!Weapon || !Found || !KnowsSkill(*Found) || Player.GetOwnCooldownLeft(Id) > 0.f)
	{
		return false;
	}
	const FBSSkillSpec Skill = *Found;
	FBSActMove Move;
	if (const FBSActMove* Its = Weapon->Moves.Find(Id))
	{
		Move = *Its;
	}
	else
	{
		// The race's own ability.
		Move.How = Skill.Target == EBSSkillTarget::SelfArea ? FName(TEXT("ring")) : FName(TEXT("self"));
		Move.Windup = 0.15f;
		Move.Total = 0.5f;
	}
	Combo = 0;
	ComboLeft = 0.f;
	StartWait(Player, Skill);
	const bool bHere = bPlaced && IsForGround(Move);
	const FVector There = PlacedAt;
	bPlaced = false;
	StartMove(Player, Move, Skill, EBSActBlow::Skill, 1.f);
	Now.bHasPlace = bHere;
	Now.Place = There;
	return true;
}

bool UBSActionSubsystem::StartDodge(UBSCombatComponent& Player)
{
	const FBSActRules& Rules = FBSActionData::Get().Rules;
	const FBSActWeapon* Weapon = GetActive();
	ACharacter* Hero = Cast<ACharacter>(Player.GetOwner());
	UCharacterMovementComponent* Legs = Hero ? Hero->GetCharacterMovement() : nullptr;
	const float Cost = Rules.DodgeCost * (1.f + (Weapon ? SumFor(EBSActStat::DodgeCost, Weapon->Id) : 0.f));
	if (!Legs || !Legs->IsMovingOnGround() || Player.IsRooted())
	{
		return false;
	}
	if (Stamina < Cost)
	{
		if (UBSUISubsystem* UI = UBSUISubsystem::Get(this)) { UI->ShowError(TEXT("Not enough stamina")); }
		Asked = EBSActAsk::None;
		return false;
	}
	EndMove(true);
	Spend(Cost);
	const FRotator View(0.f, bHasAim ? AimWay.Rotation().Yaw : Hero->GetActorRotation().Yaw, 0.f);
	const FVector2D Keys = MoveKeys.IsNearlyZero() ? FVector2D(-1.0, 0.0) : MoveKeys.GetSafeNormal();   // no key: a step back
	const FVector Way = View.RotateVector(FVector(Keys.X, Keys.Y, 0.0));
	Phase = EBSActPhase::Dodge;
	PhaseTime = 0.f;
	ReadyLeft = ReadySeconds;
	bBlocking = false;
	DodgedAt = GetWorld()->GetTimeSeconds();
	TSharedPtr<FRootMotionSource_ConstantForce> Push = MakeShared<FRootMotionSource_ConstantForce>();
	Push->InstanceName = TEXT("BSActionDodge");
	Push->AccumulateMode = ERootMotionAccumulateMode::Override;
	Push->Priority = 5;
	Push->Force = Way * (Rules.DodgeCm / FMath::Max(Rules.DodgeSeconds, 0.05f));
	Push->Duration = Rules.DodgeSeconds;
	Push->Settings.SetFlag(ERootMotionSourceSettingsFlags::UseSensitiveLiftoffCheck);
	Push->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
	Push->FinishVelocityParams.ClampVelocity = 300.f;
	Legs->ApplyRootMotionSource(Push);
	// He turns the way he goes and rolls; the clip's last part, coming up out of the crouch, plays out after the dodge.
	DodgeYaw = static_cast<float>(Way.Rotation().Yaw);
	Player.PlayForAction(TEXT("Roll"), 0.7f / FMath::Max(Rules.DodgeSeconds, 0.05f));
	if (Weapon)
	{
		FireRules(EBSActEvent::Dodge, *Weapon, NAME_None, nullptr);
	}
	return true;
}

bool UBSActionSubsystem::StartSwap(UBSCombatComponent& Player)
{
	if (SwapWaitLeft > 0.f || !GetWeapon(1 - ActiveSlot))
	{
		return false;
	}
	EndMove(true);
	bBlocking = bAiming = false;
	Combo = 0;
	ComboLeft = 0.f;
	UseWeapon(Player, 1 - ActiveSlot, true);
	SwapWaitLeft = FBSActionData::Get().Rules.SwapWait;
	SwappedAt = GetWorld()->GetTimeSeconds();
	Phase = EBSActPhase::Swap;
	PhaseTime = 0.f;
	ReadyLeft = ReadySeconds;
	Player.HoldReady(FBSActionData::Get().Rules.SwapSeconds);
	if (IBSHeroPawn* Body = Cast<IBSHeroPawn>(Player.GetOwner()))
	{
		Body->SetWeaponsDrawn(true);
	}
	if (const FBSActWeapon* Weapon = GetActive())
	{
		FireRules(EBSActEvent::Swap, *Weapon, NAME_None, nullptr);
		if (UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this))
		{
			Combat->Note(FString::Printf(TEXT("%s takes the %s"), *Player.GetUnitName(), *Weapon->Name));
		}
	}
	return true;
}

/** What waits is done as soon as he is free for it; true when it is done or can never be. */
bool UBSActionSubsystem::TryAsk(UBSCombatComponent& Player)
{
	if (!MayFight(Player))
	{
		return false;
	}
	// How far he is through getting over his last blow.
	const float Over = Phase == EBSActPhase::Recover ? FMath::Clamp((Now.Time - Now.Windup) / FMath::Max(Now.Total - Now.Windup, 0.01f), 0.f, 1.f) : 0.f;
	const bool bIdle = Phase == EBSActPhase::Idle;
	switch (Asked)
	{
	case EBSActAsk::Light: return (bIdle || Over >= 0.7f) && StartLight(Player);
	case EBSActAsk::Heavy: return (bIdle || Over >= 0.7f) && StartHeavy(Player);
	case EBSActAsk::Skill: return (bIdle || Over >= 0.4f || Phase == EBSActPhase::Draw) && StartSkill(Player, AskedSkill);
	case EBSActAsk::Dodge: return (bIdle || Over > 0.f || Phase == EBSActPhase::Draw) && StartDodge(Player);
	case EBSActAsk::Swap: return (bIdle || Over > 0.f || Phase == EBSActPhase::Draw) && StartSwap(Player);
	default: return false;
	}
}

// ------------------------------------------------------------------------------------------------ the blows

int32 UBSActionSubsystem::Swing(UBSCombatComponent& Player, const FBSSkillSpec& Skill, float Factor, float Arc, float Reach, EBSActBlow Blow, int32 Most)
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const FBSActWeapon* Weapon = GetActive();
	if (!Combat || !Weapon)
	{
		return 0;
	}
	Reach *= 1.f + SumFor(EBSActStat::Reach, Weapon->Id, Skill.Id);
	TArray<UBSCombatComponent*> Near;
	Combat->GetHostilesNear(&Player, Reach + 600.f, Near);
	const FVector Here = Player.GetUnitLocation();
	const FVector Ahead = (bHasAim ? AimWay : Player.GetOwner()->GetActorForwardVector()).GetSafeNormal2D();
	const float Cosine = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(Arc, 10.f, 359.f) * 0.5f));
	int32 Struck = 0;
	for (UBSCombatComponent* Unit : Near)
	{
		if (Most > 0 && Struck >= Most)
		{
			break;
		}
		const FBSFootprint Print = Unit->GetFootprint();
		if (FBSFootprint::Gap(FBSFootprint::Circle(Here, 20.f), Print) + 20.f > Reach || FMath::Abs(Unit->GetUnitLocation().Z - Here.Z) > 260.0)
		{
			continue;
		}
		// The nearest of his body's line, not its middle: a long beast is struck on its flank.
		const FVector2D On = FMath::ClosestPointOnSegment2D(FVector2D(Here), Print.Start, Print.End);
		const FVector To = (FVector(On, Here.Z) - Here).GetSafeNormal2D();
		const bool bTouches = FBSFootprint::Gap(FBSFootprint::Circle(Here, 45.f), Print) <= 0.f;
		if (FVector::DotProduct(Ahead, To) < (bTouches ? FMath::Min(Cosine, 0.f) : Cosine) || !Player.HasLineOfSight(Unit))
		{
			continue;
		}
		Player.StrikeForAction(Unit, Skill, Factor, static_cast<uint8>(Blow), false);
		++Struck;
	}
	return Struck;
}

void UBSActionSubsystem::Shoot(UBSCombatComponent& Player, const FBSActMove& Move, const FBSSkillSpec& Skill, float Factor, EBSActBlow Blow)
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const AActor* Body = Player.GetOwner();
	if (!Combat || !Body)
	{
		return;
	}
	const FVector Ahead = bHasAim ? AimWay : Body->GetActorForwardVector();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Ahead).GetSafeNormal();
	FVector From = Player.GetUnitLocation() + FVector(0.0, 0.0, MuzzleUp) + Ahead.GetSafeNormal2D() * 30.0 + Side * 16.0;
	const float Range = Move.Range > 0.f ? Move.Range : FMath::Max(Skill.Range, 2500.f) * 1.4f;
	const float Speed = Move.Speed > 0.f ? Move.Speed : FMath::Max(Skill.ProjectileSpeed, 3500.f);
	FVector To = AimPoint - From;
	// Something closer than the hand's own reach: along the view, not back across it.
	const FVector Way = !bHasAim || To.Size() < 120.0 || FVector::DotProduct(To.GetSafeNormal(), Ahead) < 0.5 ? Ahead : To.GetSafeNormal();
	const int32 Count = FMath::Max(Move.Count, 1);
	TSharedPtr<TMap<TWeakObjectPtr<UBSCombatComponent>, int32>> Shared;
	if (Count > 1)
	{
		Shared = MakeShared<TMap<TWeakObjectPtr<UBSCombatComponent>, int32>>();
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Off = Count > 1 ? Move.Spread * (static_cast<float>(Index) / (Count - 1) - 0.5f) : 0.f;
		const FVector Dir = Way.RotateAngleAxis(Off, FVector::UpVector);
		Combat->LaunchFree(&Player, Skill, From, Dir, Speed, Range, Factor, static_cast<uint8>(Blow), Skill.BurstCm > 0.f ? Skill.BurstCm : Move.Burst, Shared);
	}
}

void UBSActionSubsystem::ShotLanded(UBSCombatComponent* Struck, const FBSSkillSpec& Skill, float Factor, uint8 Blow, bool bHead, const FVector& At, float Radius)
{
	UBSCombatComponent* Player = Bound.Get();
	if (!Player || !bApplied)
	{
		return;
	}
	if (Struck)
	{
		Player->StrikeForAction(Struck, Skill, Factor, Blow, bHead);
	}
	else if (Radius <= 0.f)
	{
		return;
	}
	if (Radius > 0.f)
	{
		Burst(*Player, Skill, At, Radius, Factor * 0.6f, static_cast<EBSActBlow>(Blow), Struck);
	}
}

void UBSActionSubsystem::Burst(UBSCombatComponent& Player, const FBSSkillSpec& Skill, const FVector& At, float Radius, float Factor, EBSActBlow Blow, UBSCombatComponent* Except)
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (!Combat)
	{
		return;
	}
	TArray<UBSCombatComponent*> Near;
	Combat->GetHostilesNear(&Player, 12000.f, Near);
	Near.Sort([&At](const UBSCombatComponent& A, const UBSCombatComponent& B) { return FVector::DistSquared2D(A.GetUnitLocation(), At) < FVector::DistSquared2D(B.GetUnitLocation(), At); });
	const TGuardValue<bool> Splash(bSplash, true);
	// No burst strikes a whole crowd: the nearest few to where it falls.
	const int32 Most = (Skill.MaxTargets > 0 ? Skill.MaxTargets : 5) - (Except ? 1 : 0);
	int32 Struck = 0;
	for (UBSCombatComponent* Unit : Near)
	{
		if (Struck < Most && Unit != Except && FBSFootprint::Gap(FBSFootprint::Circle(At, Radius), Unit->GetFootprint()) <= 0.f && FMath::Abs(Unit->GetUnitLocation().Z - At.Z) < 350.0)
		{
			Player.StrikeForAction(Unit, Skill, Factor, static_cast<uint8>(Blow), false);
			++Struck;
		}
	}
	if (Struck == 0 && !Except)
	{
		// It falls all the same where nobody stands.
		if (UBSEffectsSubsystem* Effects = GetWorld()->GetSubsystem<UBSEffectsSubsystem>())
		{
			Effects->PlayAt(Skill.Id, At);
		}
	}
}

void UBSActionSubsystem::ReleaseMove(UBSCombatComponent& Player)
{
	Now.bReleased = true;
	Phase = EBSActPhase::Recover;
	if (Now.bTold)
	{
		Player.OnCastEnded.Broadcast(&Player, Now.Skill.Id, true);
	}
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (!Combat)
	{
		return;
	}
	FaceAim(Player);
	++Swings;
	const FBSActMove Move = Now.Move;
	if (!Move.Loose.IsNone())
	{
		Player.PlayForAction(Move.Loose, 1.f);
	}
	Now.bAfter = !Move.After.IsNone();
	FBSSkillSpec Skill = Now.Skill;
	if (Now.Blow != EBSActBlow::Skill)
	{
		if (Move.Speed > 0.f)
		{
			Shoot(Player, Move, Skill, Now.Factor, Now.Blow);
			return;
		}
		Skill.Knockback = FMath::Max(Skill.Knockback, Move.Knockback);
		const int32 Struck = Swing(Player, Skill, Now.Factor, Move.Arc, Move.Reach, Now.Blow, 0);
		if (Struck == 0)
		{
			Combat->Note(FString::Printf(TEXT("%s's %s cuts the air"), *Player.GetUnitName(), Now.Blow == EBSActBlow::Heavy ? TEXT("heavy attack") : TEXT("light attack")));
		}
		return;
	}
	FBSSkillAim Aim;
	const FName How = Move.How;
	if (Skill.bGrit) { Player.GiveGrit(Skill.BuffSeconds); }
	if (Skill.MoveShare > 0.f) { AddBuff(EBSActStat::Move, Skill.MoveShare - 1.f, Skill.BuffSeconds, Skill.Id); }
	if (Skill.CounterSeconds > 0.f)
	{
		CounterLeft = Skill.CounterSeconds;
		CounterSkill = Skill;
		CounterClip = Move.Answer;
	}
	if (How == TEXT("self") && Skill.DamageMax > 0.f)
	{
		// What it does to others is not done to him: a blast where he stood, or a shot as he goes (TickMove).
		if (Move.Burst > 0.f) { Burst(Player, Skill, Player.GetUnitLocation(), Move.Burst, 1.f, EBSActBlow::Skill, nullptr); }
		Now.bShotAfter = Move.ShotAfter > 0.f;
		FBSSkillSpec Bare = Skill;
		Bare.DamageMin = Bare.DamageMax = 0.f;
		Player.ReleaseForAction(Bare, &Player, Aim);
		return;
	}
	if (How == TEXT("arc"))
	{
		Swing(Player, Skill, 1.f, Move.Arc, Move.Reach, EBSActBlow::Skill, Skill.MaxTargets);
	}
	else if (How == TEXT("shot") || How == TEXT("fan"))
	{
		Shoot(Player, Move, Skill, 1.f, EBSActBlow::Skill);
	}
	else if (How == TEXT("flurry"))
	{
		Now.Cuts = 0;   // TickMove cuts, one after another
	}
	else if (How == TEXT("rush"))
	{
		RushSkill = Skill;
		RushStruck.Reset();
		RushTime = 0.f;
		bRushing = true;
		bRushSawDash = false;
		bRushThrough = Move.bThrough;
		FBSSkillSpec Run = Skill;
		Run.MoveDistance = Skill.RushCm > 0.f ? Skill.RushCm : Move.Rush;
		Run.bCharge = false;
		Run.bDashThrough = Move.bThrough;
		Player.ReleaseForAction(Run, &Player, Aim);
	}
	else if (How == TEXT("ground") || How == TEXT("burst"))
	{
		const FVector At = Now.bHasPlace ? Now.Place : FindPlace(Player, Skill);
		if (How == TEXT("ground"))
		{
			Aim.bHasPoint = true;
			Aim.Point = At;
			Player.ReleaseForAction(Skill, &Player, Aim);
		}
		else
		{
			FFall Fall;
			Fall.Skill = Skill;
			Fall.At = At;
			Fall.Radius = FMath::Max(Skill.Radius, Move.Burst);
			Fall.Left = Skill.DamageMax > 0.f ? UBSCombatSettings::Get()->AreaFallSeconds : 0.f;
			Falls.Add(Fall);
		}
	}
	else if (How == TEXT("friend"))
	{
		UBSCombatComponent* Friend = HoveredFriend.Get();
		Player.ReleaseForAction(Skill, Friend && !Friend->IsDead() && Player.GetDistanceTo(Friend) <= FMath::Max(Skill.Range, 500.f) ? Friend : &Player, Aim);
	}
	else
	{
		// self, ring, line: as the old rules do them, from where he stands and the way he faces.
		Player.ReleaseForAction(Skill, &Player, Aim);
	}
}

void UBSActionSubsystem::TickMove(UBSCombatComponent& Player, float DeltaTime)
{
	PhaseTime += DeltaTime;
	const FBSActRules& Rules = FBSActionData::Get().Rules;
	switch (Phase)
	{
	case EBSActPhase::Windup:
		Now.Time += DeltaTime;
		if (Now.Time >= Now.Windup)
		{
			ReleaseMove(Player);
			// Fast in, slower out: the rest of the clip takes the recovery's time and a little of what follows.
			if (IBSActionAnimator* Anim = bPlanted && Now.Move.How != TEXT("flurry") ? AnimatorOf(Player) : nullptr)
			{
				Anim->FollowThrough(Now.Total - Now.Windup + 0.15f);
			}
		}
		break;
	case EBSActPhase::Recover:
		Now.Time += DeltaTime;
		if (Now.bAfter && Now.Time >= Now.Windup + Now.Move.AfterSeconds)
		{
			Now.bAfter = false;
			PlayTimed(Player, Now.Move.After, Now.Total - Now.Time);
		}
		if (Now.bShotAfter && Now.Time >= Now.Windup + Now.Move.ShotAfter)
		{
			Now.bShotAfter = false;
			const FMoveNow Leap = Now;
			Shoot(Player, Leap.Move, Leap.Skill, 1.f, EBSActBlow::Skill);
			if (Phase != EBSActPhase::Recover) { return; }
		}
		if (Now.Move.How == TEXT("flurry") && Now.Blow == EBSActBlow::Skill)
		{
			const int32 All = FMath::Max(Now.Skill.Hits, 1);
			const float Gap = (Now.Total - Now.Windup) / (All + 1);
			while (Now.Cuts < All && Now.Time >= Now.Windup + Gap * Now.Cuts)
			{
				++Now.Cuts;
				const FMoveNow Cut = Now;
				FaceAim(Player);
				if (Cut.Move.Step > 0.f && bPlanted && Cut.Cuts < All && StepClip.IsNone())
				{
					StepIn(Player, Cut.Move.Step, Gap);   // each cut carries him on
				}
				if (Cut.Move.Clips.Num() > 0 && Cut.Cuts < All)
				{
					PlayTimed(Player, Cut.Move.Clips[Cut.Cuts % Cut.Move.Clips.Num()], Gap);
				}
				Swing(Player, Cut.Skill, 1.f, Cut.Move.Arc, Cut.Move.Reach, EBSActBlow::Skill, FMath::Max(Cut.Skill.MaxTargets, 1));
				if (Phase != EBSActPhase::Recover)
				{
					return;
				}
			}
		}
		if (Now.Time >= Now.Total)
		{
			Phase = EBSActPhase::Idle;
		}
		break;
	case EBSActPhase::Draw:
	{
		ReadyLeft = ReadySeconds;
		Player.HoldReady(0.3f);
		const FBSActWeapon* Weapon = GetActive();
		if (!Weapon)
		{
			Phase = EBSActPhase::Idle;
			break;
		}
		if (bAttackHeld)
		{
			ChargeTime += DeltaTime;
			if (bLooseWhenFull && GetDrawShare() >= 1.f) { bAttackHeld = false; }
		}
		// His arms come up, or the string back, and stay so for as long as the hand does.
		const float Speed = FMath::Max(1.f + SumFor(EBSActStat::Speed, Weapon->Id), 0.3f);
		const float Raised = FMath::Clamp(PhaseTime * Speed / FMath::Max(Weapon->Heavy.RaiseSeconds, 0.02f), 0.f, 1.f);
		if (IBSActionAnimator* Anim = AnimatorOf(Player))
		{
			Anim->HoldAction(Weapon->Heavy.Clip, Weapon->Heavy.HoldAt * FMath::InterpEaseOut(0.f, 1.f, Raised, 2.f));
		}
		if (!bAttackHeld && Raised >= 1.f)
		{
			LooseDraw(Player);
		}
		break;
	}
	case EBSActPhase::Dodge:
		if (PhaseTime >= Rules.DodgeSeconds)
		{
			Phase = EBSActPhase::Idle;
		}
		break;
	case EBSActPhase::Swap:
		if (PhaseTime >= Rules.SwapSeconds)
		{
			Phase = EBSActPhase::Idle;
		}
		break;
	default:
		break;
	}
}

/** A rush strikes whom it meets: a charge stops at the first, a dash goes on through each once. */
void UBSActionSubsystem::TickRush(UBSCombatComponent& Player)
{
	if (!bRushing)
	{
		return;
	}
	bRushSawDash |= Player.IsDashing();
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	TArray<UBSCombatComponent*> Near;
	if (Combat)
	{
		Combat->GetHostilesNear(&Player, 900.f, Near);
	}
	const int32 Most = RushSkill.DamageMax > 0.f || RushSkill.StunSeconds > 0.f ? FMath::Max(RushSkill.MaxTargets, 1) : 0;
	for (UBSCombatComponent* Unit : Near)
	{
		if (RushStruck.Num() >= Most)
		{
			break;
		}
		const FBSFootprint Mine = FBSFootprint::Circle(Player.GetUnitLocation(), bRushThrough ? 90.f : 75.f);
		if (RushStruck.Contains(Unit) || FBSFootprint::Gap(Mine, Unit->GetFootprint()) > 0.f || FMath::Abs(Unit->GetUnitLocation().Z - Player.GetUnitLocation().Z) > 220.0)
		{
			continue;
		}
		RushStruck.Add(Unit);
		if (!bRushThrough)
		{
			bRushing = false;
			Player.StopDashForAction();
		}
		Player.StrikeForAction(Unit, RushSkill, 1.f, static_cast<uint8>(EBSActBlow::Skill), false);
		if (!bRushing)
		{
			return;
		}
	}
	if ((bRushSawDash && !Player.IsDashing()) || RushTime > 1.5f)
	{
		bRushing = false;
	}
}

// ------------------------------------------------------------------------------------------------ the crosshair

UBSCombatComponent* UBSActionSubsystem::SweepUnits(UBSCombatComponent& Source, const FVector& From, const FVector& To, float Radius, bool bFriends, FVector& OutAt, bool& bOutHead, bool& bOutWorld, float SkipFirst) const
{
	bOutHead = false;
	bOutWorld = false;
	OutAt = To;
	const UWorld* World = GetWorld();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const FVector Way = (To - From).GetSafeNormal();
	double Length = (To - From).Size();
	if (!World || !Combat || Length < 0.1)
	{
		return nullptr;
	}
	FCollisionQueryParams Params(TEXT("BSActionShot"), false, Source.GetOwner());
	FCollisionObjectQueryParams Things(ECC_WorldStatic);
	Things.AddObjectTypesToQuery(ECC_WorldDynamic);
	FHitResult Wall;
	const FVector Start = From + Way * FMath::Min<double>(SkipFirst, Length);
	TArray<UBSCombatComponent*> Units;
	Combat->GetUnits(Units);
	for (const UBSCombatComponent* Unit : Units)
	{
		// (A creature's or a person's own parts are no wall: his body is asked below.)
		if (Unit && Unit->GetOwner()) { Params.AddIgnoredActor(Unit->GetOwner()); }
	}
	if (World->LineTraceSingleByChannel(Wall, Start, To, ECC_Visibility, Params))
	{
		bOutWorld = true;
		OutAt = Wall.ImpactPoint;
		Length = (Wall.ImpactPoint - From).Size();
	}
	UBSCombatComponent* Best = nullptr;
	double First = Length;
	for (UBSCombatComponent* Unit : Units)
	{
		if (!Unit || Unit == &Source || Unit->IsDead() || Unit->IsEvading() || (bFriends ? Unit->GetFaction() != Source.GetFaction() : !Source.IsHostileTo(Unit)))
		{
			continue;
		}
		const FVector Middle = Unit->GetUnitLocation();
		const double Along = FVector::DotProduct(Middle - From, Way);
		const double Reach = Unit->GetBodyReach() + 60.0;
		if (Along + Reach < SkipFirst || Along - Reach > First || FMath::PointDistToLine(Middle, Way, From) > Reach + 160.0)
		{
			continue;
		}
		const ACharacter* Body = Cast<ACharacter>(Unit->GetOwner());
		const double Half = Body ? Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.0;
		const double Mid = Body ? Body->GetActorLocation().Z : Middle.Z;
		const FBSFootprint Print = Unit->GetFootprint();
		FVector Head;
		const bool bHead = HeadOf(*Unit, Head);
		const double HeadAlong = bHead ? FVector::DotProduct(Head - From, Way) : 0.0;
		const bool bOnHead = bHead && HeadAlong > SkipFirst && FMath::PointDistToLine(Head, Way, From) < 24.0 + Radius * 0.5;
		double Met = -1.0;
		for (double At = FMath::Max(Along - Reach, static_cast<double>(SkipFirst)); At <= FMath::Min(Along + Reach, First); At += 12.0)
		{
			const FVector Point = From + Way * At;
			if (Point.Z >= Mid - Half - 15.0 && Point.Z <= Mid + Half + 25.0 && FBSFootprint::Gap(FBSFootprint::Circle(Point, Radius), Print) <= 0.f)
			{
				Met = At;
				break;
			}
		}
		// The head counts when it is where the shot goes in, not when the whole body is in front of it. Measured from there and
		// not from the end of this stretch: an arrow goes a stretch a frame, and its head must not hang on the frame rate.
		const bool bThroughHead = bOnHead && (Met < 0.0 || HeadAlong < Met + 70.0);
		if (Met < 0.0 && bThroughHead)
		{
			Met = HeadAlong;   // a head can stand above the capsule
		}
		if (Met >= 0.0 && Met <= First)
		{
			First = Met;
			Best = Unit;
			OutAt = From + Way * Met;
			bOutHead = bThroughHead;
			UE_LOG(LogBrokenSky, Verbose, TEXT("Action sweep: %s met at %.0f, head at %.0f, %.0f from the line, he looks %.0f degrees from it"), *Unit->GetUnitName(), Met, HeadAlong,
				bHead ? FMath::PointDistToLine(Head, Way, From) : -1.0, FMath::Abs(FMath::FindDeltaAngleDegrees(static_cast<double>(Unit->GetOwner()->GetActorRotation().Yaw), Way.Rotation().Yaw)));
			bOutWorld = false;
		}
	}
	return Best;
}

void UBSActionSubsystem::TickAim(UBSCombatComponent& Player)
{
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	bHasAim = Controller && Controller->PlayerCameraManager && Player.GetOwner();
	if (!bHasAim)
	{
		return;
	}
	FVector Eye;
	FRotator View;
	Controller->GetPlayerViewPoint(Eye, View);
	AimFrom = Eye;
	AimWay = Controller->GetControlRotation().Vector();
	// Only what stands before him: not the tree between the camera and his back.
	const float Skip = FMath::Max(static_cast<float>(FVector::DotProduct(Player.GetUnitLocation() - Eye, AimWay)) + 20.f, 0.f);
	bool bHead = false;
	bool bWorld = false;
	FVector At;
	UBSCombatComponent* Foe = SweepUnits(Player, Eye, Eye + AimWay * 9000.0, 6.f, false, At, bHead, bWorld, Skip);
	AimPoint = At;
	bOnFoe = Foe != nullptr;
	if (Foe)
	{
		Hovered = Foe;
		HoverLeft = HoverSeconds;
	}
	const FBSActWeapon* Weapon = GetActive();
	HoveredFriend = nullptr;
	if (Weapon && Weapon->ClassId == TEXT("cl_mender"))
	{
		FVector Ignored;
		HoveredFriend = SweepUnits(Player, Eye, Eye + AimWay * 3500.0, 40.f, true, Ignored, bHead, bWorld, Skip);
	}
	// The old target is what the target's frame shows: whoever the crosshair is on, or was a moment ago.
	UBSCombatComponent* Shown = Hovered.Get();
	if (Shown && (Shown->IsDead() || HoverLeft <= 0.f))
	{
		Hovered = nullptr;
		Shown = nullptr;
	}
	if (Player.GetTarget() != Shown)
	{
		Player.SetTarget(Shown);
	}
}

float UBSActionSubsystem::GetSpreadPixels() const
{
	return Phase == EBSActPhase::Draw ? FMath::Lerp(20.f, 6.f, GetDrawShare()) : GetSightZoom() > 0.f ? 4.f : bAiming ? 8.f : 14.f;
}

// ------------------------------------------------------------------------------------------------ each frame

void UBSActionSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UBSCombatComponent* Player = GetPlayer();
	const bool bWants = Player && WantsOn();
	if (bApplied && (!bWants || Bound.Get() != Player))
	{
		End();
	}
	if (!bWants)
	{
		return;
	}
	if (!bApplied || bReapply)
	{
		Begin(*Player);
	}
	const FBSActWeapon* Weapon = GetActive();
	if (!Weapon)
	{
		return;
	}
	if (Player->GetClassId() != Weapon->ClassId)
	{
		// A console's class or a save made him something else: that weapon is in this hand now.
		if (const FBSActWeapon* His = FBSActionData::Get().FindByClass(Player->GetClassId()))
		{
			if (Slots[1 - ActiveSlot] == His->Id) { Slots[1 - ActiveSlot] = Weapon->Id; }
			Slots[ActiveSlot] = His->Id;
			Weapon = His;
		}
		UseWeapon(*Player, ActiveSlot, false);
	}

	for (int32 Index = Buffs.Num() - 1; Index >= 0; --Index)
	{
		Buffs[Index].Left -= DeltaTime;
		if (Buffs[Index].Left <= 0.f) { Buffs.RemoveAtSwap(Index); }
	}
	ReadyLeft = FMath::Max(ReadyLeft - DeltaTime, 0.f);
	HoverLeft = FMath::Max(HoverLeft - DeltaTime, 0.f);
	SwapWaitLeft = FMath::Max(SwapWaitLeft - DeltaTime, 0.f);
	NoBlockLeft = FMath::Max(NoBlockLeft - DeltaTime, 0.f);
	ComboLeft = FMath::Max(ComboLeft - DeltaTime, 0.f);
	RushTime += DeltaTime;

	if (Player->IsDead() || Player->IsStunned())
	{
		if (Phase == EBSActPhase::Windup || Phase == EBSActPhase::Draw || Phase == EBSActPhase::Recover)
		{
			EndMove(true);
		}
		bRushing = false;
		bBlocking = bAiming = false;
		Asked = EBSActAsk::None;
		if (Player->IsDead())
		{
			Phase = EBSActPhase::Idle;
			Stamina = GetMaxStamina();
			Falls.Reset();
			return;
		}
	}

	TickAim(*Player);
	TickPlace(*Player);

	// The attack button: up soon, a light attack; held, a heavy one.
	if (bAttackHeld)
	{
		AttackHeldFor += DeltaTime;
		if (!bHeavyAsked && AttackHeldFor >= FBSActionData::Get().Rules.HeavyHold)
		{
			bHeavyAsked = true;
			Ask(EBSActAsk::Heavy);
		}
	}
	TickMove(*Player, DeltaTime);
	TickPlanted(*Player, DeltaTime);
	TickStep(*Player, DeltaTime);
	TickRush(*Player);
	CounterLeft = FMath::Max(CounterLeft - DeltaTime, 0.f);
	for (int32 Index = Falls.Num() - 1; Index >= 0; --Index)
	{
		Falls[Index].Left -= DeltaTime;
		if (Falls[Index].Left <= 0.f)
		{
			const FFall Fall = Falls[Index];
			Falls.RemoveAt(Index);
			Burst(*Player, Fall.Skill, Fall.At, Fall.Radius, 1.f, EBSActBlow::Skill, nullptr);
		}
	}
	if (Asked != EBSActAsk::None)
	{
		if (TryAsk(*Player))
		{
			Asked = EBSActAsk::None;
		}
		else
		{
			AskedLeft -= DeltaTime;
			// (A heavy attack still held waits as long as the hand does.)
			if (AskedLeft <= 0.f && !(Asked == EBSActAsk::Heavy && bAttackHeld)) { Asked = EBSActAsk::None; }
		}
	}

	Weapon = GetActive();
	const bool bFree = Phase == EBSActPhase::Idle && MayFight(*Player);
	const bool bBlockNow = Weapon->bBlocks && bRightHeld && bFree && NoBlockLeft <= 0.f && Stamina > 0.f;
	if (bBlockNow && !bBlocking)
	{
		BlockTime = 0.f;
		Player->PlayForAction(TEXT("StandFast"), 1.2f);
	}
	else if (!bBlockNow && bBlocking && Phase == EBSActPhase::Idle)
	{
		Player->PlayForAction(NAME_None, 0.f);
	}
	bBlocking = bBlockNow;
	bAiming = !Weapon->bBlocks && bRightHeld && Phase != EBSActPhase::Dodge && MayFight(*Player);
	// A musket comes to the shoulder while he aims, and down again after.
	const bool bPoseNow = bAiming && !Weapon->AimClip.IsNone() && Phase == EBSActPhase::Idle;
	if (bPoseNow)
	{
		if (IBSActionAnimator* Anim = AnimatorOf(*Player)) { Anim->HoldAction(Weapon->AimClip, 0.1f); }
	}
	else if (bAimPose && Phase == EBSActPhase::Idle)
	{
		Player->PlayForAction(NAME_None, 0.f);
	}
	bAimPose = bPoseNow;
	if (IBSActionAnimator* Anim = AnimatorOf(*Player)) { Anim->CarryAs(Weapon->HoldClip, Weapon->HoldLeftCm, Weapon->bHoldSheathed); }
	if (IBSHeroPawn* Hands = Cast<IBSHeroPawn>(Player->GetOwner())) { Hands->KeepWeaponsOut(!Weapon->HoldClip.IsNone()); }
	if (bBlocking || bAiming)
	{
		BlockTime += DeltaTime;
		ReadyLeft = ReadySeconds;
		Player->HoldReady(0.3f);
	}

	const FBSActRules& Rules = FBSActionData::Get().Rules;
	if (bSprinting && Player->IsInCombat())
	{
		// Out of a fight he may run as long as he likes; in one it costs breath.
		Spend(Rules.SprintCost * DeltaTime);
		bSprintTired |= Stamina <= 0.f;
	}
	bSprintTired &= bSprintHeld && Stamina < 25.f;
	if (StaminaWaitLeft > 0.f)
	{
		StaminaWaitLeft -= DeltaTime;
	}
	else if (!bBlocking && GetDrawShare() < 0.35f)
	{
		Stamina = FMath::Min(Stamina + Rules.StaminaRegen * (1.f + SumFor(EBSActStat::StaminaRegen, Weapon->Id)) * DeltaTime, GetMaxStamina());
	}
	if (IBSHeroPawn* Body = Cast<IBSHeroPawn>(Player->GetOwner()))
	{
		// (A bow's quick shots do not pull the camera about: it comes closer only for one that is held.)
		const bool bClose = bAiming || (!Weapon->bBlocks && GetDrawShare() > 0.12f);
		if (const float Zoom = GetSightZoom(); Zoom > 0.f)
		{
			const double Near = (Zoom - SightZoomLeast) / FMath::Max(Weapon->ZoomMost - SightZoomLeast, 0.1f);
			FVector Sight = FMath::Lerp(SightCamera, SightCameraNear, Near);
			if (const ACharacter* Him = Cast<ACharacter>(Player->GetOwner()); Him && Him->GetMesh())
			{
				// Broader shoulders than a man's would fill the picture: past them and over them.
				const double Broad = FVector::Dist(Him->GetMesh()->GetBoneLocation(TEXT("LeftArm")), Him->GetMesh()->GetBoneLocation(TEXT("RightArm"))) - 40.0;
				Sight += FVector(0.0, 1.0, 0.9) * FMath::Clamp(Broad, 0.0, 40.0);
			}
			Body->SetShoulderCamera(Sight, ViewAt(Zoom));
			return;
		}
		Body->SetShoulderCamera(Phase == EBSActPhase::Dodge ? RollCamera : bClose ? AimCamera : ShoulderCamera, bAiming ? AimView : bSprinting ? ShoulderView + 7.f : ShoulderView);
	}
}

void UBSActionSubsystem::ClearWaits()
{
	if (UBSCombatComponent* Player = Bound.Get())
	{
		Player->CutCooldowns(10000.f);
	}
	SwapWaitLeft = 0.f;
	NoBlockLeft = 0.f;
	Asked = EBSActAsk::None;
}

// ------------------------------------------------------------------------------------------------ the save

void UBSActionSubsystem::WriteSave(FJsonObject& Out) const
{
	Out.SetNumberField(TEXT("active"), ActiveSlot);
	Out.SetStringField(TEXT("first"), Slots[0].ToString());
	Out.SetStringField(TEXT("second"), Slots[1].ToString());
	TSharedRef<FJsonObject> All = MakeShared<FJsonObject>();
	for (const TPair<FName, FBSActProgress>& Pair : Progress)
	{
		TSharedRef<FJsonObject> One = MakeShared<FJsonObject>();
		One->SetNumberField(TEXT("mastery"), Pair.Value.Mastery);
		One->SetNumberField(TEXT("xp"), Pair.Value.Xp);
		TArray<TSharedPtr<FJsonValue>> Learned;
		for (const FName& Node : Pair.Value.Learned) { Learned.Add(MakeShared<FJsonValueString>(Node.ToString())); }
		One->SetArrayField(TEXT("learned"), Learned);
		TArray<TSharedPtr<FJsonValue>> Keys;
		for (const FName& Skill : Pair.Value.Keys) { Keys.Add(MakeShared<FJsonValueString>(Skill.IsNone() ? FString() : Skill.ToString())); }
		One->SetArrayField(TEXT("keys"), Keys);
		if (Pair.Value.bHasPieces)
		{
			One->SetStringField(TEXT("main"), Pair.Value.Main.IsNone() ? FString() : Pair.Value.Main.ToString());
			One->SetStringField(TEXT("off"), Pair.Value.Off.IsNone() ? FString() : Pair.Value.Off.ToString());
		}
		All->SetObjectField(Pair.Key.ToString(), One);
	}
	Out.SetObjectField(TEXT("weapons"), All);
}

void UBSActionSubsystem::ReadSave(const FJsonObject& In, int32 SavedVersion)
{
	ResetSave();
	const FBSActionData& Data = FBSActionData::Get();
	FString First;
	FString Second;
	double Active = 0.0;
	In.TryGetStringField(TEXT("first"), First);
	In.TryGetStringField(TEXT("second"), Second);
	In.TryGetNumberField(TEXT("active"), Active);
	if (Data.Find(FName(*First)) && Data.Find(FName(*Second)) && First != Second)
	{
		Slots[0] = FName(*First);
		Slots[1] = FName(*Second);
		ActiveSlot = Active >= 1.0 ? 1 : 0;
		bFresh = false;
	}
	const TSharedPtr<FJsonObject>* All = nullptr;
	if (!In.TryGetObjectField(TEXT("weapons"), All))
	{
		return;
	}
	for (const FBSActWeapon& Weapon : Data.Weapons)
	{
		const TSharedPtr<FJsonObject>* One = nullptr;
		if (!(*All)->TryGetObjectField(Weapon.Id.ToString(), One))
		{
			continue;
		}
		FBSActProgress& Mine = Progress.Add(Weapon.Id);
		double Value = 0.0;
		if ((*One)->TryGetNumberField(TEXT("mastery"), Value)) { Mine.Mastery = FMath::Clamp(FMath::RoundToInt32(Value), 0, Data.Rules.MaxMastery); }
		if ((*One)->TryGetNumberField(TEXT("xp"), Value)) { Mine.Xp = FMath::Max(static_cast<float>(Value), 0.f); }
		const TArray<TSharedPtr<FJsonValue>>* Learned = nullptr;
		if ((*One)->TryGetArrayField(TEXT("learned"), Learned))
		{
			for (const TSharedPtr<FJsonValue>& Node : *Learned)
			{
				FString Id;
				// Only nodes there still are, and never more than the points pay for.
				if (Node.IsValid() && Node->TryGetString(Id) && Weapon.FindNode(FName(*Id)) && Mine.Learned.Num() < Data.Rules.StartPoints + Mine.Mastery)
				{
					Mine.Learned.Add(FName(*Id));
				}
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr;
		if ((*One)->TryGetArrayField(TEXT("keys"), Keys))
		{
			for (int32 Key = 0; Key < FBSActionData::KeyCount && Key < Keys->Num(); ++Key)
			{
				FString Id;
				if ((*Keys)[Key].IsValid() && (*Keys)[Key]->TryGetString(Id) && !Id.IsEmpty() && Weapon.SkillIds.Contains(FName(*Id))
					&& Mine.Learned.Contains(FName(*Id)) && !MakeArrayView(Mine.Keys).Contains(FName(*Id)))
				{
					Mine.Keys[Key] = FName(*Id);
				}
			}
		}
		else
		{
			FillKeys(Weapon, Mine);   // a save from before the keys could be chosen
		}
		FString Main;
		FString Off;
		if ((*One)->TryGetStringField(TEXT("main"), Main))
		{
			(*One)->TryGetStringField(TEXT("off"), Off);
			Mine.Main = Main.IsEmpty() ? FName() : FName(*Main);
			Mine.Off = Off.IsEmpty() ? FName() : FName(*Off);
			Mine.bHasPieces = true;
		}
	}
}

void UBSActionSubsystem::ResetSave()
{
	Progress.Reset();
	Slots[0] = Slots[1] = NAME_None;
	ActiveSlot = 0;
	bFresh = true;
	bReapply = true;
	Buffs.Reset();
	RuleTimes.Reset();
}

FString UBSActionSubsystem::Describe() const
{
	const FBSActWeapon* First = GetWeapon(0);
	const FBSActWeapon* Second = GetWeapon(1);
	const FBSActWeapon* Active = GetActive();
	static const TCHAR* Words[] = { TEXT("idle"), TEXT("windup"), TEXT("recover"), TEXT("draw"), TEXT("dodge"), TEXT("swap") };
	return FString::Printf(TEXT("on=%d first=%s second=%s active=%s mastery=%d points=%d learned=%d phase=%s stamina=%.0f/%.0f block=%d aim=%d hovered=%s swings=%d"),
		bApplied ? 1 : 0, First ? *First->Id.ToString() : TEXT("none"), Second ? *Second->Id.ToString() : TEXT("none"), Active ? *Active->Id.ToString() : TEXT("none"),
		Active ? GetProgress(Active->Id).Mastery : 0, Active ? GetPoints(Active->Id) : 0, Active ? GetProgress(Active->Id).Learned.Num() : 0, Words[static_cast<int32>(Phase)],
		Stamina, bApplied ? GetMaxStamina() : 0.f, bBlocking ? 1 : 0, bAiming ? 1 : 0, Hovered.IsValid() ? *Hovered->GetUnitName() : TEXT("nobody"), Swings);
}
