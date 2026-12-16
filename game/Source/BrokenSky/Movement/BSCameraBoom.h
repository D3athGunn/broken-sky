#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SpringArmComponent.h"
#include "BSCameraBoom.generated.h"

class UBSCameraSettings;

/**
 * The play camera's arm (22 Nov 2026). The engine's arm sweeps a ball from the hero's head to the camera's place and
 * puts the camera in front of the first thing that blocks the Camera channel, in one frame, and back out in one frame
 * when the way is free: riding past a fence the camera jumped in and out at every post. This arm asks what the thing
 * is first (UBSCameraSettings, "Probe"):
 *
 *   What pulls      a thing big enough to hide him: a wall, a house, a great trunk, a rock, the ground, and whatever
 *                   he stands on. Judged by the box of the one collision hull the probe met, as the thing stands in
 *                   the world (the mesh's own hulls, scaled), not by what is drawn: a tree is its trunk, a wash line
 *                   its two poles.
 *   What does not   a pole or a beam (a post, a rail, a staff, a young trunk), a thin low panel (a fence's run, a
 *                   gate) and a thing whose top is not above his head (a hurdle, a trough, a crate, a low wall): the
 *                   probe goes through them and looks on, through up to ProbePasses of them. And every mesh named in
 *                   ProbeIgnoreMeshes.
 *   In and out      pulled in at once; out again at ProbeOutSpeed, so that a trunk passing behind him does not make
 *                   the picture jump back.
 *
 * Nothing is set on the meshes: a kit gives a thing collision or none, as before, and the camera reads the size.
 * The cost: the engine's one sweep as before; one to five more only in a frame in which that sweep met something.
 */
UCLASS()
class BROKENSKY_API UBSCameraBoom : public USpringArmComponent
{
	GENERATED_BODY()

public:
	/** Centimetres the camera stands nearer to him now than it would with nothing in the way. */
	float GetPull() const { return Pull; }

	/** True if the probe went through something in its last look. */
	bool PassedNow() const { return bPassedNow; }

	/** The mesh (or the component, where it is no static mesh) that pulled the camera last, and the one the probe went
	 *  through last. For the checks and the log. */
	FName GetLastPuller() const { return LastPuller; }
	FName GetLastPassed() const { return LastPassed; }

	/** Whether what the probe met pulls the camera. Floor: what he stands on (it always pulls). Root: the arm's
	 *  root, his head. OutName: the mesh's name (the component's, where it is no static mesh). */
	static bool Pulls(const FHitResult& Hit, const UPrimitiveComponent* Floor, const FVector& Root, const UBSCameraSettings& Settings, FName& OutName);

protected:
	virtual FVector BlendLocations(const FVector& DesiredArmLocation, const FVector& TraceHitLocation, bool bHitSomething, float DeltaTime) override;

private:
	float Pull = 0.f;
	bool bPassedNow = false;
	FName LastPuller;
	FName LastPassed;
};
