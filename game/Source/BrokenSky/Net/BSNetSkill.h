#pragma once

#include "CoreMinimal.h"
#include "BSNetSettings.h"

/**
 * The server's judgement of a swing or a skill a client asks for (task combat-001, 3 Dec 2026).
 *
 * Online the client asks and the server checks (the rule of stage 1's moves). A client asks where IT sees the hero and
 * the foe; the server judges where IT has them. A hero who runs round a foe that follows him is the hard case: both
 * move between the look and the judgement. So the server's reach is the skill's own plus a room (ReachRoom), and it
 * asks no facing of a player's hero (UBSNetSettings::SkillFacingHalfAngle).
 *
 * The end of the plain attack by a left click anywhere but the foe (UBSCombatSubsystem::OnClickReleased) is judged by
 * the client, which alone knows what lies under the mouse; that stage sends it as an order of its own, and the server
 * stops the swings when it reads it, rather than guessing an end from a change of target.
 *
 * Header only and with nothing of combat in it: the stage that puts combat on the server calls it from the server's
 * side of the ask. Until then its callers are tests: BSCombatCircle plays a server's late judgement of every swing in
 * single player and counts what a server with no room, and one with this room, would have refused; BSCombatServerCheck
 * (task skills-001) asks MayUse for every skill of the bar, the tree's and the race's too, and compares the client's
 * own answer.
 */
struct FBSNetSkill
{
	/** The room on top of a skill's reach, in cm, for a hero and a foe at these speeds (cm a second, on the ground). */
	static float ReachRoom(float HeroSpeed, float FoeSpeed, const UBSNetSettings& Settings)
	{
		return Settings.SkillReachSlack + (FMath::Max(HeroSpeed, 0.f) + FMath::Max(FoeSpeed, 0.f)) * Settings.SkillLeewaySeconds;
	}

	/** Is a gap between the two bodies (edge to edge, cm) within a skill's reach, with this room on both of its ends? */
	static bool InReach(float Gap, float Range, float MinRange, float Room)
	{
		return Gap <= Range + Room && Gap >= MinRange - Room;
	}

	// ---------------------------------------------------------------- whose skill it is (task skills-001)

	/**
	 * What the server keeps of one hero for the check: the skills he may use (his class's skills he was taught and the
	 * skills of his tree he holds) and his race's ability, which every hero of the race has from level 1. The server
	 * fills it from its own record of the hero (the save's "combat" section: the nodes he holds; the hero's race), never
	 * from the ask.
	 */
	struct FHeld
	{
		TSet<FName> Skills;
		FName RacialAbility;
	};

	enum class EVerdict : uint8
	{
		Yes,
		/** Not a skill he holds: another class's, the other branch's, a node he never paid for, another race's ability. */
		NotHis,
		/** Its cooldown is not over by the server's clock, even with the slack of the ask's way. */
		OnCooldown
	};

	/**
	 * May the hero use this skill now? Asked before the reach (InReach). ReadyAt is when the server has the skill's own
	 * cooldown over (0 when it never ran), GlobalReadyAt when it has the pause after any skill over; the later of the two
	 * counts, so a long cooldown is never hidden by the shorter pause or the other way round (the judge's read, 3 Dec
	 * 2026). Now is the server's clock. A rank or a talent is no skill of its own: it changes the numbers of one the hero
	 * holds, and the server uses its own numbers of it, not the client's.
	 */
	static EVerdict MayUse(FName SkillId, const FHeld& Held, double Now, double ReadyAt, double GlobalReadyAt, const UBSNetSettings& Settings)
	{
		if (SkillId.IsNone() || (!Held.Skills.Contains(SkillId) && SkillId != Held.RacialAbility))
		{
			return EVerdict::NotHis;
		}
		if (Now < FMath::Max(ReadyAt, GlobalReadyAt) - Settings.SkillCooldownSlack)
		{
			return EVerdict::OnCooldown;
		}
		return EVerdict::Yes;
	}

	static const TCHAR* VerdictWord(EVerdict Verdict)
	{
		switch (Verdict)
		{
		case EVerdict::Yes: return TEXT("yes");
		case EVerdict::NotHis: return TEXT("not his");
		default: return TEXT("on cooldown");
		}
	}
};
