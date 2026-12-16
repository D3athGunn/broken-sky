// The cloak under the weapons on the back (armour-light-002, piece C2): the table and the test's commands.
#include "BSBackCarry.h"
#include "Gear/BSWeaponFit.h"
#include "BrokenSky.h"
#include "BSGearSettings.h"
#include "BSItemTypes.h"
#include "BSWornComponent.h"
#include "BSGameSettings.h"
#include "Player/BSHeroPawn.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	struct FCarryKey
	{
		FName Body;
		FName Fit;
		FName Socket;
		FName Mesh;
		FName With;     // the archer's quiver over this bow ("SM_ArcherQuiver+SM_Bow_Common_1" in the table); else none

		bool operator==(const FCarryKey& Other) const
		{
			return Body == Other.Body && Fit == Other.Fit && Socket == Other.Socket && Mesh == Other.Mesh && With == Other.With;
		}

		friend uint32 GetTypeHash(const FCarryKey& Key)
		{
			return HashCombine(HashCombine(HashCombine(GetTypeHash(Key.Body), GetTypeHash(Key.Fit)), HashCombine(GetTypeHash(Key.Socket), GetTypeHash(Key.Mesh))),
				GetTypeHash(Key.With));
		}
	};

	struct FCarryRow
	{
		float Centimetres = 0.f;    // out along Out
		float Degrees = 0.f;        // turned about Axis through the piece's origin (plus: its lower end out)
		FVector Out = FVector::ZeroVector;    // the way out, in the piece's own axes (a shield's face; the others level, back)
		FVector Axis = FVector::ZeroVector;   // the line it turns about, in the same axes
	};

	struct FCarryTable
	{
		bool bLoaded = false;
		TMap<FCarryKey, FCarryRow> Rows;
		TMap<FName, TArray<FName>> Items;         // a mesh's items
		TSet<FName> Bodies;                       // the bodies the table has, as their meshes' names ("SK_HumanMan")
	};

	FCarryTable GCarry;
	int32 GLoads = 0;                         // how often the table was read: part of FBSBackCarry::Stamp
	const FName BareFit(TEXT("Bare"));

	const FCarryTable& Table()
	{
		if (!GCarry.bLoaded)
		{
			FBSBackCarry::Load();
		}
		return GCarry;
	}

	/** The row for this body, fit, socket and weapon: the one over With first (the quiver over that bow), else its own. */
	const FCarryRow* RowOf(FName BodyMesh, FName Fit, FName Socket, FName PieceMesh, FName With)
	{
		const FCarryTable& Rows = Table();
		const FName FitName = Fit.IsNone() ? BareFit : Fit;
		const FCarryRow* Row = With.IsNone() ? nullptr : Rows.Rows.Find({BodyMesh, FitName, Socket, PieceMesh, With});
		return Row ? Row : Rows.Rows.Find({BodyMesh, FitName, Socket, PieceMesh, NAME_None});
	}
}

int32 FBSBackCarry::Stamp()
{
	Table();
	return GLoads;
}

int32 FBSBackCarry::Load()
{
	GCarry = FCarryTable();
	GCarry.bLoaded = true;
	++GLoads;
	const FString File = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data/back_carry.json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSBackCarry: %s is missing or is not JSON: a weapon on the back stays under a worn cloak"), *File);
		return 0;
	}
	const TSharedPtr<FJsonObject>* Weapons = nullptr;
	if (Root->TryGetObjectField(TEXT("weapons"), Weapons) && Weapons && Weapons->IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Entry : (*Weapons)->Values)
		{
			TArray<FName>& Items = GCarry.Items.Add(FName(*Entry.Key));
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (Entry.Value.IsValid() && Entry.Value->TryGetArray(List))
			{
				for (const TSharedPtr<FJsonValue>& Item : *List)
				{
					Items.Add(FName(*Item->AsString()));
				}
			}
		}
	}
	// A level of the table that is not an object (a hand-made mistake) is passed over, not read.
	using FValues = decltype(FJsonObject::Values);
	static const FValues NoValues;
	auto Children = [](const TSharedPtr<FJsonValue>& Value) -> const FValues&
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		return Value.IsValid() && Value->TryGetObject(Object) && Object && Object->IsValid() ? (*Object)->Values : NoValues;
	};
	const TSharedPtr<FJsonObject>* Bodies = nullptr;
	if (Root->TryGetObjectField(TEXT("bodies"), Bodies) && Bodies && Bodies->IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Body : (*Bodies)->Values)
		{
			const FName BodyMesh(*(TEXT("SK_") + Body.Key));
			GCarry.Bodies.Add(BodyMesh);
			for (const TPair<FString, TSharedPtr<FJsonValue>> Fit : Children(Body.Value))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>> Socket : Children(Fit.Value))
				{
					for (const TPair<FString, TSharedPtr<FJsonValue>> Mesh : Children(Socket.Value))
					{
						// [centimetres, degrees, the way out x y z, the turn's axis x y z]
						const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
						FString Own = Mesh.Key;
						FString With;
						Mesh.Key.Split(TEXT("+"), &Own, &With);
						if (Mesh.Value.IsValid() && Mesh.Value->TryGetArray(List) && List->Num() == 8)
						{
							auto At = [List](int32 Index) { return (*List)[Index]->AsNumber(); };
							FCarryRow Row;
							Row.Centimetres = At(0);
							Row.Degrees = At(1);
							Row.Out = FVector(At(2), At(3), At(4)).GetSafeNormal();
							Row.Axis = FVector(At(5), At(6), At(7)).GetSafeNormal();
							GCarry.Rows.Add({BodyMesh, FName(*Fit.Key), FName(*Socket.Key), FName(*Own), With.IsEmpty() ? NAME_None : FName(*With)}, Row);
						}
					}
				}
			}
		}
	}
	UE_LOG(LogBrokenSky, Log, TEXT("BSBackCarry: %d rows for %d bodies"), GCarry.Rows.Num(), GCarry.Bodies.Num());
	return GCarry.Rows.Num();
}

bool FBSBackCarry::Find(FName BodyMesh, FName Fit, FName Socket, FName PieceMesh, float& OutCentimetres, float& OutDegrees, FName With)
{
	const FCarryRow* Row = RowOf(BodyMesh, Fit, Socket, PieceMesh, With);
	OutCentimetres = Row ? Row->Centimetres : 0.f;
	OutDegrees = Row ? Row->Degrees : 0.f;
	return Row != nullptr;
}

FTransform FBSBackCarry::Of(const UObject* BodyMesh, FName JacketFit, FName Socket, const UObject* PieceMesh, const UObject* WithMesh)
{
	if (!BodyMesh || !PieceMesh || Socket.IsNone())
	{
		return FTransform::Identity;
	}
	const FCarryRow* Row = RowOf(BodyMesh->GetFName(), JacketFit, Socket, PieceMesh->GetFName(), WithMesh ? WithMesh->GetFName() : NAME_None);
	if (!Row || (Row->Centimetres == 0.f && Row->Degrees == 0.f) || Row->Out.IsZero() || Row->Axis.IsZero())
	{
		return FTransform::Identity;
	}
	// Turned about its own origin, then moved out: in the piece's axes, before its own shift and its place.
	return FTransform(FQuat(Row->Axis, FMath::DegreesToRadians(Row->Degrees)), Row->Out * Row->Centimetres);
}

const TArray<FName>* FBSBackCarry::ItemsOf(FName PieceMesh)
{
	return Table().Items.Find(PieceMesh);
}

// ---------------------------------------------------------------------------------------------------- test commands

void UBSBackCarryCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSBackCarryCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSBackCarryCheats>(Manager));
		}
	}));
}

void UBSBackCarrySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UBSBackCarryCheats::RegisterWithCheatManagers();
}

void UBSBackCarryCheats::BSBackCarryReload()
{
	UE_LOG(LogBrokenSky, Log, TEXT("BSBackCarryReload: %d rows"), FBSBackCarry::Load());
}

namespace
{
	/** A socket seen from another on the same body: their own transforms when both are on one bone (as the stow code). */
	FTransform SocketFrom(const USkeletalMeshComponent* Body, const USkeletalMeshSocket* Socket, const USkeletalMeshSocket* From)
	{
		return Socket->BoneName == From->BoneName
			? Socket->GetSocketLocalTransform().GetRelativeTransform(From->GetSocketLocalTransform())
			: Body->GetSocketTransform(Socket->SocketName, RTS_Component).GetRelativeTransform(Body->GetSocketTransform(From->SocketName, RTS_Component));
	}
}

void UBSBackCarryCheats::BSBackCarryCheck(const FString& Expect)
{
	// What the caller expects (words joined by commas): "fit=<fit>", "<place>=<item or none>" for what a place shows
	// (chest, hands, legs, feet, back: the look drawn, which is what a picture shows), and the weapon meshes that must
	// be on the back
	FString WantFit;
	TSet<FName> WantMeshes;
	TArray<TPair<EBSEquipSlot, FName>> WantWorn;
	static const TMap<FString, EBSEquipSlot> Places = { { TEXT("chest"), EBSEquipSlot::Chest }, { TEXT("hands"), EBSEquipSlot::Hands },
		{ TEXT("legs"), EBSEquipSlot::Legs }, { TEXT("feet"), EBSEquipSlot::Feet }, { TEXT("back"), EBSEquipSlot::Back } };
	TArray<FString> Words;
	Expect.ParseIntoArray(Words, TEXT(","), true);
	for (const FString& Word : Words)
	{
		FString Key;
		FString Value;
		if (Word.StartsWith(TEXT("fit=")))
		{
			WantFit = Word.Mid(4);
		}
		else if (Word.Split(TEXT("="), &Key, &Value))
		{
			const EBSEquipSlot* Place = Places.Find(Key.ToLower());
			if (!Place)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSBackCarryCheck: '%s' is no place it knows (chest, hands, legs, feet, back): NO"), *Key);
				return;
			}
			WantWorn.Add({ *Place, Value.ToLower() == TEXT("none") ? FName() : FName(*Value) });
		}
		else
		{
			WantMeshes.Add(FName(*Word));
		}
	}
	const APlayerController* Controller = GetPlayerController();
	const ACharacter* Hero = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
	const USkeletalMeshComponent* Body = Hero ? Hero->GetMesh() : nullptr;
	const USkeletalMesh* BodyAsset = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	if (!BodyAsset)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBackCarryCheck: no hero with a body: NO"));
		return;
	}
	const UBSWornComponent* Worn = Hero->FindComponentByClass<UBSWornComponent>();
	const bool bCloak = Worn && Worn->HasPiece(EBSEquipSlot::Back);
	const FName Jacket = Worn ? Worn->ChestFit() : NAME_None;
	const bool bKnown = Table().Bodies.Contains(BodyAsset->GetFName());
	const IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(Hero);
	const FBSHeroBody* BodyRow = UBSGameSettings::Get()->HeroBodies.FindByPredicate([BodyAsset](const FBSHeroBody& Row)
	{
		return Row.Mesh.ResolveObject() == BodyAsset;
	});
	TArray<UStaticMeshComponent*> Pieces;
	Hero->GetComponents<UStaticMeshComponent>(Pieces);
	int32 Seen = 0;
	int32 Wrong = 0;
	TSet<FName> SeenMeshes;
	for (const UStaticMeshComponent* Piece : Pieces)
	{
		const FName Stow = Piece->GetAttachSocketName();
		const UStaticMesh* Mesh = Piece->GetStaticMesh();
		if (!Mesh || Piece->GetAttachParent() != Body || !Stow.ToString().StartsWith(TEXT("Gear_Back")) || !Piece->IsVisible())
		{
			continue;
		}
		const USkeletalMeshSocket* StowSocket = Body->GetSocketByName(Stow);
		if (!StowSocket)
		{
			continue;
		}
		++Seen;
		SeenMeshes.Add(Mesh->GetFName());
		// Where the stow code puts it: over the cloak's socket, else the jacket's, else the socket itself (GearRunFitOf).
		FTransform Over = FTransform::Identity;
		const USkeletalMeshSocket* CloakSocket = bCloak ? Body->GetSocketByName(FName(*(Stow.ToString() + TEXT("Cloak")))) : nullptr;
		const USkeletalMeshSocket* JacketSocket = (!CloakSocket && !Jacket.IsNone()) ? Body->GetSocketByName(FName(*(Stow.ToString() + Jacket.ToString()))) : nullptr;
		if (CloakSocket || JacketSocket)
		{
			Over = SocketFrom(Body, CloakSocket ? CloakSocket : JacketSocket, StowSocket);
		}
		// Two classes can equip different items using the same staff mesh.
		FName Item = NAME_None;
		for (const EBSGearSlot Slot : {EBSGearSlot::MainHand, EBSGearSlot::OffHand, EBSGearSlot::Worn})
		{
			FBSCarriedPiece Carried;
			if (Pawn && Pawn->GetCarriedPiece(Slot, Carried) && Carried.Mesh == Mesh && Carried.Socket == Stow)
			{
				Item = Carried.ItemId;
				break;
			}
		}
		const FBSWeaponLook* Look = Item.IsNone() ? nullptr : UBSGearSettings::LookOf(Item);
		const FVector Own = (Look ? Look->StowedOffset : FVector::ZeroVector)
			+ BSWeaponFit::BowOffset(BodyAsset->GetFName(), Stow);
		float Centimetres = 0.f;
		float Degrees = 0.f;
		// The archer's quiver lies over the bow on the back with it: the other piece on the back is its "with".
		const UStaticMesh* With = nullptr;
		for (const UStaticMeshComponent* Other : Pieces)
		{
			if (Other != Piece && Other->GetStaticMesh() && Other->GetAttachParent() == Body && Other->GetAttachSocketName() == FName(TEXT("Gear_BackBow")))
			{
				With = Other->GetStaticMesh();
			}
		}
		const bool bRow = FBSBackCarry::Find(BodyAsset->GetFName(), Jacket, Stow, Mesh->GetFName(), Centimetres, Degrees, With ? With->GetFName() : NAME_None);
		const FTransform Carry = bCloak ? FBSBackCarry::Of(BodyAsset, Jacket, Stow, Mesh, With) : FTransform::Identity;
		const FTransform Without = FTransform(Own) * Over;
		const auto* Measured = BSWeaponFit::Find(BodyAsset->GetFName(), Jacket, bCloak, Stow, Mesh->GetFName());
		// A missing measured file must not validate its own socket fallback.
		if (!Measured && BodyRow && (Stow == TEXT("Gear_BackShield") || Stow == TEXT("Gear_BackBow") || Stow == TEXT("Gear_BackQuiver")))
		{
			++Wrong;
			UE_LOG(LogBrokenSky, Error, TEXT("BSBackCarryCheck: missing measured fit for %s %s%s %s %s: NO"),
				*BodyAsset->GetName(), Jacket.IsNone() ? TEXT("Bare") : *Jacket.ToString(), bCloak ? TEXT("+") : TEXT(""),
				*Stow.ToString(), *Mesh->GetName());
			continue;
		}
		const FTransform Wanted = Measured ? Measured->Place : Carry * Without;
		const FTransform Is = Piece->GetRelativeTransform();
		const float Off = FVector::Dist(Is.GetLocation(), Wanted.GetLocation());
		const float Turned = FMath::RadiansToDegrees(Is.GetRotation().AngularDistance(Wanted.GetRotation()));
		// Its foot, 40 cm down its length: how much further out it is than without the carry (along the way out)
		const FCarryRow* Row = RowOf(BodyAsset->GetFName(), Jacket, Stow, Mesh->GetFName(), With ? With->GetFName() : NAME_None);
		const FVector Foot(0.f, 0.f, -40.f);
		const float FootOut = Row ? FVector::DotProduct(Without.TransformVector(Row->Out),
			Wanted.TransformPosition(Foot) - Without.TransformPosition(Foot)) : 0.f;
		// The item keeps its stowed reduction on top of this body's dimensions.
		// The carry and the shift above stay in real centimetres.
		const float Stowed = (Look && Look->StowedScale > 0.f) ? Look->StowedScale : 1.f;
		const FVector WantSize = UBSGearSettings::BodyPieceScale(Stow, BodyRow ? BodyRow->GearScale : 1.f) * (Stowed * (Measured ? Measured->Scale : 1.));
		const FVector Size = Piece->GetRelativeScale3D();
		// Over a cloak, one of the modular bodies must have its row; the piece must be where it is wanted, at its size.
		const bool bNeedsRow = bCloak && bKnown;
		const bool bOk = Off < 0.2f && Turned < 0.2f && Size.Equals(WantSize, 0.002) && (Measured || ((!bNeedsRow || bRow)
			&& (bNeedsRow || Carry.Equals(FTransform::Identity))));
		Wrong += bOk ? 0 : 1;
		const TCHAR* What = Measured ? TEXT("measured socket") : !bCloak ? TEXT("no cloak: not carried") : !bKnown ? TEXT("not one of the modular bodies: not carried")
			: bRow ? TEXT("carried") : TEXT("no row in back_carry.json");
		UE_LOG(LogBrokenSky, Log, TEXT("BSBackCarry: %s %s %s %s (%s): %s; the table says out %.1f cm, turned %+.1f; the piece is %.2f cm and %.2f degrees off where it is wanted, its foot %.1f cm further out; size %s (expected %s): %s"),
			*BodyAsset->GetName(), Jacket.IsNone() ? TEXT("Bare") : *Jacket.ToString(), *Stow.ToString(), *Mesh->GetName(), *Item.ToString(), What,
			bRow ? Centimetres : 0.f, bRow ? Degrees : 0.f, Off, Turned, FootOut, *Size.ToString(), *WantSize.ToString(), bOk ? TEXT("yes") : TEXT("NO"));
		if (!bOk)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSBackCarry: %s on %s is not where it is wanted: NO"), *Mesh->GetName(), *Stow.ToString());
		}
	}
	const FString Fit = Jacket.IsNone() ? FString(TEXT("Bare")) : Jacket.ToString();
	if (!WantFit.IsEmpty() && WantFit != Fit)
	{
		++Wrong;
		UE_LOG(LogBrokenSky, Error, TEXT("BSBackCarryCheck: he wears the jacket fit %s, not %s: NO"), *Fit, *WantFit);
	}
	for (const TPair<EBSEquipSlot, FName>& Want : WantWorn)
	{
		const FName Shows = Worn ? Worn->GetWorn(Want.Key) : NAME_None;
		if (Shows != Want.Value)
		{
			++Wrong;
			UE_LOG(LogBrokenSky, Error, TEXT("BSBackCarryCheck: his %s shows %s, not %s: NO"), *UEnum::GetDisplayValueAsText(Want.Key).ToString(),
				Shows.IsNone() ? TEXT("nothing") : *Shows.ToString(), Want.Value.IsNone() ? TEXT("nothing") : *Want.Value.ToString());
		}
	}
	for (const FName& Want : WantMeshes)
	{
		if (!SeenMeshes.Contains(Want))
		{
			++Wrong;
			UE_LOG(LogBrokenSky, Error, TEXT("BSBackCarryCheck: %s is not on his back: NO"), *Want.ToString());
		}
	}
	UE_LOG(LogBrokenSky, Log, TEXT("BSBackCarryCheck: %d pieces on the back, %d not where they are wanted or missing%s: %s"), Seen, Wrong,
		Expect.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (expected %s)"), *Expect), Seen > 0 && Wrong == 0 ? TEXT("yes") : TEXT("NO"));
}
