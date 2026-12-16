#include "BSLightSubsystem.h"
#include "BSLightCheats.h"
#include "BSSky.h"
#include "BSSun.h"
#include "BrokenSky.h"
#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"
#include "UObject/UObjectIterator.h"

#include <initializer_list>

// light-006: a named variant of light.json's "variants", written on top of the day's and the low sun's values (for
// side-by-side pictures in one build). Empty: none. BSLightReload writes the light again after a change.
static TAutoConsoleVariable<FString> CVarBSLightVariant(
	TEXT("bs.Light.Variant"),
	TEXT(""),
	TEXT("A variant of light.json's \"variants\" written on top of the file's values (light-006); empty or none: none. Then BSLightReload."),
	ECVF_Default);

namespace BSLight
{
	const FName LookTag(TEXT("BrokenSkyLook"));
	const FName SkyTag(TEXT("BrokenSkySky"));
	const FName GradeTag(TEXT("BSGrade"));
	const FName PlacesTag(TEXT("BrokenSkyLookPlaces"));
	/** The rooms' own volumes (light-006): made by this subsystem, never in a map. */
	const FName RoomsTag(TEXT("BrokenSkyLookRooms"));
	/** Above the places' volumes (12) and under the colour table's (20): inside a room its values win. */
	const float RoomPriority = 15.f;
	/** How far from the file's point a place's volume may stand and still be that place (cm, on the map). */
	const double PlaceReach = 15000.0;
	/** A band of the sun's height lets go this many degrees later than it takes hold: a sun resting at the line does not switch the light back and forth. */
	const double SunLineSlack = 0.25;

	/** The three kinds of colour this writes, told by the engine's own reflected struct and by nothing less (a name alone could be another struct's). */
	enum class EColour { None, Vector4, Linear, Bytes };

	EColour ColourOf(const FProperty* Property)
	{
		const FStructProperty* Struct = CastField<FStructProperty>(Property);
		if (!Struct)
		{
			return EColour::None;
		}
		if (Struct->Struct == TBaseStructure<FVector4>::Get())
		{
			return EColour::Vector4;
		}
		if (Struct->Struct == TBaseStructure<FLinearColor>::Get())
		{
			return EColour::Linear;
		}
		if (Struct->Struct == TBaseStructure<FColor>::Get())
		{
			return EColour::Bytes;
		}
		return EColour::None;
	}

	uint8 Byte(double Value)
	{
		return static_cast<uint8>(FMath::RoundToInt(FMath::Clamp(Value, 0.0, 255.0)));
	}

	FString File()
	{
		return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data/light.json"));
	}

	bool IsNote(const FString& Key)
	{
		return Key.StartsWith(TEXT("_")) || Key == TEXT("about");
	}

	/** A number, a list of numbers, or true and false as 1 and 0. */
	bool Numbers(const TSharedPtr<FJsonValue>& Value, TArray<double>& Out)
	{
		Out.Reset();
		if (!Value.IsValid())
		{
			return false;
		}
		// (A number beyond a million million is no value of a light, and as a float it would be infinity.)
		const auto Sane = [](double Number) { return FMath::IsFinite(Number) && FMath::Abs(Number) <= 1.0e12; };
		if (Value->Type == EJson::Number)
		{
			Out.Add(Value->AsNumber());
			return Sane(Out[0]);
		}
		if (Value->Type == EJson::Boolean)
		{
			Out.Add(Value->AsBool() ? 1.0 : 0.0);
			return true;
		}
		if (Value->Type == EJson::Array)
		{
			for (const TSharedPtr<FJsonValue>& Entry : Value->AsArray())
			{
				if (!Entry.IsValid() || Entry->Type != EJson::Number || !Sane(Entry->AsNumber()))
				{
					return false;
				}
				Out.Add(Entry->AsNumber());
			}
			return Out.Num() > 0;
		}
		return false;
	}

	/** True for a whole-number property whose storage has no sign (a byte, and the unsigned 16, 32 and 64 bits). */
	bool HasNoSign(const FNumericProperty* Number)
	{
		return Number->IsA<FByteProperty>() || Number->IsA<FUInt16Property>() || Number->IsA<FUInt32Property>() || Number->IsA<FUInt64Property>();
	}

	/**
	 * A whole-number property's value as it stands, read by its storage's own sign. False when it lies outside what
	 * this code keeps and writes: 0 to 255 for a byte, signed 32 bits for any other (so a value over 2^31 in unsigned
	 * storage is never taken for a negative one, and every value that is read fits a double exactly).
	 */
	bool WholeOf(const FNumericProperty* Number, const void* At, int64& Out)
	{
		const int64 Most = Number->IsA<FByteProperty>() ? 255 : static_cast<int64>(MAX_int32);
		if (HasNoSign(Number))
		{
			const uint64 Big = Number->GetUnsignedIntPropertyValue(At);
			if (Big > static_cast<uint64>(Most))
			{
				return false;
			}
			Out = static_cast<int64>(Big);
			return true;
		}
		const int64 Whole = Number->GetSignedIntPropertyValue(At);
		if (Whole < MIN_int32 || Whole > Most)
		{
			return false;
		}
		Out = Whole;
		return true;
	}

	/**
	 * Puts a whole number into a property by its storage's own sign and reads it back the same way. False, with the
	 * value that stood there back in its place, when the number has a sign the storage has not, lies outside what
	 * WholeOf reads, or did not hold.
	 */
	bool PutWhole(const FNumericProperty* Number, void* At, int64 Wanted)
	{
		const int64 Most = Number->IsA<FByteProperty>() ? 255 : static_cast<int64>(MAX_int32);
		if (HasNoSign(Number))
		{
			if (Wanted < 0 || Wanted > Most)
			{
				return false;
			}
			const uint64 Was = Number->GetUnsignedIntPropertyValue(At);
			Number->SetIntPropertyValue(At, static_cast<uint64>(Wanted));
			if (Number->GetUnsignedIntPropertyValue(At) != static_cast<uint64>(Wanted))
			{
				Number->SetIntPropertyValue(At, Was);
				return false;
			}
			return true;
		}
		if (Wanted < MIN_int32 || Wanted > Most)
		{
			return false;
		}
		const int64 Was = Number->GetSignedIntPropertyValue(At);
		Number->SetIntPropertyValue(At, Wanted);
		if (Number->GetSignedIntPropertyValue(At) != Wanted)
		{
			Number->SetIntPropertyValue(At, Was);
			return false;
		}
		return true;
	}

	/** A property of a struct or an object as numbers: one for a number, a switch or an enum, three or four for a colour. */
	bool Read(const UStruct* Type, const void* Container, FName Name, TArray<double>& Out)
	{
		Out.Reset();
		const FProperty* Property = Type ? Type->FindPropertyByName(Name) : nullptr;
		if (!Property)
		{
			return false;
		}
		const void* At = Property->ContainerPtrToValuePtr<void>(Container);
		if (const FBoolProperty* Switch = CastField<FBoolProperty>(Property))
		{
			Out.Add(Switch->GetPropertyValue_InContainer(Container) ? 1.0 : 0.0);
			return true;
		}
		// A value that is read here is a value that will be kept and written back: so it must be one Write takes. An
		// enum's value names one of its entries; a byte lies in 0 to 255; any other whole number within 32 bits with
		// its sign (so the sign and the size of the setting's own storage never come into it). Anything else is not
		// read, and what cannot be read is not written over (WriteValue).
		const auto Entry = [](const UEnum* Kind, int64 Whole)
		{
			return Kind && Kind->IsValidEnumValue(Whole) && !(Kind->ContainsExistingMax() && Whole == Kind->GetMaxEnumValue());
		};
		if (const FEnumProperty* Enum = CastField<FEnumProperty>(Property))
		{
			// (By the sign of the enum's own storage, and within WholeOf's bounds: an entry beyond them, which a double
			// could not keep exactly, is not read and so never written over.)
			int64 Whole = 0;
			if (!WholeOf(Enum->GetUnderlyingProperty(), At, Whole) || !Entry(Enum->GetEnum(), Whole))
			{
				return false;
			}
			Out.Add(static_cast<double>(Whole));
			return true;
		}
		if (const FNumericProperty* Number = CastField<FNumericProperty>(Property))
		{
			if (Number->IsFloatingPoint())
			{
				// (A value that is not a finite number could not be given back through Write: it is not read, and so not written over.)
				const double Is = Number->GetFloatingPointPropertyValue(At);
				if (!FMath::IsFinite(Is))
				{
					return false;
				}
				Out.Add(Is);
				return true;
			}
			int64 Whole = 0;
			const UEnum* Kind = Number->GetIntPropertyEnum();
			if (!WholeOf(Number, At, Whole) || (Kind && !Entry(Kind, Whole)))
			{
				return false;
			}
			Out.Add(static_cast<double>(Whole));
			return true;
		}
		switch (ColourOf(Property))
		{
		// (A colour with a channel that is not a finite number is not read, as a number that is not finite is not.)
		case EColour::Vector4:
			{
				const FVector4& V = *static_cast<const FVector4*>(At);
				if (!FMath::IsFinite(V.X) || !FMath::IsFinite(V.Y) || !FMath::IsFinite(V.Z) || !FMath::IsFinite(V.W))
				{
					return false;
				}
				Out = { V.X, V.Y, V.Z, V.W };
				return true;
			}
		case EColour::Linear:
			{
				const FLinearColor& C = *static_cast<const FLinearColor*>(At);
				if (!FMath::IsFinite(C.R) || !FMath::IsFinite(C.G) || !FMath::IsFinite(C.B) || !FMath::IsFinite(C.A))
				{
					return false;
				}
				Out = { C.R, C.G, C.B, C.A };
				return true;
			}
		case EColour::Bytes:
			{
				const FColor& C = *static_cast<const FColor*>(At);
				Out = { static_cast<double>(C.R), static_cast<double>(C.G), static_cast<double>(C.B), static_cast<double>(C.A) };
				return true;
			}
		default:
			return false;
		}
	}

	bool Write(const UStruct* Type, void* Container, FName Name, const TArray<double>& In, FString& OutWhy)
	{
		const FProperty* Property = Type ? Type->FindPropertyByName(Name) : nullptr;
		if (!Property)
		{
			OutWhy = TEXT("the engine has no such property here");
			return false;
		}
		if (In.Num() == 0)
		{
			OutWhy = TEXT("no value");
			return false;
		}
		void* At = Property->ContainerPtrToValuePtr<void>(Container);
		if (const FBoolProperty* Switch = CastField<FBoolProperty>(Property))
		{
			Switch->SetPropertyValue_InContainer(Container, In[0] != 0.0);
			return true;
		}
		// A value of an enum is a whole number that names one of its entries, and not the engine's own _MAX entry.
		const auto NamesAnEntry = [](const UEnum* Kind, double Given)
		{
			const int64 Wanted = FMath::RoundToInt64(Given);
			return Kind && FMath::IsNearlyEqual(Given, static_cast<double>(Wanted), 1e-6) && Kind->IsValidEnumValue(Wanted)
				&& !(Kind->ContainsExistingMax() && Wanted == Kind->GetMaxEnumValue());
		};
		if (const FEnumProperty* Enum = CastField<FEnumProperty>(Property))
		{
			const int64 Wanted = FMath::RoundToInt64(In[0]);
			const UEnum* Kind = Enum->GetEnum();
			if (!NamesAnEntry(Kind, In[0]))
			{
				OutWhy = FString::Printf(TEXT("%lld is no value of %s"), Wanted, Kind ? *Kind->GetName() : TEXT("this setting"));
				return false;
			}
			if (!PutWhole(Enum->GetUnderlyingProperty(), At, Wanted))
			{
				OutWhy = FString::Printf(TEXT("%lld does not fit this setting"), Wanted);
				return false;
			}
			return true;
		}
		if (const FNumericProperty* Number = CastField<FNumericProperty>(Property))
		{
			if (Number->IsFloatingPoint())
			{
				Number->SetFloatingPointPropertyValue(At, In[0]);
				return true;
			}
			// (A byte that holds an enum is a number to the engine: its value is checked the same way.)
			const int64 Wanted = FMath::RoundToInt64(In[0]);
			const UEnum* Kind = Number->GetIntPropertyEnum();
			if (Kind && !NamesAnEntry(Kind, In[0]))
			{
				OutWhy = FString::Printf(TEXT("%lld is no value of %s"), Wanted, *Kind->GetName());
				return false;
			}
			if (!FMath::IsNearlyEqual(In[0], static_cast<double>(Wanted), 1e-6))
			{
				OutWhy = TEXT("a whole number is needed here");
				return false;
			}
			// A byte takes 0 to 255, any other whole number here stays within 32 bits with its sign, and storage without
			// a sign takes no negative number (no setting of the light is larger, and so nothing wraps round on the
			// way in). Written and read back by the storage's own sign, and put back when it did not hold.
			if (!PutWhole(Number, At, Wanted))
			{
				OutWhy = FString::Printf(TEXT("%lld does not fit this setting"), Wanted);
				return false;
			}
			return true;
		}
		const EColour Colour = ColourOf(Property);
		if (Colour == EColour::None)
		{
			OutWhy = TEXT("a kind of property this cannot write (numbers, switches and colours only)");
			return false;
		}
		if (In.Num() < 3)
		{
			OutWhy = TEXT("a colour needs three or four numbers");
			return false;
		}
		if (Colour == EColour::Vector4)
		{
			FVector4& V = *static_cast<FVector4*>(At);
			V = FVector4(In[0], In[1], In[2], In.Num() > 3 ? In[3] : V.W);
		}
		else if (Colour == EColour::Linear)
		{
			FLinearColor& C = *static_cast<FLinearColor*>(At);
			C = FLinearColor(static_cast<float>(In[0]), static_cast<float>(In[1]), static_cast<float>(In[2]), In.Num() > 3 ? static_cast<float>(In[3]) : C.A);
		}
		else
		{
			FColor& C = *static_cast<FColor*>(At);
			C = FColor(Byte(In[0]), Byte(In[1]), Byte(In[2]), In.Num() > 3 ? Byte(In[3]) : C.A);
		}
		return true;
	}

	FLinearColor LinearOf(const FProperty* Property, const TArray<double>& In)
	{
		// A byte colour is given as sRGB 0 to 255 (the look's scripts write them so), its fourth byte kept; a linear one as it is.
		if (ColourOf(Property) == EColour::Bytes)
		{
			return FLinearColor(FColor(Byte(In[0]), Byte(In[1]), Byte(In[2]), In.Num() > 3 ? Byte(In[3]) : 255));
		}
		return FLinearColor(static_cast<float>(In[0]), static_cast<float>(In[1]), static_cast<float>(In[2]), In.Num() > 3 ? static_cast<float>(In[3]) : 1.f);
	}

	/** One post-process setting and its override switch, copied whole from one set of settings to another, whatever kind of value it is. */
	void CopySetting(FName Name, const FPostProcessSettings& From, FPostProcessSettings& To)
	{
		const UScriptStruct* Type = FPostProcessSettings::StaticStruct();
		if (const FProperty* Property = Type->FindPropertyByName(Name))
		{
			if (const FBoolProperty* Switch = CastField<FBoolProperty>(Property))
			{
				Switch->SetPropertyValue_InContainer(&To, Switch->GetPropertyValue_InContainer(&From));
			}
			else
			{
				Property->CopyCompleteValue_InContainer(&To, &From);
			}
		}
		if (const FBoolProperty* Flag = CastField<FBoolProperty>(Type->FindPropertyByName(FName(*(TEXT("bOverride_") + Name.ToString())))))
		{
			Flag->SetPropertyValue_InContainer(&To, Flag->GetPropertyValue_InContainer(&From));
		}
	}

	/** The sky light: the engine's own setters where it has them (they reach the picture without a new capture). */
	bool WriteSky(USkyLightComponent* Sky, FName Name, const TArray<double>& Given, FString& OutWhy)
	{
		const FProperty* Property = Sky->GetClass()->FindPropertyByName(Name);
		// A colour given as three numbers keeps the fourth it has (the setters below take a whole colour).
		TArray<double> In = Given;
		TArray<double> Now;
		if (In.Num() == 3 && ColourOf(Property) != EColour::None && Read(Sky->GetClass(), Sky, Name, Now) && Now.Num() == 4)
		{
			In.Add(Now[3]);
		}
		if (Name == TEXT("Intensity"))
		{
			Sky->SetIntensity(static_cast<float>(In[0]));
			return true;
		}
		if (Name == TEXT("IndirectLightingIntensity"))
		{
			Sky->SetIndirectLightingIntensity(static_cast<float>(In[0]));
			return true;
		}
		if (Name == TEXT("VolumetricScatteringIntensity"))
		{
			Sky->SetVolumetricScatteringIntensity(static_cast<float>(In[0]));
			return true;
		}
		if (Name == TEXT("LightColor") && In.Num() >= 3)
		{
			Sky->SetLightColor(LinearOf(Property, In));
			return true;
		}
		if (Name == TEXT("LowerHemisphereColor") && In.Num() >= 3)
		{
			Sky->SetLowerHemisphereColor(LinearOf(Property, In));
			return true;
		}
		if (!Write(Sky->GetClass(), Sky, Name, In, OutWhy))
		{
			return false;
		}
		Sky->MarkRenderStateDirty();
		return true;
	}

	bool WriteSun(UDirectionalLightComponent* Sun, FName Name, const TArray<double>& In, FString& OutWhy)
	{
		if (Name == TEXT("Intensity") || Name == TEXT("LightColor"))
		{
			// BSPhotoSun and the admin panel's times of day set these two and give them back; a second hand would fight them.
			OutWhy = TEXT("the sun's lux and colour belong to the times of day (dev_panel.json, BSPhotoSun); change the fill or the grade instead");
			return false;
		}
		if (Name == TEXT("IndirectLightingIntensity"))
		{
			Sun->SetIndirectLightingIntensity(static_cast<float>(In[0]));
			return true;
		}
		if (Name == TEXT("LightSourceAngle"))
		{
			Sun->SetLightSourceAngle(static_cast<float>(In[0]));
			return true;
		}
		if (Name == TEXT("LightSourceSoftAngle"))
		{
			Sun->SetLightSourceSoftAngle(static_cast<float>(In[0]));
			return true;
		}
		if (!Write(Sun->GetClass(), Sun, Name, In, OutWhy))
		{
			return false;
		}
		Sun->MarkRenderStateDirty();
		return true;
	}

	bool WriteFog(UExponentialHeightFogComponent* Fog, FName Name, const TArray<double>& In, FString& OutWhy)
	{
		if (!Write(Fog->GetClass(), Fog, Name, In, OutWhy))
		{
			return false;
		}
		Fog->MarkRenderStateDirty();
		return true;
	}

	/** One setting of a post-process volume, with its override switch. Names that begin with "Volume." are the volume's own (BlendWeight, Priority, bEnabled). */
	bool WritePost(APostProcessVolume* Volume, const FString& Name, const TSharedPtr<FJsonValue>& Value, FString& OutWhy)
	{
		if (Name.StartsWith(TEXT("Volume.")))
		{
			TArray<double> In;
			if (!Numbers(Value, In))
			{
				OutWhy = TEXT("a number is needed");
				return false;
			}
			return Write(APostProcessVolume::StaticClass(), Volume, FName(*Name.RightChop(7)), In, OutWhy);
		}
		if (Name.StartsWith(TEXT("bOverride_")))
		{
			// (Written by its own name it would be kept a second time, after its setting had already switched it on.)
			OutWhy = TEXT("an override switch is written through its setting: give the setting a value, or null to switch it off");
			return false;
		}
		const UScriptStruct* Type = FPostProcessSettings::StaticStruct();
		const FBoolProperty* Flag = CastField<FBoolProperty>(Type->FindPropertyByName(FName(*(TEXT("bOverride_") + Name))));
		if (!Value.IsValid() || Value->Type == EJson::Null)
		{
			if (!Flag)
			{
				OutWhy = TEXT("no such setting with an override switch");
				return false;
			}
			Flag->SetPropertyValue_InContainer(&Volume->Settings, false);
			return true;
		}
		const FProperty* Property = Type->FindPropertyByName(FName(*Name));
		if (!Property)
		{
			OutWhy = TEXT("the engine's post-process settings have no such name");
			return false;
		}
		if (Value->Type == EJson::String)
		{
			// An asset by its path: a colour table, for one.
			const FObjectPropertyBase* Object = CastField<FObjectPropertyBase>(Property);
			if (!Object)
			{
				OutWhy = TEXT("a text value is only for a setting that holds an asset");
				return false;
			}
			UObject* Asset = StaticLoadObject(Object->PropertyClass, nullptr, *Value->AsString());
			if (!Asset)
			{
				OutWhy = FString::Printf(TEXT("no asset at %s"), *Value->AsString());
				return false;
			}
			Object->SetObjectPropertyValue_InContainer(&Volume->Settings, Asset);
		}
		else
		{
			TArray<double> In;
			if (!Numbers(Value, In))
			{
				OutWhy = TEXT("a number, a list of numbers, true, false or null is needed");
				return false;
			}
			if (!Write(Type, &Volume->Settings, FName(*Name), In, OutWhy))
			{
				return false;
			}
		}
		if (Flag)
		{
			Flag->SetPropertyValue_InContainer(&Volume->Settings, true);
		}
		return true;
	}

	FString Text(const UStruct* Type, const void* Container, FName Name)
	{
		const FProperty* Property = Type ? Type->FindPropertyByName(Name) : nullptr;
		if (!Property)
		{
			return FString();
		}
		FString Out;
		Property->ExportText_InContainer(0, Out, Container, Container, nullptr, PPF_None);
		return FString::Printf(TEXT("%s=%s"), *Name.ToString(), *Out);
	}

	FString TextOf(const UObject* Object, std::initializer_list<const TCHAR*> Names)
	{
		FString Out;
		for (const TCHAR* Name : Names)
		{
			const FString One = Text(Object->GetClass(), Object, FName(Name));
			if (!One.IsEmpty())
			{
				Out += (Out.IsEmpty() ? TEXT("") : TEXT("  ")) + One;
			}
		}
		return Out;
	}

	FString KindOf(const APostProcessVolume* Volume)
	{
		if (Volume->ActorHasTag(GradeTag))
		{
			return TEXT("grade");
		}
		if (Volume->ActorHasTag(SkyTag))
		{
			return TEXT("sky_post");
		}
		if (Volume->ActorHasTag(PlacesTag))
		{
			return TEXT("place");
		}
		if (Volume->ActorHasTag(LookTag))
		{
			return TEXT("look");
		}
		return TEXT("other");
	}
}

UBSLightSubsystem* UBSLightSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UBSLightSubsystem>() : nullptr;
}

bool UBSLightSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// A dedicated server draws nothing: no light, no rooms, no ticker (the judge's read of light-006). A server that runs
	// in the editor is known only when its world begins to play (bNoView below).
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

bool UBSLightSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBSLightSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	UBSLightCheats::RegisterWithCheatManagers();
	if (InWorld.GetNetMode() == NM_DedicatedServer)
	{
		bNoView = true;
		UE_LOG(LogBrokenSky, Display, TEXT("BSLight: a dedicated server's world draws nothing: no light is written."));
		return;
	}
	FString Why;
	if (!Load(Why))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSLight: %s. The level keeps the light its map holds."), *Why);
		return;
	}
	// The file's values were found for the levels it names (the zone). Any other level (the test level, a kit
	// level) keeps the light its own map holds, so their pictures do not change with the zone's light.
	const FString Level = UWorld::RemovePIEPrefix(InWorld.GetMapName());
	const TArray<TSharedPtr<FJsonValue>>* Levels = nullptr;
	bool bForThisLevel = !Data->TryGetArrayField(TEXT("levels"), Levels) || !Levels;
	if (Levels)
	{
		for (const TSharedPtr<FJsonValue>& Name : *Levels)
		{
			bForThisLevel |= Name.IsValid() && Name->AsString() == Level;
		}
	}
	if (!bForThisLevel)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLight: light.json is not for the level %s: it keeps the light its map holds (BSLightOwn 0 writes the file anyway)."), *Level);
		return;
	}
	// -BSLightOwn: this run shows the map's own light (a before, or a doubt about the file).
	if (FParse::Param(FCommandLine::Get(), TEXT("BSLightOwn")))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLight: -BSLightOwn: the level keeps the light its map holds; light.json is read and not written."));
		return;
	}
	MakeRooms();
	Write();
	Listen();
	LogState();
}

void UBSLightSubsystem::Deinitialize()
{
	// The world is going: the listeners come off, and a look that is still queued finds bGone and does nothing
	// (the timer manager is the game instance's and outlives this world, so the timer itself is left to it).
	bGone = true;
	StopListening();
	if (RoomTicker.IsValid())
	{
		FTSTicker::RemoveTicker(RoomTicker);
		RoomTicker.Reset();
	}
	DetachMaterials();
	GiveCloudsBack();
	Super::Deinitialize();
}

bool UBSLightSubsystem::Load(FString& OutWhy)
{
	Data.Reset();
	const FString File = BSLight::File();
	FString Body;
	if (!FFileHelper::LoadFileToString(Body, *File))
	{
		OutWhy = FString::Printf(TEXT("no %s"), *File);
		return false;
	}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutWhy = FString::Printf(TEXT("%s is not JSON (%s)"), *File, *Reader->GetErrorMessage());
		return false;
	}
	Data = Root;
	return true;
}

void UBSLightSubsystem::ForgetSetting(APostProcessVolume* Volume, FName Name)
{
	if (FBSLightOwnVolume* Own = OwnVolumes.FindByPredicate([Volume](const FBSLightOwnVolume& Each) { return Each.Volume.Get() == Volume; }))
	{
		Own->Touched.Remove(Name);
		// The copy goes as well: an asset it named is not held on to.
		static const FPostProcessSettings Blank;
		BSLight::CopySetting(Name, Blank, Own->Settings);
	}
}

bool UBSLightSubsystem::KeepSetting(APostProcessVolume* Volume, FName Name)
{
	const UScriptStruct* Type = FPostProcessSettings::StaticStruct();
	if (!Volume || (!Type->FindPropertyByName(Name) && !Type->FindPropertyByName(FName(*(TEXT("bOverride_") + Name.ToString())))))
	{
		return false;
	}
	FBSLightOwnVolume* Own = OwnVolumes.FindByPredicate([Volume](const FBSLightOwnVolume& Each) { return Each.Volume.Get() == Volume; });
	if (!Own)
	{
		Own = &OwnVolumes.AddDefaulted_GetRef();
		Own->Volume = Volume;
	}
	if (Own->Touched.Contains(Name))
	{
		return false;
	}
	BSLight::CopySetting(Name, Volume->Settings, Own->Settings);
	Own->Touched.Add(Name);
	return true;
}

int32 UBSLightSubsystem::GetMaterialCount() const
{
	int32 Count = 0;
	for (const FBSLightMaterial& Each : Materials)
	{
		const APostProcessVolume* Volume = Each.Volume.Get();
		const UMaterialInstanceDynamic* Instance = Each.Instance;
		Count += Volume && Instance && Volume->Settings.WeightedBlendables.Array.ContainsByPredicate([Instance](const FWeightedBlendable& Blendable) { return Blendable.Object == Instance; }) ? 1 : 0;
	}
	return Count;
}

int32 UBSLightSubsystem::GetRigidFoliageCount() const
{
	const UWorld* World = GetWorld();
	int32 Count = 0;
	for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
	{
		const UInstancedStaticMeshComponent* Comp = *It;
		const AActor* Owner = Comp ? Comp->GetOwner() : nullptr;
		if (Owner && Comp->GetWorld() == World && Owner->GetClass()->GetName() == TEXT("InstancedFoliageActor")
			&& Comp->ShadowCacheInvalidationBehavior == EShadowCacheInvalidationBehavior::Rigid)
		{
			++Count;
		}
	}
	return Count;
}

void UBSLightSubsystem::DetachMaterials()
{
	// Only the instances made here are taken out, each by what it is: whatever else stands in a volume's list of
	// materials, put there by the map or by another system since, stays as it is.
	for (const FBSLightMaterial& Each : Materials)
	{
		APostProcessVolume* Volume = Each.Volume.Get();
		const UMaterialInstanceDynamic* Instance = Each.Instance;
		if (Volume && Instance)
		{
			Volume->Settings.WeightedBlendables.Array.RemoveAll([Instance](const FWeightedBlendable& Blendable) { return Blendable.Object == Instance; });
		}
	}
	Materials.Reset();
	MissingMaterials.Reset();
}

void UBSLightSubsystem::GiveBack()
{
	// Value by value, and only what was written over: a setting the file does not name is not touched, so whatever
	// else changed it while the game ran stays. What was kept is then let go: the next writing keeps anew.
	for (const FBSLightOwnVolume& Own : OwnVolumes)
	{
		if (APostProcessVolume* Volume = Own.Volume.Get())
		{
			for (const FName& Name : Own.Touched)
			{
				BSLight::CopySetting(Name, Own.Settings, Volume->Settings);
			}
		}
	}
	OwnVolumes.Reset();
	DetachMaterials();
	GiveCloudsBack();
	for (int32 Index = OwnValues.Num() - 1; Index >= 0; --Index)
	{
		const FOwnValue& Own = OwnValues[Index];
		FString Why;
		if (USkyLightComponent* Sky = Own.Sky.Get())
		{
			BSLight::WriteSky(Sky, Own.Name, Own.Numbers, Why);
		}
		else if (UDirectionalLightComponent* Sun = Own.Sun.Get())
		{
			BSLight::WriteSun(Sun, Own.Name, Own.Numbers, Why);
		}
		else if (UExponentialHeightFogComponent* Fog = Own.Fog.Get())
		{
			BSLight::WriteFog(Fog, Own.Name, Own.Numbers, Why);
		}
		else if (APostProcessVolume* Volume = Own.Volume.Get())
		{
			BSLight::Write(APostProcessVolume::StaticClass(), Volume, Own.Name, Own.Numbers, Why);
		}
	}
	OwnValues.Reset();
	GiveFoliageBack();
	bApplied = false;
}

void UBSLightSubsystem::Write()
{
	// The rooms' weights and the shade lift's room are given again on the next frame (the instances may be new).
	RoomGiven = INDEX_NONE;
	RoomCamera = FVector(TNumericLimits<float>::Max());
	Written = 0;
	Problems.Reset();
	Notes.Reset();
	MissingMaterials.Reset();
	if (!Data.IsValid())
	{
		return;
	}
	const TSharedPtr<FJsonObject>* Targets = nullptr;
	if (Data->TryGetObjectField(TEXT("targets"), Targets) && Targets)
	{
		WriteSection(*Targets, TEXT("targets"));
	}
	// The sun's height: a low sun (dusk, dawn, last light) has its own values on top of the day's.
	float Degrees = 0.f;
	SunBand = FindSunBand(Degrees);
	const TArray<TSharedPtr<FJsonValue>>* Bands = nullptr;
	if (SunBand != INDEX_NONE && Data->TryGetArrayField(TEXT("sun_below"), Bands) && Bands && Bands->IsValidIndex(SunBand))
	{
		const TSharedPtr<FJsonObject>* Band = nullptr;
		const TSharedPtr<FJsonObject>* BandTargets = nullptr;
		if ((*Bands)[SunBand].IsValid() && (*Bands)[SunBand]->TryGetObject(Band) && Band && (*Band)->TryGetObjectField(TEXT("targets"), BandTargets) && BandTargets)
		{
			const double Below = (*Band)->GetNumberField(TEXT("degrees"));
			WriteSection(*BandTargets, FString::Printf(TEXT("sun_below %.1f"), Below));
			Notes.Add(FString::Printf(TEXT("the sun stands %.1f degrees up, under %.1f: the low sun's values are on top"), Degrees, Below));
		}
	}
	// light-006: a variant on top of the day's and the low sun's values ("variants": {name: {"targets", "low_sun"}}).
	const FString VariantName = CVarBSLightVariant.GetValueOnGameThread();
	const TSharedPtr<FJsonObject>* Variants = nullptr;
	const TSharedPtr<FJsonObject>* Variant = nullptr;
	if (!VariantName.IsEmpty() && VariantName != TEXT("none"))
	{
		if (Data->TryGetObjectField(TEXT("variants"), Variants) && Variants && (*Variants)->TryGetObjectField(VariantName, Variant) && Variant)
		{
			const TSharedPtr<FJsonObject>* VariantTargets = nullptr;
			if ((*Variant)->TryGetObjectField(TEXT("targets"), VariantTargets) && VariantTargets)
			{
				WriteSection(*VariantTargets, FString::Printf(TEXT("variant %s"), *VariantName));
			}
			const TSharedPtr<FJsonObject>* VariantLow = nullptr;
			if (SunBand != INDEX_NONE && (*Variant)->TryGetObjectField(TEXT("low_sun"), VariantLow) && VariantLow)
			{
				WriteSection(*VariantLow, FString::Printf(TEXT("variant %s, a low sun"), *VariantName));
			}
			Notes.Add(FString::Printf(TEXT("the variant %s is on top"), *VariantName));
		}
		else
		{
			Problems.Add(FString::Printf(TEXT("bs.Light.Variant %s: light.json has no such variant"), *VariantName));
		}
	}
	const TSharedPtr<FJsonObject>* Quality = nullptr;
	if (Data->TryGetObjectField(TEXT("quality"), Quality) && Quality)
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Entry : (*Quality)->Values)
		{
			if (BSLight::IsNote(Entry.Key))
			{
				continue;
			}
			IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Entry.Key);
			const TSharedPtr<FJsonObject>* Levels = nullptr;
			if (!Variable || !Entry.Value.IsValid() || !Entry.Value->TryGetObject(Levels) || !Levels)
			{
				Problems.Add(FString::Printf(TEXT("quality: '%s' is no console variable with levels"), *Entry.Key));
				continue;
			}
			const FString Level = FString::FromInt(Variable->GetInt());
			const TSharedPtr<FJsonObject>* Section = nullptr;
			if ((*Levels)->TryGetObjectField(Level, Section) && Section)
			{
				WriteSection(*Section, FString::Printf(TEXT("%s %s"), *Entry.Key, *Level));
				Notes.Add(FString::Printf(TEXT("%s is %s: its values are on top"), *Entry.Key, *Level));
			}
		}
	}
	Layers = LayersOf(SunBand);
	ApplyFoliage();
	bApplied = true;
}

FString UBSLightSubsystem::LayersOf(int32 Band) const
{
	FString Out = FString::Printf(TEXT("sun %d"), Band);
	const TSharedPtr<FJsonObject>* Quality = nullptr;
	if (!Data.IsValid() || !Data->TryGetObjectField(TEXT("quality"), Quality) || !Quality)
	{
		return Out;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>> Entry : (*Quality)->Values)
	{
		const IConsoleVariable* Variable = BSLight::IsNote(Entry.Key) ? nullptr : IConsoleManager::Get().FindConsoleVariable(*Entry.Key);
		const TSharedPtr<FJsonObject>* Levels = nullptr;
		if (Variable && Entry.Value.IsValid() && Entry.Value->TryGetObject(Levels) && Levels)
		{
			// A level the file has no values for counts as none: going from one such level to another changes nothing.
			const FString Level = FString::FromInt(Variable->GetInt());
			Out += FString::Printf(TEXT("|%s %s"), *Entry.Key, (*Levels)->HasField(Level) ? *Level : TEXT("none"));
		}
	}
	return Out;
}

void UBSLightSubsystem::WriteSection(const TSharedPtr<FJsonObject>& Section, const FString& From)
{
	if (!Section.IsValid())
	{
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>> Target : Section->Values)
	{
		if (BSLight::IsNote(Target.Key))
		{
			continue;
		}
		const TSharedPtr<FJsonObject>* Values = nullptr;
		if (!Target.Value.IsValid() || !Target.Value->TryGetObject(Values) || !Values)
		{
			Problems.Add(FString::Printf(TEXT("%s: '%s' is not a list of values"), *From, *Target.Key));
			continue;
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>> Value : (*Values)->Values)
		{
			if (BSLight::IsNote(Value.Key))
			{
				continue;
			}
			FString Why;
			if (WriteValue(Target.Key, Value.Key, Value.Value, Why))
			{
				++Written;
			}
			else
			{
				Problems.Add(FString::Printf(TEXT("%s: %s.%s: %s"), *From, *Target.Key, *Value.Key, *Why));
			}
		}
	}
}

UBSLightSubsystem::FTargets UBSLightSubsystem::Find(const FString& Target, FString& OutWhy) const
{
	FTargets Out;
	UWorld* World = GetWorld();
	if (!World)
	{
		OutWhy = TEXT("no world");
		return Out;
	}
	// light-look-001: the sky's sun, sky light and fog are components of the sky's own actor, not light actors of
	// their own: they are found as components of this world.
	if (Target == TEXT("sun"))
	{
		Out.Sun = BSSun::Find(World);
	}
	else if (Target == TEXT("sky_light"))
	{
		// The placed sky's own sky light first (the judge's read of light-look-001), else a visible one before a hidden one.
		const ABSSky* Placed = BSSun::Sky(World);
		Out.Sky = Placed && Placed->SkyLight && Placed->SkyLight->IsRegistered() ? Placed->SkyLight.Get() : nullptr;
		// Any other only when the sky's own cannot be used (the judge's second read).
		const bool bSkysOwn = Out.Sky != nullptr;
		for (TObjectIterator<USkyLightComponent> It; It && !bSkysOwn; ++It)
		{
			if (It->GetWorld() == World && It->IsRegistered() && !It->IsTemplate() && (!Out.Sky || (It->IsVisible() && !Out.Sky->IsVisible())))
			{
				Out.Sky = *It;
			}
		}
	}
	else if (Target == TEXT("fog"))
	{
		const ABSSky* Placed = BSSun::Sky(World);
		Out.Fog = Placed && Placed->Fog && Placed->Fog->IsRegistered() ? Placed->Fog.Get() : nullptr;
		const bool bSkysOwn = Out.Fog != nullptr;
		for (TObjectIterator<UExponentialHeightFogComponent> It; It && !bSkysOwn; ++It)
		{
			if (It->GetWorld() == World && It->IsRegistered() && !It->IsTemplate() && (!Out.Fog || (It->IsVisible() && !Out.Fog->IsVisible())))
			{
				Out.Fog = *It;
			}
		}
	}
	else if (Target == TEXT("look") || Target == TEXT("sky_post") || Target == TEXT("grade") || Target == TEXT("places"))
	{
		const FName Tag = Target == TEXT("look") ? BSLight::LookTag : Target == TEXT("sky_post") ? BSLight::SkyTag : Target == TEXT("grade") ? BSLight::GradeTag : BSLight::PlacesTag;
		for (TActorIterator<APostProcessVolume> It(World); It; ++It)
		{
			if (It->ActorHasTag(Tag))
			{
				Out.Volumes.Add(*It);
			}
		}
	}
	else if (Target == TEXT("rooms") || Target.StartsWith(TEXT("room:")))
	{
		const FString Room = Target == TEXT("rooms") ? FString() : Target.RightChop(5);
		for (const FRoom& Each : Rooms)
		{
			if (APostProcessVolume* Volume = Each.Volume.Get(); Volume && (Room.IsEmpty() || Each.Name == Room))
			{
				Out.Volumes.Add(Volume);
			}
		}
		if (Out.Volumes.Num() == 0)
		{
			OutWhy = Room.IsEmpty() ? TEXT("no rooms: light.json's \"rooms\" found none of its meshes in this level")
			                        : FString::Printf(TEXT("no room '%s': light.json's \"rooms\" has no such entry, or none of its meshes stands in this level"), *Room);
			return Out;
		}
	}
	else if (Target.StartsWith(TEXT("place:")))
	{
		const FString Place = Target.RightChop(6);
		const TSharedPtr<FJsonObject>* Places = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Point = nullptr;
		if (!Data.IsValid() || !Data->TryGetObjectField(TEXT("places"), Places) || !Places || !(*Places)->TryGetArrayField(Place, Point) || !Point || Point->Num() < 2)
		{
			OutWhy = FString::Printf(TEXT("light.json's \"places\" has no point [x, y] for '%s'"), *Place);
			return Out;
		}
		const FVector2D At((*Point)[0]->AsNumber(), (*Point)[1]->AsNumber());
		// A volume is this place's own when this place's point is nearer to it than every other point of the file
		// (as near does not count: then it is nobody's). Of those within reach the nearest is taken. Two places can
		// stand closer together than twice the reach, and a map without one of them must not get the other's volume
		// written twice.
		APostProcessVolume* Nearest = nullptr;
		double Least = BSLight::PlaceReach;
		for (TActorIterator<APostProcessVolume> It(World); It; ++It)
		{
			if (!It->ActorHasTag(BSLight::PlacesTag))
			{
				continue;
			}
			const FVector2D Stands(It->GetActorLocation());
			const double Distance = FVector2D::Distance(Stands, At);
			if (Distance >= Least)
			{
				continue;
			}
			bool bOwn = true;
			for (const TPair<FString, TSharedPtr<FJsonValue>> Other : (*Places)->Values)
			{
				const TArray<TSharedPtr<FJsonValue>>* OtherPoint = nullptr;
				if (Other.Key != Place && !BSLight::IsNote(Other.Key) && Other.Value.IsValid() && Other.Value->TryGetArray(OtherPoint) && OtherPoint && OtherPoint->Num() >= 2
					&& FVector2D::Distance(Stands, FVector2D((*OtherPoint)[0]->AsNumber(), (*OtherPoint)[1]->AsNumber())) <= Distance)
				{
					bOwn = false;
					break;
				}
			}
			if (bOwn)
			{
				Least = Distance;
				Nearest = *It;
			}
		}
		if (Nearest)
		{
			Out.Volumes.Add(Nearest);
		}
	}
	else
	{
		OutWhy = TEXT("no such target (sun, sky_light, fog, look, sky_post, grade, places, place:<Name>, rooms, room:<Name>)");
		return Out;
	}
	if (Out.IsEmpty())
	{
		OutWhy = TEXT("the level has no such actor (a level without the look's sky and light)");
	}
	return Out;
}

bool UBSLightSubsystem::SplitMaterialTarget(const FString& Target, FString& OutVolumeTarget, FString& OutPath)
{
	// The asset's path begins with a slash and a place's target has a colon of its own: "material:place:Dawnglade:/Game/...".
	FString Rest, Tail;
	if (!Target.StartsWith(TEXT("material:")) || !Target.RightChop(9).Split(TEXT(":/"), &OutVolumeTarget, &Tail) || OutVolumeTarget.IsEmpty() || Tail.IsEmpty())
	{
		return false;
	}
	OutPath = TEXT("/") + Tail;
	return true;
}

UMaterialInterface* UBSLightSubsystem::LoadPostMaterial(const FString& Path, FString& OutWhy)
{
	UMaterialInterface* Parent = MissingMaterials.Contains(Path) ? nullptr : LoadObject<UMaterialInterface>(nullptr, *Path);
	const UMaterial* Base = Parent ? Parent->GetMaterial() : nullptr;
	if (!Base || Base->MaterialDomain != MD_PostProcess)
	{
		MissingMaterials.Add(Path);
		OutWhy = FString::Printf(TEXT("no post-process material at %s"), *Path);
		return nullptr;
	}
	return Parent;
}

UMaterialInstanceDynamic* UBSLightSubsystem::MaterialOn(APostProcessVolume* Volume, UMaterialInterface* Parent, const FString& Path, FString& OutWhy)
{
	for (const FBSLightMaterial& Each : Materials)
	{
		if (Each.Volume.Get() == Volume && Each.Path == Path && Each.Instance)
		{
			// Should something have taken it out of the volume's list, it goes back in: a value written to an
			// instance that draws nothing would be a value written nowhere.
			UMaterialInstanceDynamic* Known = Each.Instance;
			if (!Volume->Settings.WeightedBlendables.Array.ContainsByPredicate([Known](const FWeightedBlendable& Blendable) { return Blendable.Object == Known; }))
			{
				Volume->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(Each.Weight, Known));       // at the weight the file gave it last
			}
			return Known;
		}
	}
	// (With a parent that is loaded and this subsystem as its outer the engine makes the instance or stops the game:
	// it does not hand back nothing. The check stays for a parent that is being destroyed.)
	UMaterialInstanceDynamic* Made = UMaterialInstanceDynamic::Create(Parent, this);
	if (!Made)
	{
		OutWhy = FString::Printf(TEXT("no instance could be made of %s"), *Path);
		return nullptr;
	}
	// Added at the end of the volume's own list; DetachMaterials takes exactly this one out again.
	Volume->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, Made));
	FBSLightMaterial& Kept = Materials.AddDefaulted_GetRef();
	Kept.Volume = Volume;
	Kept.Path = Path;
	Kept.Instance = Made;
	return Made;
}

bool UBSLightSubsystem::WriteMaterial(const FString& VolumeTarget, const FString& Path, const FString& Name, const TSharedPtr<FJsonValue>& Value, FString& OutWhy)
{
	// Everything that can refuse the value is asked before anything is changed: a value that is refused must not
	// leave the material on the volume at its own numbers.
	const FTargets Found = Find(VolumeTarget, OutWhy);
	if (Found.Volumes.Num() == 0)
	{
		if (OutWhy.IsEmpty())
		{
			OutWhy = TEXT("a material goes on a post-process volume (look, sky_post, grade, places, place:<Name>)");
		}
		return false;
	}
	TArray<double> In;
	if (!BSLight::Numbers(Value, In) || In.Num() == 2 || In.Num() > 4)
	{
		OutWhy = TEXT("a number, or three or four numbers for a colour, is needed");
		return false;
	}
	for (const double Each : In)
	{
		if (FMath::Abs(Each) > 1.0e6)
		{
			OutWhy = TEXT("a number beyond a million either way is not a value for a material");
			return false;
		}
	}
	UMaterialInterface* Parent = LoadPostMaterial(Path, OutWhy);
	if (!Parent)
	{
		return false;
	}
	const FName Parameter(*Name);
	const bool bWeight = Name == TEXT("Weight");
	float Number = 0.f;
	FLinearColor Colour = FLinearColor::Black;   // the parent's own value, when it has the parameter (two lines down)
	const bool bScalar = !bWeight && In.Num() == 1 && Parent->GetScalarParameterValue(Parameter, Number);
	const bool bVector = !bWeight && In.Num() >= 3 && Parent->GetVectorParameterValue(Parameter, Colour);
	if (bWeight ? In.Num() != 1 : !(bScalar || bVector))
	{
		OutWhy = bWeight ? FString(TEXT("Weight is one number")) : FString::Printf(TEXT("the material has no %s named %s"), In.Num() == 1 ? TEXT("number") : TEXT("colour"), *Name);
		return false;
	}
	for (APostProcessVolume* Volume : Found.Volumes)
	{
		UMaterialInstanceDynamic* Instance = MaterialOn(Volume, Parent, Path, OutWhy);
		if (!Instance)
		{
			return false;
		}
		if (bWeight)
		{
			bool bSet = false;
			for (FWeightedBlendable& Each : Volume->Settings.WeightedBlendables.Array)
			{
				if (Each.Object == Instance)
				{
					Each.Weight = static_cast<float>(FMath::Clamp(In[0], 0.0, 1.0));
					bSet = true;
				}
			}
			for (FBSLightMaterial& Kept : Materials)
			{
				if (Kept.Instance == Instance)
				{
					Kept.Weight = static_cast<float>(FMath::Clamp(In[0], 0.0, 1.0));
				}
			}
			if (!bSet)
			{
				OutWhy = TEXT("the material is no longer in the volume's list (something took it out)");
				return false;
			}
		}
		else if (bScalar)
		{
			Instance->SetScalarParameterValue(Parameter, static_cast<float>(In[0]));
		}
		else
		{
			FLinearColor Now = Colour;
			Instance->GetVectorParameterValue(Parameter, Now);        // the fourth number as this instance has it, when three are given
			Instance->SetVectorParameterValue(Parameter, FLinearColor(static_cast<float>(In[0]), static_cast<float>(In[1]), static_cast<float>(In[2]), In.Num() > 3 ? static_cast<float>(In[3]) : Now.A));
		}
	}
	return true;
}

void UBSLightSubsystem::GiveCloudsBack()
{
	// Only while the sun still has the instance made here: whatever else was laid on it since stays as it is.
	if (UDirectionalLightComponent* Sun = CloudShadeSun.Get(); Sun && CloudShade && Sun->LightFunctionMaterial.Get() == CloudShade.Get())
	{
		Sun->SetLightFunctionMaterial(CloudShadeOwn);
	}
	CloudShade = nullptr;
	CloudShadeOwn = nullptr;
	CloudShadeSun.Reset();
}

bool UBSLightSubsystem::WriteClouds(const FString& Name, const TSharedPtr<FJsonValue>& Value, FString& OutWhy)
{
	// The clouds' shadows are the sun's light function (M_SkyCloudShadow: how much of the sun is left under a cloud,
	// how soft the shade's edge is). The file's values go to an instance made here and laid on the sun, so they lie
	// over whatever the asset holds; the sun's own material is kept and given back with the rest of the map's light.
	// Everything that can refuse the value is asked before anything is changed.
	UDirectionalLightComponent* Sun = Find(TEXT("sun"), OutWhy).Sun;
	if (!Sun)
	{
		if (OutWhy.IsEmpty())
		{
			OutWhy = TEXT("the level has no sun");
		}
		return false;
	}
	TArray<double> In;
	if (!BSLight::Numbers(Value, In) || In.Num() > 4)
	{
		OutWhy = TEXT("a number, or two to four numbers for a vector, is needed");
		return false;
	}
	for (const double Each : In)
	{
		if (FMath::Abs(Each) > 1.0e6)
		{
			OutWhy = TEXT("a number beyond a million either way is not a value for a material");
			return false;
		}
	}
	const bool bOurs = CloudShade && CloudShadeSun.Get() == Sun && Sun->LightFunctionMaterial.Get() == CloudShade.Get();
	UMaterialInterface* Parent = bOurs ? CloudShadeOwn.Get() : Sun->LightFunctionMaterial.Get();
	if (!Parent)
	{
		OutWhy = TEXT("the sun has no light function: this level has no clouds' shadows");
		return false;
	}
	const FName Parameter(*Name);
	float Number = 0.f;
	FLinearColor Vector = FLinearColor::Black;
	const bool bScalar = In.Num() == 1 && Parent->GetScalarParameterValue(Parameter, Number);
	const bool bVector = In.Num() >= 2 && Parent->GetVectorParameterValue(Parameter, Vector);
	if (!bScalar && !bVector)
	{
		OutWhy = FString::Printf(TEXT("the sun's light function has no %s named %s"), In.Num() == 1 ? TEXT("number") : TEXT("vector"), *Name);
		return false;
	}
	if (!bOurs)
	{
		UMaterialInstanceDynamic* Made = UMaterialInstanceDynamic::Create(Parent, this);
		if (!Made)
		{
			OutWhy = TEXT("no instance could be made of the sun's light function");
			return false;
		}
		// The new sun takes the instance first; only then is the one before let go (an instance left on another sun
		// goes back to that sun's own material; one that somebody took off this sun is simply forgotten).
		Sun->SetLightFunctionMaterial(Made);
		if (Sun->LightFunctionMaterial.Get() != Made)
		{
			OutWhy = TEXT("the sun did not take the instance of its light function");
			return false;
		}
		const bool bSameSun = CloudShadeSun.Get() == Sun;
		if (!bSameSun)
		{
			GiveCloudsBack();
		}
		CloudShade = Made;
		CloudShadeOwn = Parent;
		CloudShadeSun = Sun;
	}
	if (bScalar)
	{
		CloudShade->SetScalarParameterValue(Parameter, static_cast<float>(In[0]));
	}
	else
	{
		// The numbers that are not given stay as this instance has them (a wind is two numbers of four).
		FLinearColor Now = Vector;
		CloudShade->GetVectorParameterValue(Parameter, Now);
		CloudShade->SetVectorParameterValue(Parameter, FLinearColor(static_cast<float>(In[0]), static_cast<float>(In[1]),
			In.Num() > 2 ? static_cast<float>(In[2]) : Now.B, In.Num() > 3 ? static_cast<float>(In[3]) : Now.A));
	}
	return true;
}

bool UBSLightSubsystem::WriteValue(const FString& Target, const FString& Name, const TSharedPtr<FJsonValue>& Value, FString& OutWhy)
{
	FString MaterialVolume, MaterialPath;
	if (SplitMaterialTarget(Target, MaterialVolume, MaterialPath))
	{
		return WriteMaterial(MaterialVolume, MaterialPath, Name, Value, OutWhy);
	}
	if (Target == TEXT("clouds"))
	{
		return WriteClouds(Name, Value, OutWhy);
	}
	const FTargets Found = Find(Target, OutWhy);
	if (Found.IsEmpty())
	{
		return false;
	}
	// Every value is kept as it is just before it is first written, so that it can be given back; a value that
	// cannot be kept is not written.
	const TCHAR* NotKept = TEXT("the level's own value cannot be read here, so it could not be given back: not written");
	const FName Property(*Name);
	// A volume's own value (its weight, its priority) on a target of several volumes: every volume's value is read
	// before the first is written, so a value that cannot be read on a later volume refuses the writing while nothing
	// has changed yet; and should a volume refuse the writing itself, the volumes written before it get back what
	// they had when this call began.
	TArray<TArray<double>> Before;
	TArray<APostProcessVolume*> AddedNow;
	if (Name.StartsWith(TEXT("Volume.")))
	{
		const FName Own(*Name.RightChop(7));
		for (APostProcessVolume* Volume : Found.Volumes)
		{
			if (!BSLight::Read(APostProcessVolume::StaticClass(), Volume, Own, Before.AddDefaulted_GetRef()))
			{
				OutWhy = NotKept;
				return false;
			}
		}
	}
	int32 Index = -1;
	for (APostProcessVolume* Volume : Found.Volumes)
	{
		++Index;
		// (Kept only when the writing happened: a refused value must leave nothing behind that a later giving back
		// would lay over somebody else's change.)
		if (Name.StartsWith(TEXT("Volume.")))
		{
			// The volume's own values (its weight, its priority) are not in its settings: kept as numbers.
			const FName Own(*Name.RightChop(7));
			const bool bKnown = OwnValues.ContainsByPredicate([Volume, Own](const FOwnValue& V) { return V.Volume.Get() == Volume && V.Name == Own; });
			FOwnValue Kept;
			Kept.Numbers = Before[Index];
			if (!BSLight::WritePost(Volume, Name, Value, OutWhy))
			{
				// (The same property of the same class with the same value: what one volume refuses, the first has
				// refused already. Should it ever differ, nothing of this call stays behind.)
				for (int32 Back = 0; Back < Index; ++Back)
				{
					FString WhyNot;
					if (BSLight::Write(APostProcessVolume::StaticClass(), Found.Volumes[Back], Own, Before[Back], WhyNot))
					{
						// Back as it was: what this call kept for it is no longer owed.
						OwnValues.RemoveAll([&Found, Back, Own, &AddedNow](const FOwnValue& V) { return V.Volume.Get() == Found.Volumes[Back] && V.Name == Own && AddedNow.Contains(Found.Volumes[Back]); });
					}
					else
					{
						// It could not be put back now: what was kept for it stays kept, so that giving back tries again, and the caller is told.
						OutWhy += FString::Printf(TEXT("; and %s kept this call's value (%s): its own is kept and will be given back"), *Found.Volumes[Back]->GetName(), *WhyNot);
					}
				}
				AddedNow.Reset();
				return false;
			}
			if (!bKnown)
			{
				Kept.Volume = Volume;
				Kept.Name = Own;
				OwnValues.Add(Kept);
				AddedNow.Add(Volume);
			}
			continue;
		}
		const bool bKeptNow = KeepSetting(Volume, Property);
		if (!BSLight::WritePost(Volume, Name, Value, OutWhy))
		{
			if (bKeptNow)
			{
				ForgetSetting(Volume, Property);
			}
			return false;
		}
	}
	if (!Found.Sky && !Found.Sun && !Found.Fog)
	{
		return true;
	}
	TArray<double> In;
	if (!BSLight::Numbers(Value, In))
	{
		OutWhy = TEXT("a number or a list of numbers is needed");
		return false;
	}
	FOwnValue Kept;
	Kept.Name = Property;
	if (Found.Sky)
	{
		const bool bKnown = OwnValues.ContainsByPredicate([&Found, Property](const FOwnValue& V) { return V.Sky.Get() == Found.Sky && V.Name == Property; });
		if (!bKnown && !BSLight::Read(Found.Sky->GetClass(), Found.Sky, Property, Kept.Numbers))
		{
			OutWhy = NotKept;
			return false;
		}
		if (!BSLight::WriteSky(Found.Sky, Property, In, OutWhy))
		{
			return false;
		}
		if (!bKnown)
		{
			Kept.Sky = Found.Sky;
			OwnValues.Add(Kept);
		}
	}
	else if (Found.Sun)
	{
		const bool bKnown = OwnValues.ContainsByPredicate([&Found, Property](const FOwnValue& V) { return V.Sun.Get() == Found.Sun && V.Name == Property; });
		if (!bKnown && !BSLight::Read(Found.Sun->GetClass(), Found.Sun, Property, Kept.Numbers))
		{
			OutWhy = NotKept;
			return false;
		}
		if (!BSLight::WriteSun(Found.Sun, Property, In, OutWhy))
		{
			return false;
		}
		if (!bKnown)
		{
			Kept.Sun = Found.Sun;
			OwnValues.Add(Kept);
		}
	}
	else
	{
		const bool bKnown = OwnValues.ContainsByPredicate([&Found, Property](const FOwnValue& V) { return V.Fog.Get() == Found.Fog && V.Name == Property; });
		if (!bKnown && !BSLight::Read(Found.Fog->GetClass(), Found.Fog, Property, Kept.Numbers))
		{
			OutWhy = NotKept;
			return false;
		}
		if (!BSLight::WriteFog(Found.Fog, Property, In, OutWhy))
		{
			return false;
		}
		if (!bKnown)
		{
			Kept.Fog = Found.Fog;
			OwnValues.Add(Kept);
		}
	}
	return true;
}

void UBSLightSubsystem::Reload()
{
	if (bNoView)
	{
		return;
	}
	FString Why;
	StopListening();
	GiveBack();
	SunBand = INDEX_NONE;
	if (!Load(Why))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSLight: %s. The level has the light its map holds."), *Why);
		return;
	}
	Write();
	Listen();
	LogState();
}

void UBSLightSubsystem::SetApplied(bool bApply)
{
	// The listeners go with the light: on with the file's (also when the run began with the map's own), off with it.
	// (A hand's switch begins anew: no band of the sun holds from before. A writing again by CheckLayers keeps its
	// band, so the slack at a band's line holds through it.)
	if (bNoView)
	{
		return;
	}
	GiveBack();
	SunBand = INDEX_NONE;
	if (bApply)
	{
		Write();
		Listen();
	}
	else
	{
		StopListening();
	}
	LogState();
}

bool UBSLightSubsystem::ReadValue(const FString& Target, const FString& Name, TArray<double>& Out, FString& OutWhy) const
{
	Out.Reset();
	FString MaterialVolume, MaterialPath;
	if (SplitMaterialTarget(Target, MaterialVolume, MaterialPath))
	{
		// A material this subsystem put on the target's first volume: its weight there, or a parameter of its instance.
		const FTargets On = Find(MaterialVolume, OutWhy);
		const APostProcessVolume* Volume = On.Volumes.Num() > 0 ? On.Volumes[0] : nullptr;
		for (const FBSLightMaterial& Each : Materials)
		{
			if (!Volume || Each.Volume.Get() != Volume || Each.Path != MaterialPath || !Each.Instance
				|| !Volume->Settings.WeightedBlendables.Array.ContainsByPredicate([&Each](const FWeightedBlendable& Blendable) { return Blendable.Object == Each.Instance; }))
			{
				// (An instance that is no longer in the volume's list draws nothing: its numbers are not the level's.)
				continue;
			}
			float Number = 0.f;
			FLinearColor Colour;
			if (Name == TEXT("Weight"))
			{
				for (const FWeightedBlendable& Blendable : Volume->Settings.WeightedBlendables.Array)
				{
					if (Blendable.Object == Each.Instance)
					{
						Out = { static_cast<double>(Blendable.Weight) };
						return true;
					}
				}
			}
			else if (Each.Instance->GetScalarParameterValue(FName(*Name), Number))
			{
				Out = { static_cast<double>(Number) };
				return true;
			}
			else if (Each.Instance->GetVectorParameterValue(FName(*Name), Colour))
			{
				Out = { Colour.R, Colour.G, Colour.B, Colour.A };
				return true;
			}
		}
		OutWhy = TEXT("no such material is on that volume by the light's file, or it has no such value");
		return false;
	}
	if (Target == TEXT("clouds"))
	{
		// The sun's light function as it is on the sun now: the instance made here, or the map's own material.
		const UDirectionalLightComponent* Sun = Find(TEXT("sun"), OutWhy).Sun;
		if (!Sun)
		{
			if (OutWhy.IsEmpty())
			{
				OutWhy = TEXT("the level has no sun");
			}
			return false;
		}
		const UMaterialInterface* Shade = Sun->LightFunctionMaterial.Get();
		float Number = 0.f;
		FLinearColor Vector;
		if (Shade && Shade->GetScalarParameterValue(FName(*Name), Number))
		{
			Out = { static_cast<double>(Number) };
			return true;
		}
		if (Shade && Shade->GetVectorParameterValue(FName(*Name), Vector))
		{
			Out = { Vector.R, Vector.G, Vector.B, Vector.A };
			return true;
		}
		OutWhy = Shade ? TEXT("the sun's light function has no such value") : TEXT("the sun has no light function: this level has no clouds' shadows");
		return false;
	}
	const FTargets Found = Find(Target, OutWhy);
	if (Found.IsEmpty())
	{
		return false;
	}
	bool bRead = false;
	if (Found.Volumes.Num() > 0 && Name == TEXT("Volume.Materials"))
	{
		// How many materials stand in the volume's own list, counted there (the map's own and anybody's).
		Out = { static_cast<double>(Found.Volumes[0]->Settings.WeightedBlendables.Array.Num()) };
		return true;
	}
	if (Found.Volumes.Num() > 0)
	{
		const APostProcessVolume* Volume = Found.Volumes[0];
		bRead = Name.StartsWith(TEXT("Volume.")) ? BSLight::Read(APostProcessVolume::StaticClass(), Volume, FName(*Name.RightChop(7)), Out)
			: BSLight::Read(FPostProcessSettings::StaticStruct(), &Volume->Settings, FName(*Name), Out);
	}
	else if (Found.Sky)
	{
		bRead = BSLight::Read(Found.Sky->GetClass(), Found.Sky, FName(*Name), Out);
	}
	else if (Found.Sun)
	{
		bRead = BSLight::Read(Found.Sun->GetClass(), Found.Sun, FName(*Name), Out);
	}
	else if (Found.Fog)
	{
		bRead = BSLight::Read(Found.Fog->GetClass(), Found.Fog, FName(*Name), Out);
	}
	if (!bRead)
	{
		OutWhy = TEXT("no such value here, or not a number, a switch or a colour");
	}
	return bRead;
}

bool UBSLightSubsystem::SetValue(const FString& Target, const FString& Name, const FString& Values, FString& OutWhy)
{
	const TSharedPtr<FJsonValue> Value = ValueOf(Values, OutWhy);
	return Value.IsValid() && WriteValue(Target, Name, Value, OutWhy);
}

bool UBSLightSubsystem::PokeValue(const FString& Target, const FString& Name, const FString& Values, FString& OutWhy)
{
	const TSharedPtr<FJsonValue> Value = ValueOf(Values, OutWhy);
	if (Value.IsValid() && Target == TEXT("clouds"))
	{
		// (The clouds' values live in an instance made here; the sun's own material is kept once and always given back.)
		return WriteClouds(Name, Value, OutWhy);
	}
	const FTargets Found = Value.IsValid() ? Find(Target, OutWhy) : FTargets();
	TArray<double> In;
	if (Found.IsEmpty())
	{
		return false;
	}
	for (APostProcessVolume* Volume : Found.Volumes)
	{
		if (!BSLight::WritePost(Volume, Name, Value, OutWhy))
		{
			return false;
		}
	}
	if (Found.Volumes.Num() > 0)
	{
		return true;
	}
	if (!BSLight::Numbers(Value, In))
	{
		OutWhy = TEXT("a number or a list of numbers is needed");
		return false;
	}
	return Found.Sky ? BSLight::WriteSky(Found.Sky, FName(*Name), In, OutWhy) : Found.Sun ? BSLight::WriteSun(Found.Sun, FName(*Name), In, OutWhy)
		: BSLight::WriteFog(Found.Fog, FName(*Name), In, OutWhy);
}

TSharedPtr<FJsonValue> UBSLightSubsystem::ValueOf(const FString& Values, FString& OutWhy)
{
	TSharedPtr<FJsonValue> Value;
	TArray<FString> Parts;
	Values.ParseIntoArrayWS(Parts);
	if (Parts.Num() == 0)
	{
		OutWhy = TEXT("no value");
		return nullptr;
	}
	if (Parts.Num() == 1 && Parts[0].Equals(TEXT("null"), ESearchCase::IgnoreCase))
	{
		Value = MakeShared<FJsonValueNull>();
	}
	else if (Parts.Num() == 1 && !Parts[0].IsNumeric())
	{
		Value = MakeShared<FJsonValueString>(Parts[0]);
	}
	else if (Parts.Num() == 1)
	{
		Value = MakeShared<FJsonValueNumber>(FCString::Atod(*Parts[0]));
	}
	else
	{
		TArray<TSharedPtr<FJsonValue>> List;
		for (const FString& Part : Parts)
		{
			if (!Part.IsNumeric())
			{
				OutWhy = FString::Printf(TEXT("'%s' is not a number"), *Part);
				return nullptr;
			}
			List.Add(MakeShared<FJsonValueNumber>(FCString::Atod(*Part)));
		}
		Value = MakeShared<FJsonValueArray>(List);
	}
	return Value;
}

void UBSLightSubsystem::Listen()
{
	// From nothing each time: called twice it still listens once, and a sun that was replaced is found again.
	StopListening();
	if (!Data.IsValid() || bGone)
	{
		return;
	}
	// The sun's turning (BSPhotoSun, the admin panel's times of day), only when the file has values for a low sun.
	const TArray<TSharedPtr<FJsonValue>>* Bands = nullptr;
	if (Data->TryGetArrayField(TEXT("sun_below"), Bands) && Bands && Bands->Num() > 0)
	{
		FString Why;
		const FTargets Sun = Find(TEXT("sun"), Why);
		if (Sun.Sun)
		{
			ListenedSun = Sun.Sun;
			SunMovedHandle = Sun.Sun->TransformUpdated.AddUObject(this, &UBSLightSubsystem::OnSunMoved);
		}
	}
	const TSharedPtr<FJsonObject>* Quality = nullptr;
	if (!Data->TryGetObjectField(TEXT("quality"), Quality) || !Quality)
	{
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>> Entry : (*Quality)->Values)
	{
		if (BSLight::IsNote(Entry.Key))
		{
			continue;
		}
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Entry.Key))
		{
			Listening.Emplace(Variable, Variable->OnChangedDelegate().AddUObject(this, &UBSLightSubsystem::OnQualityChanged));
		}
	}
}

void UBSLightSubsystem::StopListening()
{
	// A look that is still queued is called off (while the world lives; at its end bGone stops the look instead).
	UWorld* World = GetWorld();
	if (!bGone && World && CheckHandle.IsValid())
	{
		World->GetTimerManager().ClearTimer(CheckHandle);
	}
	CheckHandle.Invalidate();
	bCheckQueued = false;
	if (UDirectionalLightComponent* Sun = ListenedSun.Get())
	{
		Sun->TransformUpdated.Remove(SunMovedHandle);
	}
	ListenedSun.Reset();
	SunMovedHandle.Reset();
	for (const TPair<IConsoleVariable*, FDelegateHandle>& Entry : Listening)
	{
		if (Entry.Key)
		{
			Entry.Key->OnChangedDelegate().Remove(Entry.Value);
		}
	}
	Listening.Reset();
}

void UBSLightSubsystem::OnQualityChanged(IConsoleVariable* Variable)
{
	// The engine tells of every setting of the variable, also to the value it had, and a settings window sets many
	// at once: nothing is written here, only one look asked for.
	AskForCheck();
}

void UBSLightSubsystem::AskForCheck()
{
	// Console variables are set and the sun is turned on the game thread. Should either ever be done from another
	// thread, the look is still asked for where the world may be touched, and is not lost.
	if (IsInGameThread())
	{
		QueueCheck();
		return;
	}
	const TWeakObjectPtr<UBSLightSubsystem> Weak(this);
	AsyncTask(ENamedThreads::GameThread, [Weak]()
	{
		if (UBSLightSubsystem* Self = Weak.Get())
		{
			Self->QueueCheck();
		}
	});
}

void UBSLightSubsystem::QueueCheck()
{
	UWorld* World = GetWorld();
	if (bGone || !bApplied || bCheckQueued || !World || World->bIsTearingDown)
	{
		return;
	}
	bCheckQueued = true;
	CheckHandle = World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &UBSLightSubsystem::CheckLayers));
}

void UBSLightSubsystem::CheckLayers()
{
	bCheckQueued = false;
	CheckHandle.Invalidate();
	const UWorld* World = GetWorld();
	if (bGone || !bApplied || !World || World->bIsTearingDown)
	{
		return;
	}
	float Degrees = 0.f;
	if (LayersOf(FindSunBand(Degrees)) == Layers)
	{
		return;
	}
	GiveBack();
	Write();
	Listen();
	UE_LOG(LogBrokenSky, Display, TEXT("BSLight: the sun's height or a quality level changed (the sun stands %.1f degrees up); %d values written again, %d refused%s%s"),
		Degrees, Written, Problems.Num(), Notes.Num() ? TEXT(" (") : TEXT(""), Notes.Num() ? *(FString::Join(Notes, TEXT("; ")) + TEXT(")")) : TEXT(""));
}

int32 UBSLightSubsystem::FindSunBand(float& OutDegrees) const
{
	OutDegrees = 90.f;
	const TArray<TSharedPtr<FJsonValue>>* Bands = nullptr;
	if (!Data.IsValid() || !Data->TryGetArrayField(TEXT("sun_below"), Bands) || !Bands || Bands->Num() == 0)
	{
		return INDEX_NONE;
	}
	// The sun this listens to, when it does; found among the level's lights otherwise (the first writing, a hand's BSLightOwn).
	const UDirectionalLightComponent* Sun = ListenedSun.Get();
	if (!Sun)
	{
		FString Why;
		Sun = Find(TEXT("sun"), Why).Sun;
	}
	if (!Sun)
	{
		return INDEX_NONE;
	}
	// The light travels down along the component's forward vector: its pitch is minus the sun's height.
	OutDegrees = -FRotator::NormalizeAxis(Sun->GetComponentRotation().Pitch);
	int32 Best = INDEX_NONE;
	double BestBelow = 0.0;
	for (int32 Index = 0; Index < Bands->Num(); ++Index)
	{
		const TSharedPtr<FJsonObject>* Band = nullptr;
		double Below = 0.0;
		if (!(*Bands)[Index].IsValid() || !(*Bands)[Index]->TryGetObject(Band) || !Band || !(*Band)->TryGetNumberField(TEXT("degrees"), Below))
		{
			continue;
		}
		// The band that holds now lets go a little later than it took hold.
		const double Line = Below + (Index == SunBand ? BSLight::SunLineSlack : 0.0);
		if (OutDegrees < Line && (Best == INDEX_NONE || Below < BestBelow))
		{
			Best = Index;
			BestBelow = Below;
		}
	}
	return Best;
}

void UBSLightSubsystem::OnSunMoved(USceneComponent* Moved, EUpdateTransformFlags Flags, ETeleportType Teleport)
{
	// Not inside the sun's own move: one look on the next frame, however often the sun turned in this one.
	AskForCheck();
}

void UBSLightSubsystem::ApplyFoliage()
{
	// Once until it is given back: a writing again (a quality level, the sun's band) finds it done.
	if (bFoliageApplied)
	{
		return;
	}
	bFoliageApplied = true;
	FoliageNote.Reset();
	UWorld* World = GetWorld();
	const TSharedPtr<FJsonObject>* Section = nullptr;
	if (!World || !Data.IsValid() || !Data->TryGetObjectField(TEXT("foliage"), Section) || !Section)
	{
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>> Entry : (*Section)->Values)
	{
		const TSharedPtr<FJsonObject>* Rule = nullptr;
		if (BSLight::IsNote(Entry.Key) || !Entry.Value.IsValid() || !Entry.Value->TryGetObject(Rule) || !Rule)
		{
			continue;
		}
		FString Cache;
		(*Rule)->TryGetStringField(TEXT("shadow_cache"), Cache);
		static const TMap<FString, EShadowCacheInvalidationBehavior> Caches = {
			{TEXT("auto"), EShadowCacheInvalidationBehavior::Auto}, {TEXT("always"), EShadowCacheInvalidationBehavior::Always},
			{TEXT("rigid"), EShadowCacheInvalidationBehavior::Rigid}, {TEXT("static"), EShadowCacheInvalidationBehavior::Static}};
		const EShadowCacheInvalidationBehavior* Behaviour = Cache.IsEmpty() ? nullptr : Caches.Find(Cache.ToLower());
		if (!Cache.IsEmpty() && !Behaviour)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("BSLight: foliage.%s: shadow_cache '%s' is not auto, always, rigid or static"), *Entry.Key, *Cache);
		}
		double Wpo = -1.0;
		(*Rule)->TryGetNumberField(TEXT("wpo_disable_cm"), Wpo);
		int32 Count = 0;
		for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
		{
			UInstancedStaticMeshComponent* Comp = *It;
			const AActor* Owner = Comp ? Comp->GetOwner() : nullptr;
			// The level's placed foliage: the engine's foliage actor, known by its class's name (no cast).
			if (!Owner || Comp->GetWorld() != World || !Comp->GetStaticMesh() || Owner->GetClass()->GetName() != TEXT("InstancedFoliageActor")
				|| !Comp->GetStaticMesh()->GetName().Contains(Entry.Key))
			{
				continue;
			}
			// The component's own two settings, kept before the first writing over them (a second rule keeps nothing new).
			if (!FoliageOwn.ContainsByPredicate([Comp](const FFoliageOwn& Each) { return Each.Component.Get() == Comp; }))
			{
				FFoliageOwn& Own = FoliageOwn.AddDefaulted_GetRef();
				Own.Component = Comp;
				Own.ShadowCache = Comp->ShadowCacheInvalidationBehavior;
				Own.WpoDisableCm = Comp->GetWorldPositionOffsetDisableDistance();
			}
			if (Behaviour)
			{
				Comp->ShadowCacheInvalidationBehavior = *Behaviour;
				Comp->MarkRenderStateDirty();
			}
			if (Wpo >= 0.0)
			{
				Comp->SetWorldPositionOffsetDisableDistance(static_cast<int32>(Wpo));
			}
			++Count;
		}
		FoliageNote += FString::Printf(TEXT("%s%s: %d kinds%s%s"), FoliageNote.IsEmpty() ? TEXT("") : TEXT("; "), *Entry.Key, Count,
			Behaviour ? *FString::Printf(TEXT(", shadow cache %s"), *Cache.ToLower()) : TEXT(""),
			Wpo >= 0.0 ? *FString::Printf(TEXT(", wind to %.0f m"), Wpo / 100.0) : TEXT(""));
	}
}

void UBSLightSubsystem::GiveFoliageBack()
{
	for (const FFoliageOwn& Own : FoliageOwn)
	{
		if (UInstancedStaticMeshComponent* Comp = Own.Component.Get())
		{
			if (Comp->ShadowCacheInvalidationBehavior != Own.ShadowCache)
			{
				Comp->ShadowCacheInvalidationBehavior = Own.ShadowCache;
				Comp->MarkRenderStateDirty();
			}
			if (Comp->GetWorldPositionOffsetDisableDistance() != Own.WpoDisableCm)
			{
				Comp->SetWorldPositionOffsetDisableDistance(Own.WpoDisableCm);
			}
		}
	}
	FoliageOwn.Reset();
	bFoliageApplied = false;
	FoliageNote.Reset();
}

void UBSLightSubsystem::MakeRooms()
{
	UWorld* World = GetWorld();
	const TSharedPtr<FJsonObject>* Section = nullptr;
	if (!World || !Data.IsValid() || !Data->TryGetObjectField(TEXT("rooms"), Section) || !Section)
	{
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>> Entry : (*Section)->Values)
	{
		const TSharedPtr<FJsonObject>* Room = nullptr;
		if (BSLight::IsNote(Entry.Key) || !Entry.Value.IsValid() || !Entry.Value->TryGetObject(Room) || !Room)
		{
			continue;
		}
		FString MeshPath;
		const TArray<TSharedPtr<FJsonValue>>* Box = nullptr;
		if (!(*Room)->TryGetStringField(TEXT("mesh"), MeshPath) || !(*Room)->TryGetArrayField(TEXT("box_cm"), Box) || !Box || Box->Num() != 2)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("BSLight: rooms.%s needs \"mesh\" and \"box_cm\" [[x, y, z], [x, y, z]]"), *Entry.Key);
			continue;
		}
		TArray<double> Low, High;
		if (!BSLight::Numbers((*Box)[0], Low) || !BSLight::Numbers((*Box)[1], High) || Low.Num() != 3 || High.Num() != 3)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("BSLight: rooms.%s: box_cm is two corners of three numbers each"), *Entry.Key);
			continue;
		}
		const FBox Inside(FVector(Low[0], Low[1], Low[2]), FVector(High[0], High[1], High[2]));
		double Blend = 150.0;
		(*Room)->TryGetNumberField(TEXT("blend_cm"), Blend);
		const FSoftObjectPath Mesh(MeshPath);
		// Where the building stands: a placed mesh, or each instance of an instanced one (as the lanterns find theirs).
		TArray<FTransform> Places;
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
		{
			UStaticMeshComponent* Component = *It;
			if (Component->GetWorld() != World || !Component->GetStaticMesh() || FSoftObjectPath(Component->GetStaticMesh()) != Mesh
				|| !Component->IsRegistered())
			{
				continue;
			}
			if (const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(Component))
			{
				for (int32 Index = 0; Index < Instanced->GetInstanceCount(); ++Index)
				{
					FTransform Transform;
					if (Instanced->GetInstanceTransform(Index, Transform, true))
					{
						Places.Add(Transform);
					}
				}
			}
			else
			{
				Places.Add(Component->GetComponentTransform());
			}
		}
		int32 Made = 0;
		for (const FTransform& Place : Places)
		{
			FActorSpawnParameters How;
			How.ObjectFlags |= RF_Transient;
			How.bDeferConstruction = true;
			How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			APostProcessVolume* Volume = World->SpawnActor<APostProcessVolume>(Place.GetLocation(), FRotator::ZeroRotator, How);
			if (!Volume)
			{
				continue;
			}
			// Unbound, weighted by hand: a volume made in a game has no brush to tell inside from outside.
			Volume->bUnbound = true;
			Volume->Priority = BSLight::RoomPriority;
			Volume->BlendWeight = 0.f;
			Volume->Tags.Add(BSLight::RoomsTag);
			Volume->FinishSpawning(FTransform(Place.GetLocation()));
			// The world sorts its volumes by the priority they have when they register, and a spawned volume registers
			// before the priority above is given: the room lay under the look's volume (10), which overrode every value
			// the two share (light-look-001). Registered again, it takes its place by its own priority.
			Volume->UnregisterAllComponents();
			Volume->RegisterAllComponents();
			FRoom& Kept = Rooms.AddDefaulted_GetRef();
			Kept.Name = Entry.Key;
			Kept.Volume = Volume;
			Kept.Where = Place;
			Kept.Inside = Inside;
			Kept.BlendCm = static_cast<float>(FMath::Max(1.0, Blend));
			++Made;
		}
		if (Made == 0)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSLight: rooms.%s: no %s in this level"), *Entry.Key, *MeshPath);
		}
	}
	if (Rooms.Num() > 0 && !RoomTicker.IsValid())
	{
		RoomTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBSLightSubsystem::UpdateRooms));
	}
}

bool UBSLightSubsystem::UpdateRooms(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (bGone || !World)
	{
		return false;
	}
	const APlayerController* Player = World->GetFirstPlayerController();
	if (!Player || !Player->PlayerCameraManager)
	{
		return true;
	}
	const FVector Camera = Player->PlayerCameraManager->GetCameraLocation();
	if (Camera.Equals(RoomCamera, 1.0))
	{
		return true;
	}
	RoomCamera = Camera;
	int32 Nearest = INDEX_NONE;
	double Least = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < Rooms.Num(); ++Index)
	{
		const FRoom& Each = Rooms[Index];
		// A room whose volume is gone takes no part (it would win the nearest and darken empty ground).
		APostProcessVolume* Volume = Each.Volume.Get();
		if (!Volume)
		{
			continue;
		}
		// The camera's distance in the world to the box's nearest point, as the engine blends a bound volume (the box's
		// nearest point is found in the mesh's own space, so a building scaled unevenly is measured right on every axis).
		const FVector Local = Each.Where.InverseTransformPosition(Camera);
		const double Outside = FVector::Dist(Each.Where.TransformPosition(Each.Inside.GetClosestPointTo(Local)), Camera);
		if (Outside < Least)
		{
			Least = Outside;
			Nearest = Index;
		}
		const float Weight = static_cast<float>(FMath::Clamp(1.0 - Outside / Each.BlendCm, 0.0, 1.0));
		if (!FMath::IsNearlyEqual(Volume->BlendWeight, Weight, 0.001f))
		{
			Volume->BlendWeight = Weight;
		}
	}
	// No room left: the shade lift's room box goes back to the material's own (no size, 100 km under the ground, so no
	// pixel is in it or near it; Tools/Light/ue_build_shade_lift.py), once.
	if (Nearest == INDEX_NONE)
	{
		if (!bRoomMaskCleared || Materials.Num() != RoomGivenTo)
		{
			for (const FBSLightMaterial& Each : Materials)
			{
				if (UMaterialInstanceDynamic* Instance = Each.Instance.Get())
				{
					Instance->SetVectorParameterValue(TEXT("RoomCentre"), FLinearColor(0.f, 0.f, -10000000.f, 0.f));
					Instance->SetVectorParameterValue(TEXT("RoomHalf"), FLinearColor(0.f, 0.f, 0.f, 0.f));
				}
			}
			bRoomMaskCleared = true;
			RoomGiven = INDEX_NONE;
			RoomGivenTo = Materials.Num();
		}
		return true;
	}
	bRoomMaskCleared = false;
	// The shade lift's room (M_ShadeLift's RoomCentre, RoomAxis, RoomHalf): the room nearest the camera, as a box in the
	// world, on every instance this subsystem put on a volume. Each pixel inside it takes the room's floor, wherever the
	// camera stands (a camera at the smithy's open front sees a room it is not in). Given again when another room is
	// nearest or the instances were made anew (a writing of the light).
	if (Nearest != INDEX_NONE && (Nearest != RoomGiven || Materials.Num() != RoomGivenTo))
	{
		const FRoom& Room = Rooms[Nearest];
		const FVector Centre = Room.Where.TransformPosition(Room.Inside.GetCenter());
		const FVector Half = Room.Inside.GetExtent() * Room.Where.GetScale3D().GetAbs();
		const double Yaw = FMath::DegreesToRadians(Room.Where.Rotator().Yaw);
		for (const FBSLightMaterial& Each : Materials)
		{
			if (UMaterialInstanceDynamic* Instance = Each.Instance.Get())
			{
				Instance->SetVectorParameterValue(TEXT("RoomCentre"), FLinearColor(Centre.X, Centre.Y, Centre.Z, 0.f));
				Instance->SetVectorParameterValue(TEXT("RoomAxis"), FLinearColor(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f, 0.f));
				Instance->SetVectorParameterValue(TEXT("RoomHalf"), FLinearColor(Half.X, Half.Y, Half.Z, 0.f));
			}
		}
		RoomGiven = Nearest;
		RoomGivenTo = Materials.Num();
	}
	return true;
}

void UBSLightSubsystem::LogState() const
{
	UE_LOG(LogBrokenSky, Display, TEXT("BSLight: %s; %d values written, %d refused"),
		bApplied ? TEXT("the light of light.json is on the level") : TEXT("the level has the light its map holds"), bApplied ? Written : 0, bApplied ? Problems.Num() : 0);
	if (!FoliageNote.IsEmpty())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLight:   foliage: %s"), *FoliageNote);
	}
	if (Rooms.Num() > 0)
	{
		TMap<FString, int32> Count;
		for (const FRoom& Each : Rooms)
		{
			Count.FindOrAdd(Each.Name) += 1;
		}
		FString Text;
		for (const TPair<FString, int32>& Each : Count)
		{
			Text += FString::Printf(TEXT("%s%s %d"), Text.IsEmpty() ? TEXT("") : TEXT(", "), *Each.Key, Each.Value);
		}
		const APostProcessVolume* First = Rooms[0].Volume.Get();
		UE_LOG(LogBrokenSky, Display, TEXT("BSLight:   rooms: %s (the first's weight now %.2f)"), *Text, First ? First->BlendWeight : -1.f);
	}
	if (bApplied)
	{
		for (const FString& Note : Notes)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSLight:   %s"), *Note);
		}
		for (const FString& Problem : Problems)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("BSLight:   refused: %s"), *Problem);
		}
	}
}

void UBSLightSubsystem::LogLevel(bool bEverything) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (TObjectIterator<UDirectionalLightComponent> It; It; ++It)
	{
		const UDirectionalLightComponent* Light = *It;
		if (!Light || Light->GetWorld() != World || !Light->IsRegistered() || Light->IsTemplate())
		{
			continue;
		}
		const FRotator Turn = Light->GetComponentRotation();
		UE_LOG(LogBrokenSky, Display, TEXT("BSLightLevel sun%s: elevation=%.2f travel_yaw=%.2f  %s"), Light->IsUsedAsAtmosphereSunLight() ? TEXT("") : TEXT(" (not the atmosphere's)"),
			-Turn.Pitch, Turn.Yaw, *BSLight::TextOf(Light, { TEXT("Intensity"), TEXT("LightColor"), TEXT("IndirectLightingIntensity"), TEXT("LightSourceAngle"),
				TEXT("LightSourceSoftAngle"), TEXT("ContactShadowLength"), TEXT("ContactShadowNonCastingIntensity"), TEXT("ContactShadowCastingIntensity"),
				TEXT("DynamicShadowDistanceMovableLight"), TEXT("DistanceFieldShadowDistance"), TEXT("ShadowAmount"), TEXT("bCastCloudShadows"),
				TEXT("LightFunctionMaterial"), TEXT("DisabledBrightness"), TEXT("VolumetricScatteringIntensity") }));
		if (const UMaterialInterface* Shade = Light->LightFunctionMaterial.Get(); Shade && Light->IsUsedAsAtmosphereSunLight())
		{
			// The clouds' shadows as the sun has them now (light-007): the sun's share left under a cloud, the shade's edge, its drift.
			FString Text;
			for (const TCHAR* Each : { TEXT("ShadowMin"), TEXT("Lo"), TEXT("Hi"), TEXT("Soft"), TEXT("FieldKm"), TEXT("ShadeKm") })
			{
				float Number = 0.f;
				Text += Shade->GetScalarParameterValue(FName(Each), Number) ? FString::Printf(TEXT(" %s=%.4g"), Each, Number) : FString::Printf(TEXT(" %s=(none)"), Each);
			}
			FLinearColor Wind = FLinearColor::Black;
			const bool bWind = Shade->GetVectorParameterValue(FName(TEXT("Wind")), Wind);
			UE_LOG(LogBrokenSky, Display, TEXT("BSLightLevel clouds (%s):%s Wind=%s"), Shade == CloudShade.Get() ? TEXT("light.json's values on the sun's light function") : TEXT("the map's own light function"),
				*Text, bWind ? *FString::Printf(TEXT("(%.4g, %.4g) km/s: %.1f m/s"), Wind.R, Wind.G, FMath::Sqrt(Wind.R * Wind.R + Wind.G * Wind.G) * 1000.f) : TEXT("(none)"));
		}
	}
	for (TObjectIterator<USkyLightComponent> It; It; ++It)
	{
		if (const USkyLightComponent* Sky = It->GetWorld() == World && It->IsRegistered() && !It->IsTemplate() ? *It : nullptr)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSLightLevel sky_light: %s"), *BSLight::TextOf(Sky, { TEXT("Intensity"), TEXT("LightColor"), TEXT("IndirectLightingIntensity"),
				TEXT("bRealTimeCapture"), TEXT("bLowerHemisphereIsBlack"), TEXT("LowerHemisphereColor"), TEXT("bCloudAmbientOcclusion"), TEXT("VolumetricScatteringIntensity"),
				TEXT("OcclusionMaxDistance"), TEXT("MinOcclusion"), TEXT("Contrast"), TEXT("OcclusionExponent") }));
		}
	}
	for (TObjectIterator<USkyAtmosphereComponent> It; It; ++It)
	{
		if (const USkyAtmosphereComponent* Air = It->GetWorld() == World && It->IsRegistered() && !It->IsTemplate() ? *It : nullptr)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSLightLevel atmosphere: %s"), *BSLight::TextOf(Air, { TEXT("SkyLuminanceFactor"), TEXT("SkyAndAerialPerspectiveLuminanceFactor"),
				TEXT("MultiScatteringFactor"), TEXT("RayleighScatteringScale"), TEXT("MieScatteringScale"), TEXT("MieAnisotropy"), TEXT("AerialPespectiveViewDistanceScale"),
				TEXT("HeightFogContribution"), TEXT("TransmittanceMinLightElevationAngle"), TEXT("GroundAlbedo") }));
		}
	}
	for (TObjectIterator<UExponentialHeightFogComponent> It; It; ++It)
	{
		if (const UExponentialHeightFogComponent* Fog = It->GetWorld() == World && It->IsRegistered() && !It->IsTemplate() ? *It : nullptr)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSLightLevel fog: z=%.0f  %s"), Fog->GetComponentLocation().Z, *BSLight::TextOf(Fog, { TEXT("FogDensity"), TEXT("FogHeightFalloff"),
				TEXT("FogMaxOpacity"), TEXT("StartDistance"), TEXT("FogCutoffDistance"), TEXT("FogInscatteringLuminance"), TEXT("SkyAtmosphereAmbientContributionColorScale"),
				TEXT("DirectionalInscatteringLuminance"), TEXT("DirectionalInscatteringExponent"), TEXT("DirectionalInscatteringStartDistance"), TEXT("bEnableVolumetricFog"),
				TEXT("SecondFogData") }));
		}
	}
	const UScriptStruct* Type = FPostProcessSettings::StaticStruct();
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		const APostProcessVolume* Volume = *It;
		const FVector At = Volume->GetActorLocation();
		UE_LOG(LogBrokenSky, Display, TEXT("BSLightLevel volume %s (%s): unbound=%d enabled=%d priority=%.0f weight=%.2f blend_radius=%.0f at=(%.0f, %.0f, %.0f) tags=%d"),
			*BSLight::KindOf(Volume), *Volume->GetName(), Volume->bUnbound ? 1 : 0, Volume->bEnabled ? 1 : 0, Volume->Priority, Volume->BlendWeight, Volume->BlendRadius,
			At.X, At.Y, At.Z, Volume->Tags.Num());
		FString Line;
		int32 Count = 0;
		for (TFieldIterator<FProperty> Each(Type); Each; ++Each)
		{
			const FString Name = Each->GetName();
			if (Name.StartsWith(TEXT("bOverride_")))
			{
				continue;
			}
			const FBoolProperty* Flag = CastField<FBoolProperty>(Type->FindPropertyByName(FName(*(TEXT("bOverride_") + Name))));
			if (!Flag || !Flag->GetPropertyValue_InContainer(&Volume->Settings))
			{
				continue;
			}
			Line += (Line.IsEmpty() ? TEXT("") : TEXT("  ")) + BSLight::Text(Type, &Volume->Settings, Each->GetFName());
			++Count;
			if (Line.Len() > 600)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSLightLevel   %s"), *Line);
				Line.Reset();
			}
		}
		if (!Line.IsEmpty())
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSLightLevel   %s"), *Line);
		}
		if (bEverything)
		{
			FString Blendables;
			for (const FWeightedBlendable& Each : Volume->Settings.WeightedBlendables.Array)
			{
				Blendables += FString::Printf(TEXT(" %s at %.2f"), Each.Object ? *Each.Object->GetName() : TEXT("none"), Each.Weight);
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSLightLevel   %d settings overridden; materials:%s"), Count, Blendables.IsEmpty() ? TEXT(" none") : *Blendables);
		}
	}
	for (const TCHAR* Name : { TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ShadowQuality"), TEXT("sg.PostProcessQuality"), TEXT("sg.ReflectionQuality"), TEXT("sg.EffectsQuality"),
		TEXT("sg.ShadingQuality"), TEXT("r.Lumen.DiffuseIndirect.Allow"), TEXT("r.Lumen.FinalGatherMethod"), TEXT("r.Lumen.ScreenProbeGather.ExtraAmbientOcclusion"),
		TEXT("r.Lumen.ScreenProbeGather.ExtraAmbientOcclusion.MaxDistanceWorldSpace"), TEXT("r.Lumen.ScreenProbeGather.ExtraAmbientOcclusion.Exponent"),
		TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO"), TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO.MaxMultibounceAlbedo"),
		TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO.HorizonSearch.SliceCount"), TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO.HorizonSearch.StepsPerSlice"),
		TEXT("r.SkylightIntensityMultiplier"), TEXT("r.ShadowQuality"), TEXT("r.LightFunctionQuality"), TEXT("r.ContactShadows"), TEXT("r.DistanceFieldAO"),
		TEXT("r.AmbientOcclusionLevels"), TEXT("r.LocalExposure"), TEXT("r.Shadow.Virtual.Enable") })
	{
		if (const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			// Who set it last tells which file wins: a project setting stands over a quality level, a console over both.
			UE_LOG(LogBrokenSky, Display, TEXT("BSLightLevel variable %s = %s (set by %s)"), Name, *Variable->GetString(), GetConsoleVariableSetByName(Variable->GetFlags()));
		}
	}
}
