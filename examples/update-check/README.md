# Update check for other tools

Want your app or mod manager to show "Nioh 3 Engine update available"? Ask GitHub for the newest release
and compare its version to the one the player has. No key, no account, no server of your own.

## Where to ask

1. GitHub releases API (main source):
   `GET https://api.github.com/repos/AhmxdNYC/Nioh-3-Engine-Mod-Forge/releases/latest`
   - `tag_name`: version, like `v1.9.1`
   - `published_at`: release time (UTC)
   - `body`: release notes (Markdown); the first plain line is a one-sentence summary
   - `html_url`: release page for the player to open
2. Mirror (use when GitHub fails): `GET https://nioh3-mod-feedback.vercel.app/version.json`
   returns `{"version": "1.9.1", "url": "...", "notes": "..."}`. It is built from the same GitHub release
   and shows a new release within about 15 minutes.

Drafts and pre-releases never appear as "latest", so you only see real public releases.

## Be polite

- Check once when your app starts, or at most once every 10 minutes. GitHub allows 60 requests per hour
  per IP address without a key.
- Send a `User-Agent` header (GitHub refuses requests without one).
- Optional: keep the `ETag` reply header and send it back as `If-None-Match`; an unchanged answer is then
  `304` and does not use up the limit.
- Compare versions as numbers: `1.8.100` is newer than `1.8.99`.

## Ready-made examples

| File | Needs | Run |
|---|---|---|
| `check_update.py` | Python 3.8+, no packages | `python check_update.py 1.8.98` |
| `check_update.js` | Node 18+, no packages | `node check_update.js 1.8.98` |

Both print `update: yes` or `update: no`, the newest version, its date, the link and a one-line summary.
Exit code: `0` no update, `10` update available, `2` could not check. They try GitHub first, then the mirror.

Example output:

```
update: yes
latest: v1.9.1  (you have v1.8.98)
released: 2026-12-13T02:18:27Z
link: https://github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge/releases/tag/v1.9.1
notes: The enemy AI log added in v1.9.0 now has a size limit and no longer writes from the game's AI thread.
source: github
```

## Players in mainland China

GitHub usually works there but can be slow or drop out, and `*.vercel.app` is often blocked. Use a short
timeout (5-10 s), try both sources, and if both fail just skip the check quietly; never block your app on it.
