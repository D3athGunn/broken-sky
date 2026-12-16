# Editable art and sound

Start with one of these small examples. Each has a counterpart or a use in the [Unreal project](../game/Content/BrokenSky). The project opens from its imported assets. It does not run a generator at startup.

| Folder | What to try |
|---|---|
| [Interface](ui/kit/svg) | Open a button, frame or marker as vector art. Compare its [raster export](ui/kit/png). |
| [Sky](sky) | Compare the cloud formation mask with its ground shadow texture. |
| [Beacon](beacon) | Inspect the separate meshes and rune texture that form the eye. |
| [Effects](vfx) | Pair an OBJ shape with one of the texture masks used by the skill effects. |
| [Demon props](creatures/demon/props/export) | Inspect the arena and stone geometry and the marks drawn on the ground. |
| [Hero motion](characters/hero-anim/export) | Compare gliding poses with their left and right banks, or look at the swimming cycle. |
| [Creature motion](mounts) | Import [the Driftstone](mounts/driftstone/export/SK_Driftstone.fbx) and its [clips](mounts/driftstone/anim/export) on the same skeleton. Other folders provide motion tracks for the corresponding skeletons. |
| [Field recordings](audio/source/field) | Listen to the three source recordings considered for the landscape. |

Keep the distinction between a source, an exported mesh or clip and its Unreal import. To test a change, work on a copy, preserve the skeleton and scale, and inspect the imported result from the player camera. Do not overwrite unrelated packages.

The team selected documented original work and public-domain or CC0 recordings for the source examples. The game project also includes licensed type. Commercial library donors and raw generation outputs with unresolved redistribution terms are omitted. See [credits](../CREDITS.md) before reusing any material.
