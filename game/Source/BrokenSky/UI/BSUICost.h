#pragma once

#include "CoreMinimal.h"
#include <atomic>

/**
 * What the interface costs on the game thread, stretch by stretch (piece TT, 14 Dec 2026).
 *
 * The engine's trace shows the interface's painting as one number under the panel that holds it, because the parts
 * paint themselves. This names them: "bs.UICost 1" counts, "bs.UICostTell" writes the table to the log and begins
 * again. A stretch inside another is taken off the outer one, so the rows add up. Off (the game's way), a stretch is
 * one look at a flag.
 *
 * "bs.UICheck 1" is the proof that less work gives the same picture: whatever is kept or worked out once for many is
 * worked out the plain way too, and the two are compared; "bs.UICostTell" says how often they differed and by how much.
 */
struct FBSUICost
{
	/** (Asked on the loading screen's thread too: the same parts paint there.) */
	static bool IsOn() { return bOn.load(std::memory_order_relaxed); }
	static void Turn(bool bNow);
	static void Tell();

	static bool IsChecked() { return bCheck.load(std::memory_order_relaxed) && IsInGameThread(); }
	static void TurnCheck(bool bNow);
	/** One answer held against the plain one: how far apart the two are. */
	static void Compare(FName What, double Apart);

private:
	friend class FBSUICostScope;
	static std::atomic<bool> bOn;
	static std::atomic<bool> bCheck;
};

class FBSUICostScope
{
public:
	explicit FBSUICostScope(FName Name)
	{
		if (FBSUICost::IsOn())
		{
			Begin(Name);
		}
	}
	~FBSUICostScope()
	{
		if (bRuns)
		{
			End();
		}
	}
	FBSUICostScope(const FBSUICostScope&) = delete;
	FBSUICostScope& operator=(const FBSUICostScope&) = delete;

private:
	void Begin(FName Name);
	void End();

	FName Stretch;
	FBSUICostScope* Outer = nullptr;
	uint64 Began = 0;
	uint64 Inner = 0;
	bool bRuns = false;
};

#define BSUI_COST_JOIN2(A, B) A##B
#define BSUI_COST_JOIN(A, B) BSUI_COST_JOIN2(A, B)
/** The rest of this block is the stretch Name of the interface's cost. */
#define BSUI_COST(Name) \
	static const FName BSUI_COST_JOIN(CostName, __LINE__)(TEXT(Name)); \
	const FBSUICostScope BSUI_COST_JOIN(CostScope, __LINE__)(BSUI_COST_JOIN(CostName, __LINE__))
