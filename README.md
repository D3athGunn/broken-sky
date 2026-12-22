<div align="center">

<img src="docs/media/readme/logo.webp" alt="World Reborn Online" width="480">

<h1>World Reborn Online</h1>

**An online MMO in Unreal Engine 5.9, built on the open-source game [The Broken Sky](https://github.com/witnesstodark/broken-sky).**

[Build the project](docs/BUILDING.md) · [How the original was made](docs/HISTORY.md) · [Help out](#build-it-with-me) · [Credits](#licence-and-credits)

<img src="docs/media/readme/title.webp" alt="The title screen of World Reborn Online" width="100%">

</div>

> World Reborn Online is a fork of **World of Oldcraft: The Broken Sky** by [Stefan Vaskevich](https://www.youtube.com/@stefan_ai_3d). The world, quests, art and code come from his project. So far this version changes the name, the logo and the app icon.

You wake up in Dawnglade, a farming village at the edge of a rift. Learn to fight, find a mount and ride up to Highcrown, the city on the plateau. The fastest way back down is to jump off the wall with a glider.

- **37 quests** in one valley, from level 1 to 10
- **Six races and five classes**, with 56 weapons and armour you can swap piece by piece
- **Multiplayer** on a dedicated server, with parties, chat and guilds. You can also play alone.
- **Simulated adventurers** who quest, ride and sit in the inn next to you
- **A demon** somewhere under the rocks. Finding him is your problem.

## Where it comes from

Stefan Vaskevich made The Broken Sky with AI agents, starting in November 2026. The first version took eight days and 12.66 billion tokens. He then kept refining it, up to 49.5 billion. You can [watch his video](https://youtu.be/q_KPwp2OXBM) or [play the original on itch.io](https://witnesstodark.itch.io/the-broken-sky).

These clips from the original project flip between its two versions on the same route.

<table>
<tr>
<td width="50%"><img src="docs/media/readme/light.webp" alt="The light, before and after" width="100%"><br><b>Light.</b> You can see your own hero in the shade now.</td>
<td width="50%"><img src="docs/media/readme/road.webp" alt="The road and the woods, before and after" width="100%"><br><b>The road and the woods.</b> 8,339 trees became 26,074.</td>
</tr>
<tr>
<td><img src="docs/media/readme/water.webp" alt="The river and the rift, before and after" width="100%"><br><b>Water and the rift.</b> Real banks, and a rope bridge.</td>
<td><img src="docs/media/readme/villages.webp" alt="Three meadows that became hamlets" width="100%"><br><b>Villages.</b> Three empty meadows became hamlets with quests.</td>
</tr>
<tr>
<td><img src="docs/media/readme/heroes.webp" alt="Heroes and armour, before and after" width="100%"><br><b>Heroes.</b> 16 armour sets you can mix, even on a War Pig.</td>
<td><img src="docs/media/readme/fights.webp" alt="Fights, before and after" width="100%"><br><b>Fights.</b> Skills got new effects, so you can read what happens.</td>
</tr>
</table>

| The original | Version one | Refined |
|---|---|---|
| Tokens | 12.66 billion | 49.5 billion |
| At API prices | $6,528 | about $22,000 |
| Quests | 16 | 37 |
| Trees | 8,339 | 26,074 |
| Multiplayer | none | a real server |

[The history](docs/HISTORY.md) goes build by build.

### The art

The concept art, armour sheets, icons and painted loading screens started on Higgsfield. Most 3D models came out of Tripo and were fitted together in Blender. Every loading screen is a real place in the game, painted over a screenshot.

<img src="docs/media/readme/art.webp" alt="Game screenshots turning into painted loading screens" width="100%">

## How the original was made

1. **Somebody plays.** They send a screenshot and say what feels wrong.
2. **An agent turns that into a task** with steps, and a place in the game where the fix can be checked.
3. **Another agent builds it** in its own copy of the project, then films the spot before and after.
4. **A second model reviews** the code and the pictures.
5. **A person looks at the result** and decides.

The agents read [AGENTS.md](AGENTS.md) first. It says where things live, how to build and how to test, and it works for Claude Code, Codex and most other coding agents. Feel free to point yours at it.

## What's in here

| Folder | What you'll find |
|---|---|
| [`game/`](game) | The Unreal project: C++ in `Source`, quests and tuning in `Content/BrokenSky/Data`, six languages in `Loc` |
| [`game/Tools/`](game/Tools) | Scripts that build the game, run it and check it |
| [`server/`](server) | The accounts service and how to run a local multiplayer test |
| [`assets/`](assets) | Editable art and sound |
| [`wiki/`](wiki/index.html) | The game's own wiki. Open `wiki/index.html` from disk. |
| [`docs/`](docs) | The history and the build guide |

## Run it

There is no ready-made build of World Reborn Online yet, so you build it yourself. You need Windows, Unreal Engine 5.9, Visual Studio 2022, Python 3.11 and Git LFS.

```powershell
git clone https://github.com/D3athGunn/broken-sky.git
cd broken-sky
python game/Tools/get_assets.py
$env:BROKEN_SKY_ENGINE = "C:\Program Files\Epic Games\UE_5.9"
python game/Tools/setup.py
pwsh -File game/Tools/build.ps1
```

The clone is about 450 MB, mostly the wiki's pictures. `get_assets.py` then downloads the art, about 4.3 GB, from a separate file server and checks every file. Run it again if the connection breaks and it carries on where it stopped. The [build guide](docs/BUILDING.md) has every step, including packaging your own version.

## Build it with me

Pull requests are open. You don't have to be an engine programmer.

- **Found a bug?** Open an issue with the place, your hero and what happened. A short clip helps a lot.
- **Want a small first task?** Fix a quest hint, add a missing sound or improve a translation.
- **Have a bigger idea?** Open an issue before you start, so nobody else is building the same thing.
- **Working with an agent?** Great. Tell me which one, and play the result yourself before you send it.

[CONTRIBUTING.md](CONTRIBUTING.md) explains how to send a change and what gets checked.

## Licence and credits

World Reborn Online is based on **World of Oldcraft: The Broken Sky** by [Stefan Vaskevich](https://www.youtube.com/@stefan_ai_3d), and has been changed from the original.

- **Code:** [MIT](LICENSE), copyright Stefan Vaskevich.
- **The original's art, text and sound:** [CC BY 4.0](LICENSE-ART.md). Credit "Stefan Vaskevich, World of Oldcraft: The Broken Sky, CC BY 4.0".
- **Everything else:** some parts came from other people or services and keep their own terms. [CREDITS.md](CREDITS.md) lists them.

If you like the game, you can support the original author on [Patreon](https://www.patreon.com/Stefan3DAI).
