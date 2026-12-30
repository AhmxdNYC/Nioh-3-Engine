# Fewer files on the release page

State: the code is ready and off (`--split-files`). Nothing is published or deployed. Decided: the updater's files go on a pre-release in
this repository. The site and the new name wait for the owner's yes, together with the release.

## Why there are so many files

v2.0.29 has 58 files (57 and `SHA256SUMS.txt`). Players need two of them. The rest is there because the updater downloads each part of the
mod on its own, from an address the update list gives it.

| Who | What it fetches | How it finds it |
|---|---|---|
| Updater, 2.0.0 and later | one file per part of the mod (47 today) | addresses in the site's `updates/stable2.json` |
| Updater, 1.x | 4 `.asi`, their `.ini` and `.tsv` files | addresses in the site's `updates/stable.json` |
| Updater, 1.8.24 to 1.9.29 | `stable.json`, if the site is down | Latest release, by name. The file is not uploaded, so this fails already |
| Mod Forge, 1.9.25 and later | `Nioh3ModForge.exe`, `*full-install*.zip` | GitHub API, by name. Skips drafts and pre-releases |
| Mod Forge, shared app (not out) | also `Nioh3ModForge-Linux` | GitHub API, by name |
| Message about an update in the game | the version number only | the site's `version.json` |
| `Nioh3-Setup.exe`, `Nioh3-Setup-Linux.pyz` | nothing, all inside | |
| `tools/fastrel` | all files of the last release, to reuse them | GitHub API |

The site writes both lists from the newest release each time (`site/api/latest.py`). So the site decides where the updaters look, and the
files can move without a change on anyone's PC.

## The new page

Two releases for each version:

- `vX.Y.Z`, Latest, for players: `Nioh3-Setup.exe`, `Nioh3-Setup-Linux.pyz`, the full-install zip, `Nioh3ModForge.exe`, `SHA256SUMS.txt`.
  GitHub shows them as "Windows: ...", "Linux, Steam Deck, ROG Ally: ...", "Manual install: ...", "Only for Mod Forge's own update: ...".
- `files-vX.Y.Z`, a pre-release, for the updaters: all single files and their own `SHA256SUMS.txt`.
- `mods-latest`, a rolling pre-release for players who want **individual mods or packs** (`Nioh3-Pack-*.zip`, `Nioh3-Mod-*.zip`): built automatically by both the fast path (`tools/fastrel/package.py`) and the full path (`release/full_install_zip.py` / `release/mod_packages.py`), and synced diff-only by `release/publish_github.py` (unchanged zips keep identical SHA-256 and are neither rebuilt nor re-uploaded). Because it is a pre-release, Mod Forge skips it and the `Latest` release page stays uncluttered, while `README.md`'s direct links (`releases/download/mods-latest/...`) always serve the newest version.

For 2.0.30 the zip and `Nioh3ModForge.exe` have to be on Latest: every Mod Forge since 1.9.25 looks for them there by name. From the
version after it on, the zip has another name, see below.
The files release has to be a pre-release: Mod Forge would otherwise take it for a new version without a zip.
GitHub adds "Source code (zip)" and "(tar.gz)" to every release. That can't be turned off.

## Order

1. Put `site/api/latest.py` on the live site. It looks at `files-vX.Y.Z` first, then at `vX.Y.Z`, so today's release goes on working.
2. Check that `updates/stable2.json` answers with the header `X-Nioh3-Files-Release: 1` and still lists the same files.
3. Publish the next version with `--split-files`. It refuses while step 2 is not true. The files release goes out first, the player's release
   last, so the updaters never see a version without its files.
4. Update one old Windows install (updater and Mod Forge) before telling people.

To go back: publish the next version without `--split-files`.
Leave the old releases as they are. The site's fallback lists point at the files of 2.0.27 and 1.8.46.

Tested: a dry run with the file names of 2.0.29 gives 55 + 5 files. The changed site code gives the same two lists as the live site today.
Not tested: a real update from a split release.

## The next version is a new install

Today's updaters can't install it: it has file names they don't allow. So a last small version in the old format, **2.0.30**
(branch `feat/reinstall-notice`), tells players to download Setup and run it once. It says so in a window in Mod Forge and at the title screen
in the game, but only once a newer version is out.

What has to be true, in this order:

1. The new `site/api/latest.py` is live. It keeps `stable.json` and `stable2.json` at 2.0.30 for good (`LAST_OLD`), while `version.json` names the
   newest version. Without it the old lists break as soon as the next version is out.
2. 2.0.30 is out. It can go out days earlier: its windows stay silent until something newer exists. The more players have it, the better.
3. The next version has a number above 2.0.30. Its updater reads `updates/stable3.json`. Before the first release the live `vercel.json` needs that
   route (GH_COMMANDS.md); `tools/fastrel/sitefeed.py` refuses to deploy without it. It also makes the first list, from the old one and the
   layout of the new version. Until then the site answers there with the old list.
4. The zip for manual installation is called `Nioh3-X.Y.Z-manual-setup.zip`. Every Mod Forge up to 2.0.30 would unpack a `*full-install*.zip` over
   the old folders, but skips zips with `setup` in the name. `release/publish_github.py` refuses a newer version with a zip they would take.
5. `Nioh3ModForge.exe` may keep its name. The old Mod Forge refuses files over 32 MB with a message and goes on working.

Limits found on the way. The first two are handled in `site/api/latest.py`:

- The game reads at most 512 bytes of `version.json`. A longer one means no update message at all. The notes are now cut to fit.
- The updaters 2.0.0 to 2.0.17 refuse the whole list because of the two Jumpscare files in it. **They can't update today.** The site now leaves
  these two out; all other players keep the ones they have.
- Not fixed: the updaters 1.7.87 to 1.8.46 (all but 1.8.23, 1.8.41 and 1.8.43) refuse `stable.json` because of four data files (`.tsv`) the
  mods need today. These players get no update and no message; they have to run Setup. **The site can't tell them apart:** every 1.x updater
  asks the same address with the same name (`Nioh3Updater/1`) and no version. Without the four files, the working ones would get new mods with old tables.
  Possible outside the site, **but not recommended:** when they refuse the site's list, they load `stable.json` from the Latest release. Tried with
  the updaters of 1.7.87 and 1.8.46 in made-up folders: with a short list there they update to 2.0.29 and keep the settings; without it, nothing.
  - Every later Latest release would have to carry that file for good: schema 1, version 2.0.30, only the 4 `.asi`, `Nioh3CamKiProbe.ini` and
    `Nioh3Training_action_records.tsv`, with hashes and addresses of 2.0.30. One release without it, and they are stuck again.
    `release/publish_github.py` leaves `stable.json` out on purpose, so it and the check of the previous release would need a change too.
  - It helps little: they get the new mods with their old tables and without the loader of 2.x. They need Setup anyway.
  - It harms others: while the site is down, 1.8.47 and later 1.x updaters take the short list too, and get new mods with old tables. Today they
    change nothing then and work again later.

## Other way

A second repository only for updater files gives an even cleaner list of releases. Mod Forge doesn't care, the site would need one more
constant. It costs a second place to keep alive for as long as anyone uses it. Not worth it unless the pre-releases bother people.

## Renaming the repository

**Safe for existing installs.** Nothing has to ship first.

GitHub sends the web page, issues, releases, downloads, the API and git from the old name to the new one. It does not do that for project
Pages (we have none) or for Actions that others use from this repository (we have none).

Checked on a repository that was really renamed: page, latest release, file download and API answer 301; raw files, git and badges work.
The download code of the updaters 1.8.24, 1.9.29 and 2.0.29, the site's code and .NET Framework (Mod Forge) all follow it.
Mod Forge only accepts downloads from `github.com/AhmxdNYC/`. The owner stays the same, so that check passes.

Never do this afterwards:

- make a repository or fork called `Nioh-3-Engine` in this account: all redirects stop, and with them the updates of old installs;
- rename the account or move the repository to another one: Mod Forge would refuse its downloads;
- rename the repository that receives the reports at the same time: the site sends reports there, and that kind of request does not follow a redirect.

Change these to the new name in the first version after it (nothing breaks if one is late):

| Place | Files |
|---|---|
| Mod Forge | `launcher/shrine/App.cs`, `Program.cs`, `ToolsView.cs`; `launcher/forge-core/UpdateCheck.cs`, `ViewShell.cs`, `ViewUpdates.cs` |
| Updater (text only) | `tools/updater/updater.py` |
| Site | `site/api/latest.py`, `site/api/crash.py`, `site/feedback-api/report_api.py`, links in the live `index.html` |
| Publishing | `release/publish_github.py`, `full_install_zip.py`, `pack_mod_forge.py`; `tools/fastrel/fastrel.py`, `sitefeed.py`; `tools/gen_patch_notes.py`, `tools/gen_ini_defaults.py` |
| File details | `mod/shared/nioh3_version.rc`, `mod/tools/menu/menu.rc` |
| Examples and docs | `examples/update-check/`, `README.md`, `release/FIRST_TIME_INSTALL.md`, `tools/testhub/README.md`, comment in `.github/workflows/linux-forge-native.yml` |
| Tests | `release/test_publish_github.py`, `tools/fastrel/test_release.py`, `launcher/forge-core-tests`, `launcher/forge-app/tests` |

The game loader and the mods name only the site. The badges use the name GitHub gives the workflow.
Released versions with the old name inside: Mod Forge 1.9.25 to 2.0.29, updaters 1.8.24 to 1.9.29 (fallback) and 2.0.15 and later (text).
