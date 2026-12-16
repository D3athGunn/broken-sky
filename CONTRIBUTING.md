# Contributing to The Broken Sky

If an errand fails after you leave a party, tell us which errand, which step and whether you were the host or a client. A small example we can play is often the most useful part of a contribution.

We welcome bug reports, fixes, performance measurements, accessibility improvements, translations, art with clear provenance and corrections to the [guide](wiki/index.html). Discuss a new system or a change to the world layout first so other work can build on it.

## Send a change

1. Fork the project, [build it](README.md) and start a branch from the current default branch. For example, run `git switch -c fix/quest-tracker`.
2. Reproduce the problem before editing. Write down the starting location, hero, intended result and observed result. Use a fresh test save.
3. Make one coherent change. Include its tests and any documentation the next contributor will need. Check `git status --short`, `git diff --check` and `git lfs status`. After pulling new art, run `python game/Tools/get_assets.py` again. Stage only the files you meant to change.
4. Commit, push to your fork and open a pull request. Say what changed, why, which build you tried and what remains untested. For a visible change include matching views from the player camera. For movement, a short clip helps. Leave private paths, personal information and local saves out of examples.

## Code and data

- Follow the surrounding C++ style and Unreal naming conventions. Put gameplay in [Source/BrokenSky](game/Source/BrokenSky). Keep references and tuning in data, assets and settings. Use centimetres, seconds and degrees for the corresponding quantities.
- Prefer an interface, component or typed engine accessor to a dependency on another game class. Avoid Blueprint Cast nodes and cross-system C++ casts.
- Pass the acting hero into rules. The server checks requests and changes authoritative state. Keep personal quest changes local to the appropriate player. Preserve single player.
- Keep development commands behind the public-build guard. Do not place credentials or personal data in logs, test fixtures or configuration.

## Text and tests

Use plain English in code comments and documentation. Write player text with the game’s string-table helpers, including named placeholders. Update the corresponding entries in every shipped folder in [Loc](game/Loc). Respect each glossary. Leave space for a longer translation in the interface.

After changing text, install `fonttools` in your Python environment and use the following commands with the engine path set as in the [setup guide](README.md).

```powershell
python game/Tools/Loc/loc.py check --strict
python game/Tools/Loc/loc.py build
python game/Tools/Lang/lang_check.py --strict
```

Rebuild affected targets and run the [smoke and feature scenarios](game/Tools/Tests/README.md). Check every requested picture and any reported errors. Exercise shared rules with two clients, first on a clean connection and then with delay and packet loss. When editing the wiki, test the changed article and navigation from disk and make sure the search still finds it.

## Art and large files

Use [Git LFS attributes](.gitattributes) and the [Unreal rules](game/.gitattributes). The [small motion examples](assets/.gitattributes) travel in Git. Check with `git check-attr filter -- path/to/file` before adding a binary. Keep ordinary Git blobs below 50 MB. Coordinate binary edits before opening the same Unreal asset in two branches. A binary conflict can require redoing the work.

Keep `L_Zone.umap` out of Git. Propose level changes separately with reproducible steps and pictures. Do not commit generated builds, caches, editor settings, recordings, account data or database backups.

For an asset, tell us who made it, what it was derived from, how it was edited and what permits redistribution of the source. Review the [credits](CREDITS.md). By sending a change you agree that code is published under the [MIT licence](LICENSE) and art, text and sound under [CC BY 4.0](LICENSE-ART.md), with your name in the history.
