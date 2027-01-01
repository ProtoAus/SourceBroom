# Releasing SourceBroom

Releases are built by GitHub Actions from a version tag, never from a local build: the
Linux AppImage needs the pinned Ubuntu 22.04 (glibc 2.35) container and the Windows
build needs MSVC. A local AppImage built on a rolling distribution only runs on hosts
at least as new as that machine.

## Version tags

SourceBroom uses semantic version tags: `v0.1.0`, `v0.2.0`, `v1.0.0`, with
release candidates as `v0.2.0-RC1`. The repository also carries upstream
TrenchBroom's `v2026.1`-style tags and its old `v2.0.x`/`v2.1.x` tags; the build
ignores those (see `GET_GIT_DESCRIBE` in `cmake/Utils.cmake`), so never create a
SourceBroom tag in either format.

The version comes from `git describe`: a build of the tagged commit is exactly
`0.1.0`, a later commit reports the nearest earlier SourceBroom tag, and a tree with
no SourceBroom tag reports `0.0.0`. Only versioned packaged builds offer updates.

## Cutting a release

1. Commit and push to `main`, and wait for the **CI** workflow's `linux` and `windows`
   jobs on that commit to pass (build, run every test and package). Its two
   `release-settings` jobs build the same commit the way a tag does and save the compiled
   files. Let them finish first if you can: the tag's own build is then much shorter.
2. Edit [RELEASE_NOTES.md](RELEASE_NOTES.md) for the new version. It becomes the
   release description. Keep its capability/limitation checklist honest.
3. Tag the commit and push the tag:

   ```sh
   git tag -a v0.2.0 -m "SourceBroom 0.2.0"
   git push origin v0.2.0
   ```

   If no **CI** run appears for a push or tag (GitHub keeps Actions on a fork in a
   "disabled for forks" state until the owner enables them on the repository's
   Actions tab), start it by hand for that ref:

   ```sh
   gh workflow run ci.yml -R ProtoAus/SourceBroom --ref v0.2.0
   ```

4. CI builds both platforms again from the tag. When both pass, the **Draft release**
   job creates a draft GitHub release titled "SourceBroom 0.2.0 (alpha)" with:
   - `SourceBroom-Win64-AMD64-v0.2.0-alpha.zip`: the Windows folder (SourceBroom.exe,
     Qt and MSVC runtime DLLs, `games/`, resources and `update/install_update.bat`);
   - `SourceBroom-Linux-x86_64-v0.2.0-alpha.zip`: `SourceBroom.AppImage`;
   - an `.md5` checksum for each.

   Tags containing `-RC` are marked as pre-releases.
5. Review the draft on GitHub (download and start both builds if you can), then
   click **Publish release**. Drafts are invisible to the in-app updater; publishing
   is what makes the update available to users.

To rebuild a release, delete the draft (not the tag), then re-run the tag's CI run
from the Actions tab. If a draft for the tag still exists, the job replaces its
files instead of creating a second draft.

## How the in-app updater finds releases

`lib/TbUiLib/src/UpdateConfig.cpp` points the updater at `ProtoAus/SourceBroom`.
It lists the repository's GitHub releases, ignores drafts, ignores pre-releases
unless **Preferences → Update → Include pre-releases** is set, parses each tag with
`parseUpdateVersion`, and offers the newest release above the running version.
`chooseAsset` (`lib/TbUiLib/src/UpdateVersion.cpp`) then picks that release's
archive for the platform by name, so **keep the CPack archive names unchanged**
(`APP_PACKAGE_FILE_NAME` in `app/TrenchBroom/CMakeLists.txt`). A renamed archive
silently stops updates for every installed copy.

Installation happens when the user quits:

- **Windows:** the release zip is extracted to a temporary folder;
  `install_update.bat` deletes the files the running version installed (its list
  is written at package time), then copies the new files into the same folder.
  User files in that folder are kept. A folder the user can't write asks for
  administrator rights.
- **Linux:** the zip is extracted (with `unzip`, `bsdtar` or `python3`), the new
  `SourceBroom.AppImage` is marked executable and `install_update.sh` moves it over
  the running AppImage (`$APPIMAGE`). Builds not run as an AppImage don't update.

Updates are disabled in `--portable` mode, in builds without a SourceBroom tag, and
on Windows when the executable isn't named `SourceBroom.exe`.

## Checklist for a release-affecting change

- Archive names, the `SourceBroom.AppImage` name inside the Linux zip, the
  Windows executable name and the tag format are all part of the update contract
  with already-installed copies. Changing any of them needs a matching change in
  `UpdateConfig.cpp`/`UpdateVersion.cpp` **and** at least one release that still
  matches the old names.
- `tst_UpdateVersion.cpp` covers version parsing and asset selection; extend it when
  the naming changes.
