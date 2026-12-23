# Action combat (prototype)

Over-the-shoulder, free-aim combat with two weapons. The player has no class: the weapons in hand decide how they fight.
All six races stay, each with its own ability. Single player only; creatures and AI adventurers still use the old rules.

## Controls

| Key | Action |
| --- | --- |
| Mouse | Turn the camera and aim |
| W A S D, Space | Move, jump |
| Left mouse | Tap: light attack. Melee weapons chain three different blows (keep tapping); the third is the strongest and knocks back. Hold: charge a heavy attack, let go to strike. A ring at the crosshair fills and turns gold at full power. A bow keeps its arrow nocked until you let go |
| Right mouse | Block (sword and shield, twin blades, spear, greatsword, katana, fists) or aim (bow, rune staff, crook, musket, fire staff) |
| Shift (hold) | Sprint. Free outside a fight, costs stamina in one |
| Ctrl | Dodge roll in the direction you move |
| Q or mouse wheel | Swap to the other weapon |
| 1 to 5 | The five skills you put on your keys. A skill for a place on the ground shows its circle first: left mouse (or its key again) casts it there; right mouse, Escape, a dodge or a swap puts it away and nothing is spent |
| 6 | The race's ability |
| P | Weapons and their trees |
| Alt (hold) | Free the pointer |

## Weapons

Sword and shield, longbow, rune staff, light crook, twin blades, spear, greatsword, musket, katana, fists, fire staff. Each has two branches, and each branch has 5 active skills and 8 passives.
Any of them can be learned at any time: nothing has to be learned first. Five actives fit on keys 1 to 5. A new one takes the
first empty key; to change a key, open the tree (P), click a learned skill and then the key under the tree. Right-click takes
a skill off. Skills and keys cannot be changed in a fight.

A weapon starts with its first skill in each branch and one point to spend. Fighting with it raises its mastery (up to 14),
one point a level.

The numbers are in `game/Content/BrokenSky/Data/action_weapons.json`, written by
`python game/Tools/Action/make_action_weapons.py`. Change the script, not the file. The kits themselves (skills, passives, clips,
times, pictures) are in `game/Tools/Action/kits.json`; the script has each weapon's base strength, reach and block, and the skills
that have no kit yet (the fists, the musket's Butt Stroke and Fall Back). A skill borrows the effect and sound of one of the game's (`like`, `looks`). The roll clip `A_Hero_Roll` is made by
`game/Tools/Action/make_roll_clip.py`.

### The weapons added since

Spear, greatsword, musket, katana, fists and fire staff belong to none of the game's five classes. Their entry in the script names the
class theirs is a copy of (`class_like`) and the skill their basic attack is (`basic_like`); `FBSCombatData::Load` makes the copy.
The start menu still offers the first five; any weapon can be put in either hand in the tree window (P).

| What | Where |
| --- | --- |
| Look, sockets | `+ClassGear=` and `+WeaponLooks=` in `game/Config/DefaultGame.ini` (`bBare=True`: nothing to see, the fists) |
| Items, who sells them | `items.json`, `npcs.json` |
| Clips | `hero_clips.json`; `clips` in the script lists clips that take turns, `after` one that follows the blow (loading the musket) |
| The three light attacks | `chain` in the weapon's `light`: each blow names its own `clip`, `hit_s`, `total_s`, `factor` (damage), `arc`, `reach`, `step_cm` (how far he steps in) and `knockback`; what it leaves out is the light attack's own |
| How a clip holds its weapon | `clip_grips.json`: the weapon's turn in the fist at every frame, and where the left hand closes on it; for the katana also `sheath` (how much of the blade is home: 1 in the scabbard, 0 free) and `mouth` (how firmly the left hand holds the scabbard) |
| The katana's scabbard | the `Worn` piece of its `+ClassGear=` row: it stays on the hip while the blade is drawn. The blade slides along its own curve (`out_cm`, `curve_cm`, `back` on `KatanaStance` in `clip_grips.json`). Every blow ends with the blade back home; a blow cut short by walking off plays `KatanaSheathe` on the arms |
| Carried in both hands | `hold_clip` with `hold_left_cm` (greatsword, musket): the arms' pose on foot; the weapon is not put away after a fight |
| Carried in the scabbard | `hold_clip` with `hold_sheathed` (katana): standing he takes the clip's whole pose, walking and running its arms and a little of its lean, right hand on the hilt, left hand at the scabbard's mouth |
| Effects, sounds | `effects.json` (rows `sk_musket_shot`, `sk_fire_bolt`, `fx_fire_...`, palette `wr_fire`), `audio.json` |
| Models | `game/Tools/Action/make_weapon_models.py` (Blender) |
| Icons | sheets in `assets/ui/action-icons`, cut by `game/Tools/Action/cut_action_icons.py` |

## How a blow moves him

Movement is code driven; the clips stay on the spot. Melee blows and skills, and the great spells (clip `Cast`, but for shots and fans), take
the **whole body**: the move keys do not walk him meanwhile, `step_cm` carries him forward (a third farther with forward held, nothing with
back held; a heavy, `arc` or `flurry` without one steps 90 cm), and he may turn until the blow lands. After it, a move key lets him run out of the follow-through
from 70% of the recovery on (a flurry from 92%). Arrows, bullets, bolts and `self`/`friend` skills still go from the spine up while he walks. In the code: `TakesWholeBody`,
`TickPlanted` and `StepIn` in `BSActionSubsystem.cpp`, `UseWholeBody` and `FollowThrough` in `BSActionAnimator.h`.

A blow that lands stops both bodies for a moment and shakes the camera, more the heavier it is: a light 0.05 s, a skill 0.07 s, the last of a chain 0.09 s,
a heavy 0.11 s, each times the weapon's `weight` (greatsword 1.3, twin blades 0.75; `WEIGHT` in `make_action_weapons.py`). He is stopped once per blow, however many it hits. `Bite` in `BSActionSubsystem.cpp`.

**His feet carry him.** `clip_steps.json` holds, for each melee clip, how far his planted foot has pushed him at every 1/30 s. While a clip has such a curve, `TickStep` moves him by it
(it waits during a hit pause) and stops him 45 cm from a foe; a clip without one keeps the plain push. `BSActFeet <seconds>` writes both feet to the log, to measure sliding (`Tools/Tests/action_feet.txt`).

Ground circles: every skill whose `how` is `ground` or `burst` (`IsPlacing`, `FindPlace`). The ring is the effect row `aim_ground`.

## Great fights (100 against 100)

| Rule | Where |
| --- | --- |
| An area strikes at most 5 foes, 3 if it stuns or roots; a heal or a shout reaches at most 5 friends | `max_targets`, `allies` in a skill's fields; the script caps them |
| A stun lasts at most 1.5 s, a root 2 s | the script caps them |
| Each further hold on the same hero within 15 s lasts half as long; after the third none takes for 5 s | `TakeHoldShare` in `BSCombatComponent.cpp` |
| Zones of the same kind do not add up | `GroundBeats` in `BSCombatSubsystem.cpp` |
| Areas are never critical | `ShapeHit` in `BSActionSubsystem.cpp` |
| Grit: no stagger, but all of the damage | `grit` in a skill's fields; every melee heavy has it until it lands |

## Turning it off

Set `bActionCombat=False` under `[/Script/BrokenSky.BSActionSubsystem]` in `game/Config/DefaultGame.ini`, or type
`BSAction 0` in the console (`BSAction 1` turns it on again).

## Test

`pwsh -File Tools/run_game.ps1 -Test Tools/Tests/action_combat.txt -TimeoutSeconds 540` from `game/`. The weapons added since have a
short test each, `action_kit_spear`, `_greatsword`, `_musket`, `_katana`, `_fists` and `_fire_staff`. The melee chains have
`action_chain_<weapon>`, and `action_chain_all` for all of them in one run (one window only: they are timed to the blow). `action_rules` tests the rules for great fights. `action_moving` strikes on the run and
puts circles on the ground. In a script `BSAct skill 1` casts at once, `BSAct key 1` is the key itself. Test scripts start in
the old combat unless they say `BSAction 1`.
