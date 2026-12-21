# Nioh 3 Modder Address Matcher & AOB Generator

A standalone Python 3 tool for **any Nioh 3 modder** (`.asi`/`.dll`, Lua, Cheat Engine, etc.) to:
- **Port hardcoded RVAs across game patches / DLCs** — works for **both code addresses AND `.data`/`.rdata` globals** (automatically finds RIP-relative anchor instructions and recomputes the new global RVA).
- **Generate minimal, unique, patch-proof AOB signatures** (automatically wildcards `rel32` calls/jumps and `[rip + disp32]` displacements so your mod survives future hotfixes).
- **Audit existing AOB patterns** against a new patch in seconds (`FOUND`, `MOVED`, `MISSING`, `AMBIG`).
- **Compare old vs. new disassembly side-by-side** to spot changed struct offsets immediately.

**Zero required dependencies** — runs with stock Python 3.9+ standard library. (Installing `capstone` with `py -3 -m pip install capstone` is optional and upgrades `inspect` to full x86-64 disassembly.)

---

## Step 1 — Dump the running `Nioh3.exe` (decrypted)
Steam's on-disk `Nioh3.exe` keeps `.text` encrypted, so static scanning the on-disk `.exe` will match nothing.
Start Nioh 3 cleanly (with mods disabled, at the title screen) and run our included stdlib dumper:

```powershell
py -3 tools/progress/dump_nioh3.py Nioh3_patch.dump.exe
```

*(Never commit or redistribute your `.dump.exe` — keep it strictly local.)*

---

## Step 2 — Port Your Mod's RVAs to a New Patch (`match`)

Put your mod's old RVAs in a plain text file (`my_rvas.txt`) — any of these formats work:
```text
# Comments with #, ;, or // are ignored
SetInputBlock  = 0x3AA368
InputMgrGlobal = 0x4B5A7C8
0x23A2DCC BossBattleMode
```

Run `match`:
```powershell
py -3 tools/modder/nioh3_address_matcher.py match ^
    --old old_Nioh3.dump.exe ^
    --new new_Nioh3.dump.exe ^
    --rvas my_rvas.txt ^
    --header ported_rvas.h
```

Or pass RVAs inline without creating a file:
```powershell
py -3 tools/modder/nioh3_address_matcher.py match --old old.dump.exe --new new.dump.exe --rva 0x3AA368 0x4B5A7C8
```

### Status meanings
| Status | Meaning |
|---|---|
| `EXACT` | Unique match at the exact same RVA, bytes unchanged. |
| `MOVED` | Unique match at a new RVA (`NEW_RVA` + `DELTA` printed). |
| `BYTES_CHANGED` | Unique match found, **but the first 8 bytes at the site changed** — inspect before hooking! |
| `AMBIG` | Pattern matched 2+ places in the new build — inspect the listed candidate RVAs. |
| `MISSING` | 0 matches — function was rewritten or a struct offset inside it changed. |

---

## Generate Unique Patch-Proof AOBs (`aob`)

```powershell
py -3 tools/modder/nioh3_address_matcher.py aob --dump Nioh3.dump.exe --rvas my_rvas.txt
```
Outputs minimal unique AOB patterns (`48 89 5C 24 08 ... ?? ?? ?? ?? ...`) for every code RVA and RIP-anchored global.

---

## Audit Your Existing AOB Patterns (`check`)

Put your patterns in `my_patterns.txt`:
```text
SetInputBlock = 8B C1 44 8B C2 48 8B 0D ?? ?? ?? ?? 8B D0
```
Then run:
```powershell
py -3 tools/modder/nioh3_address_matcher.py check --dump new_Nioh3.dump.exe --patterns my_patterns.txt
```

---

## Compare Instructions Side-by-Side (`inspect`)

Spot changed struct offsets (e.g., `0xB440 -> 0xB480`) immediately:
```powershell
py -3 tools/modder/nioh3_address_matcher.py inspect ^
    --old old.dump.exe --new new.dump.exe ^
    --old-rva 0x3AA368 --new-rva 0x3AB120 --bytes 64
```

---

## Runtime C++ Resolver
Want your C++ `.asi`/`.dll` mod to resolve patterns automatically at startup (so it survives future patches without manual updates)? See [`mod/shared/gamerva.h`](../../mod/shared/gamerva.h) for our drop-in runtime resolver.
