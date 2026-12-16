# How it was made

Someone standing in Dawnglade should be able to see Highcrown, ride all the way up to it and recognise the way home from the air. That was a useful test of the whole project. It took a landscape to make the city visible, a road and a mount to get there, people to give the journey a purpose, and a glider to close the loop.

[The original brief](../wiki/pages/brief.html) · [The journey in pictures](../wiki/pages/story.html) · [Windows builds](../wiki/pages/builds.html)

## The first run, 15–23 November 2026

A painted view set the colours and a plan fixed the geography. The team chose Unreal Engine 5.9 and a third-person camera. The first version was deliberately single player. Other adventurers would move through the world, fight, talk and leave. Their lines were written in advance. Playing the game would require no language model.

Claude Fable 5.2 and Opus 5.5 worked in parallel on separate parts of the game. One integration team controlled the editor. Other teams supplied C++, art, animation and data. A runner applied changes and recorded play. GPT-6.2 Astra reviewed results and later took on bounded implementation work. People chose the direction and played successive builds.

### 15–16 November · Make the road playable

The terrain team shaped the rift, river and high ground. The village and city teams built the ends of the road. Character artists worked from silhouettes and fitted the bodies to a shared skeleton. The animation team checked motion in Blender before importing it. The game team wired up the controller, camera, mount and other adventurers.

At about 1.07 billion tokens, [Build 1](../wiki/pages/builds-1.html) opened in Dawnglade. A Light Elf could ride the Riftway to the gate. It was already possible to find mistakes that a still picture hid. A horse could sink at the foot of a stair. Moving the camera and looking at the feet became part of the test.

### 17–21 November · Give the rider a reason to stop

Designers linked quests to the people along the road. Combat and progression teams made enemies, class skills, trainers, traders and the bag work together. The interface team gave these systems windows, icons and feedback. Audio followed the terrain, from footsteps and hoofbeats to a bed of water at the mill. The crowd had places to go and actions to perform.

[Build 2](../wiki/pages/builds-2.html) reached Windows on 21 November at about 4.72 billion tokens. Its ten hero bodies, five classes, sixteen quests, eighty simulated adventurers and six mounts made a complete trip possible. Create a hero, train, fight, ride, swim, then glide from the plateau.

The extra combinations exposed problems a single model concealed. Clothes crossed bodies in motion. A pose made for one tail could fail on another. The team played the same moves on different bodies and compared poses from more than one angle.

### 22–23 November · See the whole game

The meter passed ten billion at 13:38 UTC on 22 November. Work continued on water, stone, sky, effects, portraits and menus. Build 3 was packaged at 02:13 UTC on 23 November. Playing it revealed a weak introduction. The loading pictures still showed an older, overexposed world. By 08:27, [Build 3.1](../wiki/pages/builds-3.html) had a live title view, a hero stage, revised windows and a gallop.

The first run recorded **12,664,000,162 tokens** across **7 days, 19 hours and 57 minutes** from first response to last. Its usage summary counts **64.2 active hours** within that span. The development log contains **279 milestones** started on those dates. A milestone could record a fault, a trial or a finished change. Tokens include input, cache activity and output.

## The second stage, from 30 November 2026

The game, its documentation and source material came together in one repository. People now chose tasks individually and checked the results in play. The cumulative target became 50 billion tokens. The team preserved views from 3.1 and repeated them at the same locations. The most useful comparisons often lasted a few seconds, long enough to see a boot slide or a rider lose the reins.

### 30 November–4 December · Make changes comparable

The foundations team separated work on performance, capture, interface and gameplay. It moved away from casts that tied systems to concrete classes. The interface team put the string tables into packaged builds and improved map and menu behaviour. The effects team moved skills and creature abilities into Niagara. Lighting and environment work changed the woods, shade and graphics settings.

The original single-player decision changed on 1 December. On 2 December two clients could see one another on a dedicated server. By 4 December the network team had packaged a server and a client and begun giving the server authority over combat and inventories. The important question for a test became whether two people saw the same outcome.

| Build | Date in UTC | What someone could check |
|---|---|---|
| 3.2 | 1 Dec | Packaged text tables |
| 3.3 | 2 Dec | Skill effects, woods, shade and graphics settings |
| 3.4 | 4 Dec | Equipment, boards, village activity and interface changes |

### 5–9 December · Give the world more to do

The [world team](../wiki/pages/stage-2-world.html) added hamlets and travel routes. The [quest team](../wiki/pages/stage-2-quests.html) gave the new places errands and deliveries. The hidden demon quest got its own stones, encounter and reward. The [equipment team](../wiki/pages/stage-2-items.html) fitted modular armour to twelve bodies, including the War Pigs. The animation and effects teams checked the same gear in a fight, in the saddle and during a fall.

On 9 December, build 3.5 brought the new bodies, armour, rune stones and fast travel together. It also exposed the cost of keeping the world level separately. A builder had changed one copy of the level while the package used another. Tibbet’s Croft, a bedroll and Split Rock were absent. Restoring the sites and correcting the landing in First Wind produced 3.5.1 the same morning. A check comparing the layouts with the actual level followed. Build 3.6 added quest testing tools and lightweight clients for server tests.

A separate problem survived an apparently successful trainer test. The checks had passed, but a picture showed an internal identifier in the learned-skill message and a cut-off button. The test needed to read what the interface showed. Counting successful actions alone had missed the problem.

The first 65 finished tasks in the second-stage tally through **9 December, 01:55 UTC** account for **604 hours of agent work** across ten areas. Several teams worked at once, so those hours overlap.

### 10–12 December · Revisit the route

The landscape team filled empty ground, varied the trees and corrected paths. The lighting team tuned a fixed sky, local lamps and fog, then checked detail on a hero standing in shade. The animation team gave the bodies distinct walks and runs and worked on the timing of all six mounts. The interface team added illustrated title and loading views, a larger pack and clearer equipment feedback.

The online team extended shared play to parties, more quests, chat and seats. It also encountered a less visible problem. A bush or rock could block movement on one machine and leave a clear path on another. Clients began comparing obstacle data with the server and replacing differing groups. The accounts team tested names, realms, entry tickets and versioned saves separately. The [server guide](../wiki/pages/tech-online.html) distinguishes local tests from a hosted service.

The 12 December packages served different purposes. Build 3.7 gave the comparison team a reference. Build 3.8 added a recording panel, opening views and lore cards. Build 3.9 let a player change heroes and mounts in place, preview gear and test fall damage. That made it possible to compare the same action on the same stretch of ground.

### 12–13 December · Check the map against the ground

Build 3.10 reached Windows at 22:45 UTC on 12 December. It brought painted portraits, a larger bag, trails at the glider’s wingtips and a line to the next quest objective. The route followed the new roads while the map underneath still showed earlier terrain. A player could follow the right directions across a picture of the wrong bend in a river.

The team used the revised terrain for both map views and checked that the game and the map used the same inputs. [Build 3.11](../wiki/pages/builds-3.html) was packaged at 00:02 UTC on 13 December with the updated maps, class abilities, combat reactions and timed effects on the interface.

In the packaged check a War Pig Knight took the first quest at the gate and finished it with Maera. The script reached the end and saved all 20 pictures. The runner still returned an error. Both 3.10 and 3.11 logged a loss of precision in a graphics transform and a matrix inversion error during startup. Those faults were open when 3.11 was packaged.

### 13–15 December · Meet someone on a realm

The title gained an account. A player could register, confirm the address with a code sent by mail, make a hero and enter a realm. On 13 December two Windows clients did this with a Linux server, saw each other in the valley and exchanged a greeting. One left and came back to the same saved hero. A client from a different build was turned away before it could enter.

The online team then compared the first two hours of a new hero in single player and on a server. The server saved quests, the bag and the place where a hero left. Simulated adventurers could fill an empty place in a party. The line between the game and its realm was encrypted. On 14 December a hero stopped walking on after a key was let go, the pause menu asked before quitting and the icons over people and things stopped following an animation. A day later the hero’s hands reached for the herb, the lamp or the rune stone in use.

[Build 3.14](../wiki/pages/builds-3.html) was packaged at 17:15 UTC on 15 December. The game in this snapshot follows that package. It made a public game without the development panel, test scripts and cheats, and a dedicated server of the same build. Its title screen still reads Version 3.13. In the packaged check a new War Pig Knight started at the title, took the first quest and stood for a minute in Dawnglade. The server let in a client of the same build and refused one of another build. The game plays alone without an account. A second package of the same build carries the address of an accounts service. The address is outside this source, where the setting is empty.

## Reading the numbers

The project meter read **46,614,034,447 tokens** on 13 December 2026 at 08:14 UTC. The increase since the first run was **33,950,034,285**. This is the last saved reading in this edition. Work after that reading is outside the count.

The task index lists **175 completed second-stage tasks** through 15 December 2026 at 22:00 UTC. Task counts and meter readings have independent cutoffs. The earlier milestone count uses a different unit.

| Area | Finished tasks |
|---|---:|
| Foundations | 15 |
| Lighting and appearance | 19 |
| World | 8 |
| Effects | 7 |
| Quests | 17 |
| Items and combat | 8 |
| Interface | 15 |
| Animation | 15 |
| Online | 64 |
| Release | 7 |

The stage chapters group the changes by subject. Start with [how changes were compared](../wiki/pages/stage-2-groundwork.html), [the light](../wiki/pages/stage-2-look.html), [heroes in motion](../wiki/pages/stage-2-animation.html) or [the shared valley](../wiki/pages/stage-2-online.html). The [film gallery](../wiki/pages/films.html) shows the results in play.

## Names in the comments

A **lane** was a team’s area of work, often with its own branch and editor. A short name and number identified a task. A later task could change an earlier decision, so a comment explains the code as it stood at that step. Use this index to read the references in code, data and tests.

| Task | What changed |
|---|---|
| `acc-001` | Expanded the range of accessories and their rewards. |
| `ai-001` | Made the stable animals active and let a player earn a mount by feeding it. |
| `anim-001` | Corrected how a hero draws a staff or bow and reacts to hits in the saddle. |
| `armour-001` | Built modular bodies and fitted armour and cloaks behind a development switch. |
| `armour-002` | Prepared the clothing and equipment rules for switching to the modular bodies. |
| `armour-light-001` | Turned armour pieces into items, stocked traders and dressed simulated adventurers. |
| `armour-light-002` | Positioned carried equipment over a cloak and tested fights in the new armour. |
| `armour-light-003` | Refined the clearance between equipment and the back of a moving cloak. |
| `armour-swap-001` | Enabled the modular bodies and replaced each covered part when armour goes on. |
| `armour-swap-fx-001` | Updated the solo demon fights to test the new equipment. |
| `armour-swap-light-001` | Migrated old inventories and checked replacement items, payouts and icons. |
| `armour-swap-light-002` | Checked the armour offered for sale by Orelle after the change. |
| `astra-land-001` | Reworked the woods, hills and crossings. |
| `astra-look-001` | Revised details of the world and interface, including crowded paddock markers. |
| `bag-001` | Showed item quality on icons and clarified who pays a delivery reward. |
| `board-001` | Introduced notice boards for hunting, gathering and carrying goods. |
| `board-002` | Allowed all three notices to be taken together. |
| `build-002` | Checked that a new hero could see the first board’s name and quest marker. |
| `castle-dust-002` | Checked the castle dust against the wall and the grass below it. |
| `chars-update-001` | Updated hero textures and the War Pig model. |
| `chars-update-002` | Fitted collars around the back of the male War Pig’s neck. |
| `combat-001` | Kept attacks going as the hero moved and turned. |
| `controls-001` | Added key bindings, mouse sensitivity and vertical inversion. |
| `demon-001` | Built the hidden encounter, its five stones, arena and reward. |
| `demon-stones-001` | Tripled the size of the five stones. |
| `design-001` | Planned skill trees, equipment and the creatures for levels one to ten. |
| `devpanel-001` | Added developer controls for visiting locations and checking gameplay. |
| `draconid-texture-001` | Adjusted texture quality settings to keep the Draconid detailed in a crowd. |
| `dreamer-001` | Added the Dreamer, dreambloom flowers and the draught. |
| `firstwind-001` | Marked and checked the landing area in First Wind. |
| `fx-001` | Developed combat effects for the Knight, Archer and Skirmisher. |
| `fx-002` | Revised effects, sounds, target feedback and the stability of nameplates. |
| `fx-003` | Replaced the beacon’s beam with a watching eye. |
| `fx-polish-001` | Enriched skill effects and measured particle counts during combat. |
| `fx-tour-stop8-001` | Taught the tour check to recognise a boss already beaten by the party. |
| `ground-001` | Matched the colours of a skill, its effects and the states it applies. |
| `hero-screen-001` | Staged a new hero against a painted backdrop for each race and revised icons. |
| `hero-screen-002` | Repainted the backdrops and adjusted how the stage presents them. |
| `hud-001` | Corrected world markers and added a way back to the village from the pause menu. |
| `icons-001` | Redrew the icons over people and things and the signs on both maps, and kept them still while a body moves. |
| `items-001` | Revised item tips, guilds, the emote wheel and service markers. |
| `lang-001` | Built game text tables into the Windows package. |
| `lang-002` | Extended language selection, translated the game and checked font coverage. |
| `lap-001` | Set five riding gates around the Barley Field. |
| `levelfix-001` | Checked that the packaged world contains each intended site. |
| `light-001` | Adjusted shadows and lighting quality, including the low preset. |
| `light-002` | Lifted deep shade so details remain visible. |
| `light-003` | Filled the woods and kept distant trees visible. |
| `light-004` | Revised contrast, paths, wheel ruts, water and bridge approaches. |
| `light-005` | Dressed village squares, placed lamps and thinned parts of the woods. |
| `light-006` | Balanced outdoor light with room lighting and local lamps. |
| `light-007` | Kept firelight near its source and softened moving cloud shadows. |
| `light-008` | Corrected routes through Highcrown and access to camps and gates. |
| `light-009` | Shaped the world boundary and two paths up the southern cliff. |
| `light-look-001` | Set the sky and the fixed lighting of the valley. |
| `online-001` | Connected two heroes to a local dedicated server. |
| `online-003` | Moved gameplay requests and shared rule decisions to the server. |
| `online-a-001` | Extended online quest play and checked visibility for ranged attacks. |
| `paddock-fence-001` | Connected the gate to the paddock fence. |
| `pig-fall-001` | Kept the sword away from a falling War Pig’s face. |
| `pig-fall-002` | Checked the shared death animation on every body and adjusted the fall. |
| `pig-fall-003` | Hid selected hand equipment during the part of the fall with no room for it. |
| `placenames-001` | Adjusted how location names appear and wrap on screen. |
| `polish-001` | Added small hamlet quests, escort animals and work for the hunter. |
| `polish-002` | Refined the looking gesture, creature voices and other details of play. |
| `quests-002` | Added Granny Tibbet’s chores, the barking dog and the treasure hunt. |
| `runes-001` | Added stones that grant a blessing when touched. |
| `server-004` | Let simulated adventurers form a party for the Dark Beacon. |
| `server-005` | Tested performance with ten adventurers casting at once. |
| `server-006` | Measured graphics presets and proposed default settings. |
| `server-007` | Put graphics options in the settings window. |
| `sfx-001` | Added sounds for actions, combat and blessings. |
| `shields-001` | Fitted shields to the Knight’s free hand. |
| `skills-001` | Added skill trees, race abilities and mixed aiming. |
| `travel-001` | Connected signposts for fast travel. |
| `villages-001` | Connected three hamlets to the road network and gave them notice boards. |
| `weapons-001` | Equipped heroes with the project’s set of 56 weapons. |
| `weapons-002` | Varied the strength of weapons at the same level. |
| `wolf-001` | Gave the grey wolf its own body and motion. |
| `world-fill-001` | Added variety to trees, open land and the sides of roads. |
| `world-fill-repair-001` | Reconciled rocks and other obstacles when clients disagreed with the server. |
| `world-grass-001` | Added nearby grass and bushes and reduced tree density. |
