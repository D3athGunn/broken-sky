#pragma once

#include "CoreMinimal.h"
#include "BSNetHeroSection.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSHeroWay.generated.h"

class ACharacter;
class APawn;

/**
 * Where a hero stands on a realm server, and how he comes back there (online, stage 5, piece U, 13 Dec 2026): the section
 * "way" of his record. Single player's rules (UBSSaveSubsystem::WriteHero and ReadHero, FBSSavePlace): always on the ground
 * and on foot; one in the air at the last ground he stood on, the dead where they will stand again; a place nobody can stand
 * at or leave any more gives way to the nearest good ground or to the village he has found.
 *
 * The travel signs he unlocked, the villages he found and his runes are the sections of their own systems ("travel",
 * "return", "runes"), read before this one. His mount and his glider are his quests' (their unlocks).
 */
UCLASS()
class BROKENSKY_API UBSHeroWaySubsystem : public UTickableWorldSubsystem, public IBSNetHeroSection
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Something of this hero must not be lost: his record is written within a second. Nothing where no record is kept. */
	static void Keep(const APawn* Hero, const TCHAR* Why);

	/** His client has his pawn and hears what is told of it. (On a server; a word before that would be lost.) */
	static bool HearsOfHero(const APlayerController* Player, const APawn* Hero);

	/** Initial pawn centre on a realm, before the first replication. A saved way still takes precedence. */
	bool FindStart(const ACharacter* Shape, FVector& OutCentre) const;

	// IBSNetHeroSection "way"
	virtual FName GetSectionName() const override { return TEXT("way"); }
	virtual int32 GetSectionVersion() const override { return 1; }
	virtual bool IsReadyFor(const FBSNetHeroRef& Hero) const override;
	virtual bool WriteHero(const FBSNetHeroRef& Hero, FJsonObject& Out) const override;
	virtual bool ReadHero(const FBSNetHeroRef& Hero, const FJsonObject& In, int32 SavedVersion) override;
	virtual void StartHero(const FBSNetHeroRef& Hero) override;
	virtual void WriteListed(const FBSNetHeroRef& Hero, int32& Level, FString& Place) const override;

private:
	struct FWay
	{
		/** His feet and his facing when he last stood on ground (at first where the game put him). */
		FVector Ground = FVector::ZeroVector;
		float Yaw = 0.f;
		/** He was put at his saved place, facing TellYaw: his client turns him and the camera so once it hears of him. */
		bool bTell = false;
		float TellYaw = 0.f;
	};
	/** A place of the design, as the list of his heroes names it. */
	struct FPlace
	{
		FName Id;
		FVector2D Centre = FVector2D::ZeroVector;
		double Radius = 0.0;
	};

	static void RegisterOnce();
	static FVector FeetOf(const ACharacter* Hero);
	/** His way begins where the game put him. */
	FWay& BeginWay(ACharacter* Hero);
	void Place(ACharacter* Hero, FWay& Way, const FVector& Saved, float Yaw);
	void LoadPlaces();

	TMap<TWeakObjectPtr<ACharacter>, FWay> Ways;
	TArray<FPlace> Places;
	TOptional<FVector2D> StartCentre;
	bool bKeepsRecords = false;
};
