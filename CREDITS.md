# Credits and source material

World of Oldcraft: The Broken Sky is by Stefan Vaskevich, made with AI agents. People set the direction, played the builds, supplied art and revised the results. [How it was made](docs/HISTORY.md) follows the work from the first vista to the shared world tests.

The code is under the [MIT licence](LICENSE), the project's own art, text and sound under [CC BY 4.0](LICENSE-ART.md). The source notices below apply to their respective materials. Inclusion in a game or an illustration does not establish permission to redistribute a standalone asset.

## Engine and software

The [project descriptor](game/BrokenSky.uproject) selects Unreal Engine 5.9 from Epic Games. It enables Niagara, StateTree, GameplayStateTree, Control Rig, IK Rig and PCG, plus Model Context Protocol, All Toolsets, Python Script Plugin, Editor Scripting Utilities and Modeling Tools Editor Mode for the editor. Engine basic shapes such as the cube and cylinder are referenced by path. The engine and its plugins come from the developer’s installation under the Unreal Engine EULA. No engine distribution is included.

The team made and checked models and motion in Blender. FFmpeg was used for sound preparation and video. The language checks use fontTools. The [accounts service](server/README.md) installs PostgreSQL and [Psycopg](server/accounts/requirements.txt) separately. Those programs retain their own terms. Their binaries are outside this tree.

## Type

The project records the following typefaces under the SIL Open Font License 1.1. The copyright and licence notices travel with the font files.

| Family | Use | Notice |
|---|---|---|
| Alegreya Sans | Interface text | [Alegreya Sans Project Authors](game/SourceArt/UI/Fonts/AlegreyaSans-OFL.txt) |
| Cinzel | Headings, title and guide | [Cinzel Project Authors](game/SourceArt/UI/Fonts/Cinzel-OFL.txt) and [guide notice](wiki/fonts/OFL.txt) |
| Cormorant SC | Interface display type | [Cormorant Project Authors](game/SourceArt/UI/Fonts/CormorantSC-OFL.txt) |
| Noto Sans SC and JP | Regular and Bold subsets of Noto CJK 2.004 by Adobe and Google | [Noto CJK notice](game/SourceArt/UI/Fonts/NotoSansCJK-OFL.txt) |

## Field recordings

These three original recordings come from Wikimedia Commons. Each source page carries its creator credit and rights statement. The project records the creek as the source of the mill stream in Dawnglade. The other two were listening candidates.

| Recording | Terms recorded | Source file |
|---|---|---|
| [Forest lawn creek](https://commons.wikimedia.org/wiki/File:Forest_lawn_creek.ogg) | Public domain | [Creek](assets/audio/source/field/field-creek.ogg) |
| [Evening in Waidachswald](https://commons.wikimedia.org/wiki/File:Waidachswald_Oberschefflenz_Abend_20250616_2005.ogg) | CC0 1.0 | [Forest evening](assets/audio/source/field/field-forest-evening.ogg) |
| [Dawn chorus in Shipton Gorge](https://commons.wikimedia.org/wiki/File:Dawnchorus-uk.ogg) | Public domain | [Dawn chorus](assets/audio/source/field/field-dawn-chorus.ogg) |

## Motion and models

The project used Adobe Mixamo animations as donors for hero movement, combat, sitting, gestures and a reclining pose. The animation team adapted the motion to the hero skeleton in Blender. The recorded terms cover use in games.

The sword-and-shield light attacks and the fists' hook of the action combat come from the [Universal Animation Library 2](https://quaternius.itch.io/universal-animation-library-2) by Quaternius, CC0 1.0, fitted to the hero skeleton. The donor downloads and editable derivatives of those clips are omitted. The corresponding game animations remain in Unreal content. The [editable motion examples](assets/README.md) use project-authored poses and gait curves.

Artists supplied or refined character bodies, clothing, shields, equipment, creatures and their materials. The production records also identify the following services. They document generation and processing, without a general grant to pass on raw files.

| Service | Contribution recorded |
|---|---|
| Higgsfield | Concept art, icons, portraits, logo studies and textures using Seedream, GPT Image, Nano Banana and Ideogram. Some model studies used Tripo P2. |
| fal.ai | Image creation and edits with Seedream, GPT Image and Nano Banana. Patina materials, Marigold and Depth Anything depth processing, EVF-SAM masks and Tripo model generation. |
| Tripo | Character, creature, prop and equipment meshes and maps using H3.1, P2 and the text-to-model service. Some jobs ran through fal.ai or Higgsfield. |
| Hyper3D | Rodin automatic rigging for selected models. The team adjusted skeletons and deformation for play. |
| OpenAI | Image generation for War Pig medallions on the hero screen. |
| ElevenLabs through fal.ai | Sound effects and music candidates. |
| Stability AI and Sonilo through fal.ai | Stable Audio 3 and Sonilo sound and ambience candidates. |
| Google and Mureka through fal.ai | Lyria and Mureka instrumental music candidates. |

Some studies were replaced before release. The guide contains pictures of the game, illustrated studies and compressed previews. Their presence is for documentation. Check the rights of the underlying work before extracting or reusing any material.
