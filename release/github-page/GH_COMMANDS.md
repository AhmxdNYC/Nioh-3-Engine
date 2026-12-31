# Commands for the GitHub page: NOT RUN

Each one changes the public page at once. Run them one by one, only after the owner said yes.

## Description, link and topics

Now: "Nioh 3 PC: open-source engine fixes, a boss rematch mod, and a symbol database for decompiling the game (Steam v2.02)", no link.

```sh
gh repo edit AhmxdNYC/Nioh-3-Engine \
  --description "Nioh 3 mods for PC and a mod manager: boss practice, boss rush, combat meters, outfits, performance fixes. Windows, Linux, Steam Deck, ROG Ally." \
  --homepage "https://nioh3-mod-feedback.vercel.app" \
  --add-topic nioh3,nioh-3,nioh,nioh3-mods,mod-manager,mod-loader,game-mods,pc-gaming,performance,save-manager,boss-rush,training-mode,steam-deck,rog-ally,linux-gaming,proton
```

The topics `modding`, `reverse-engineering`, `ghidra` and `decompilation` stay. That makes 20, GitHub's limit; `nioh3` is there already.
No "stutter fix", though people search for it: `docs/BENCHMARKS.md` takes back our old stutter numbers. Add it when a test shows it.

Check: `gh repo view AhmxdNYC/Nioh-3-Engine --json description,homepageUrl,repositoryTopics`

## Social preview picture

Only on the web: Settings > General > Social preview > Edit > Upload `docs/images/social-preview.png` (1280 x 640).

## Title of the site

In the live `index.html` (now "Nioh 3 Engine Fix & Training Mod: Feedback"):

```html
<title>Nioh 3 Engine / Mod Forge: report a problem</title>
<meta name="description" content="Send a bug report or an idea for the Nioh 3 Engine mods and Mod Forge, the Nioh 3 mod manager for PC.">
```

## Rename the repository (only if the owner wants it)

Read "Renaming the repository" in [DOWNLOADS.md](DOWNLOADS.md) first. A repository name can't have spaces or a slash.

```sh
gh api repos/AhmxdNYC/Nioh-3-Engine-Mod-Forge    # must say Not Found (404): the name is free
gh repo rename Nioh-3-Engine-Mod-Forge -R AhmxdNYC/Nioh-3-Engine
git remote set-url public https://github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge.git
```

Check that the old addresses still work:

```sh
curl -sIL https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest/download/Nioh3-Setup.exe | grep -i "^HTTP"    # last line 200
curl -sL https://api.github.com/repos/AhmxdNYC/Nioh-3-Engine/releases/latest | grep tag_name
curl -s https://nioh3-mod-feedback.vercel.app/updates/stable2.json | grep '"version"'
```

Then check for updates once in an installed Mod Forge. If something is wrong, rename it back: that works the same way.

Never make a repository or fork called `Nioh-3-Engine` again. That ends the redirects and the updates of old installs.

## The site

Source: the folder of the live site, not in this repository.

The repair for the updaters of 2.0.0 to 2.0.17 can go out alone and first: branch `fix/site-update-list`, steps and rollback in its
`site/UPDATE_LIST_FIX.md`. The rest below is for 2.0.30: do it before 2.0.30 goes out.

```sh
cp site/api/latest.py <site>/api/latest.py
# <site>/vercel.json, in "rewrites": { "source": "/updates/stable3.json", "destination": "/api/latest?kind=stable3" }
cd <site> && npx vercel deploy --prod
```

Check (the lists must be the same as before, only without the two Jumpscare files):

```sh
curl -sI https://nioh3-mod-feedback.vercel.app/updates/stable2.json | grep -i x-nioh3-files-release    # 1
curl -s https://nioh3-mod-feedback.vercel.app/updates/stable2.json | grep -c '"name"'                   # 45
curl -s https://nioh3-mod-feedback.vercel.app/version.json | wc -c                                      # 511 or less
```

`updates/stable3.json` answers with the same list as `stable2.json` until the first version after 2.0.30 is out.

To go back: put the old `latest.py` in its place and deploy again.

## Files that must be public together with the README

The README and the developer pages link to them. None of them is public today, so publish them in the same push.

Checked against [PUBLIC_EXCLUSIONS.md](../../PUBLIC_EXCLUSIONS.md): names, user folders, Steam ids, keys, drive paths, game files, decompiler
output, logs.

| Path | Files | Result |
|---|---|---|
| `tools/arch` | 20 | clean. `snapshots/` holds only names and counts of our own code |
| `tools/README-tools.md` | 1 | clean |
| `mod/tools` | 471 | clean since `fix/public-comments` e839026dd, which is in try/170. No game files. `testkit/tests/data/*.jsonl` is a short test input |
| `docs/fix-audit.md` | 1 | clean |
| `docs/loading-ideas.md` | 1 | clean |
| `docs/perf-ideas.md` | 1 | clean |
| `docs/PERFORMANCE_CHANGES.md`, `docs/NIOH_3_PERFORMANCE.md`, `docs/WHY_NIOH_RUNS_BADLY.md` (a pointer), `docs/dev`, `docs/perf-charts`, `docs/perf-data`, `tools/perf-charts` | | no paths or names; the text points to private notes by file name |
| `docs/fps-gpu.md`, `docs/fps-threads.md`, `docs/perf-ideas-pc2.md`, `docs/stutter-ideas.md`, `docs/BUILDING.md` | 5 | no paths or names |
| `docs/engineer`: `ARCH-TOOL.md`, `MOD-COMBOS.md`, `FORGE-LINUX-PARITY.md`, `game-call-alignment.md`, `return-object.md`, `save-library.md` | 6 | no paths or names |
| `mod/shared/abi`, `docs/images` | | needed by the links |
| the source of the mods and of Mod Forge themselves | | the README says all source code is there: publish the source of the released version with it |

This search finds paths, not meaning: read `mod/tools` once more before publishing. Take the versions in try/170 or later.


## A release with few files

See [DOWNLOADS.md](DOWNLOADS.md): site first, then

```sh
py -B release/publish_github.py --dir <folder> --tag vX.Y.Z --notes <file> --split-files --dry-run
```
