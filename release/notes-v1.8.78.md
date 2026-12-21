# v1.8.78

Hotfix: sending a bug report works again. Everything from v1.8.77 is included.

- Fixed: bug reports could not be sent in v1.8.77 (too big for the report site)

Details:

- **Report send fix:** v1.8.77 added the key log lines as extra report events, so a report could carry more than the 200 events the report site accepts, and the site refused it (HTTP 400). The key log lines now go in the report text, the log tails share one 200-event limit, and the game snapshot is capped at 220 KB. No new setting.

Everything from v1.8.77 and earlier is included.

For a fresh installation use Nioh3-Setup.exe, Nioh3-Setup-Linux.pyz, or the full-install ZIP (includes the loader). The combined ZIP is an update payload; existing installs update through Nioh3Updater or the in-game Update page.
