# Versions and the mod index

Sacred-Bild and Sacred Gear are two DLLs with two versions, each in a flat text file in the code it versions:

| Component | DLL | Version | Version file | Code that counts |
|---|---|---|---|---|
| Sacred-Bild | `ddraw.dll` | `major.minor.patch` | `src/SacredBild_version.txt` | `src/`, `CMakeLists.txt`, `CMakePresets.json`, `vcpkg.json`, `ports/`, `triplets/`, `dist/SacredBild.ini` |
| Sacred Gear | `SacredGear.dll` | `<upstream>.<revision>` | `gear/SacredGear_version.txt` | `gear/` (not `examples`, `mdk`, `dist`, `meta`) and the shared core `src/{fmt,instance,log,patch,sig}.*`, `src/mem.h` |

Test files (folders `test`, `tests`, `tools`, anything ending in `test`/`tests`, `test_*`) never count. The release workflow copies the
version file into the zip next to the DLL and names the zips `SacredBild-v<version>.zip` and `SacredGear-v<version>.zip`
(`SacredGear-v0.32.2.1.zip`; the mod manager reads versions of 2 to 4 numbers). The DLL's version resource has the same four numbers
(`cmake/VersionInfo.cmake`; the fourth is 0 for Sacred-Bild).

## Sacred Gear's version

This fork's Sacred Gear is kirides' Gear, synced from upstream, plus the fork's fixes. The Gear mods ask for kirides' version numbers
(`sacred-gear>=0.32.0`), so the version is `<upstream>.<revision>`: the kirides Gear version it is synced to, from
`gear/SacredGear_upstream.txt` (`a.b.c`), and the count of the fork's versions on that base, from 1. `0.32.2.3` is the third
Sacred-Bild+ build of kirides' Gear 0.32.2.

When an upstream Gear sync is complete, set `gear/SacredGear_upstream.txt` to that upstream version in the sync commit. The next bump
then makes the version `<upstream>.1`.

## Bumping

`tools/bump_versions.py` reads the history since the last commit that changed the version file:

- any change to the code of the component: patch (`1.2.3` to `1.2.4`)
- a commit message with `feat(<scope>)` or starting with `feat:`: minor (`1.3.0`)
- `break(<scope>)`, `feat!:` or `feat(<scope>)!:`: major (`2.0.0`)

Scopes: `gear` / `sacred-gear` for Sacred Gear, `bild` / `sacred-bild` / `ddraw` for Sacred-Bild, `feat(gear, bild)` for both. `feat:`
without a scope counts for every component the commit changed. The highest level wins.

Sacred Gear has no levels: anything pending (a change of the upstream file too) makes it `<upstream>.1` when the upstream file names another
base than the version's first three numbers, else it raises the revision (`0.32.2.1` to `0.32.2.2`), for `feat` and `break` too.

```
python tools/bump_versions.py            # show what would change
python tools/bump_versions.py --commit   # one commit per component, then refresh mod-index.json
python tools/bump_versions.py --check    # exit 1 when a bump is pending
```

Run it on `main`, not on feature branches (parallel branches would all edit the same file and conflict).

## Making sure it happens

Activate the hooks once per clone (all worktrees share it): `git config core.hooksPath .githooks`.

- `post-merge`: after a merge into `main` the bump runs and is committed automatically.
  Skip it with `SACRED_NO_BUMP=1` (agents use `tools/agent-git.ps1 <git args>`, which sets it).
- `pre-push`: pushing `main` or a `v*` tag is refused while a bump is pending or `mod-index.json` is stale (bypass: `git push --no-verify`).
- `CLAUDE.md` tells the assistant to run the script after committing on `main`.
- CI checks that `mod-index.json` matches the version files.

A pre-commit hook was left out on purpose: at that point the commit is not in the history yet, so the level cannot be derived, and bumping
on every commit would make every feature branch conflict on the version file.

## Mod index

`mod-index.json` (schema 1, see the Gear Mod Manager's `docs/ModIndex.md`) lists both DLLs as `kind: plugin` items for the manager. The
manager only downloads an exact address with its `sha256` (it skips an item with the old `download.github` form as "no usable download"),
so each item's `download.url` is a zip of one published release. After the release's zips are up, point the index at them and commit it:

```
python tools/make_mod_index.py --release-tag v<SacredBild version> --release-sha <released commit> --assets <folder with the zips>
```

That run also pins the thumbnails to the released commit and keeps the release before as an older version the manager can install.
Other runs (the bump's refresh) keep those fields, so a version bump alone does not offer an update before the files exist. The index also
follows the index of the Gear mods. Edit the item table in `tools/make_mod_index.py` for descriptions, tags or install rules.

Ids: `ddraw.dll` is `sacred-bild-plus`, so the manager never takes kirides' `sacred-bild` for it (both own `ddraw.dll`: it asks the
player to swap). Sacred Gear stays `sacred-gear`, the id every Gear mod requires. When two sources offer an id, the manager uses the
first one, and kirides' `https://github.com/kirides/sacred-bild` is its first default source: players remove it (README, Install) so
this index's Sacred Gear is the one installed.
