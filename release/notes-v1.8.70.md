# v1.8.70

Faster meshlet culling on the GPU (same picture), shader prewarm on by default, mod overlays hide in game menus, plus Zack7214's v1.8.67-v1.8.69.

- Faster GPU culling: Engine Fix puts a rewritten meshlet culling shader in place at start (same picture; Main PC GPU 8.53 -> 8.31 ms per frame)
- Restore Vanilla Game also puts the game's own shader file back; [Shaders] FileSwap = 0 does the same at the next start
- Shader prewarm (PJ/PJH) is on by default: fewer shader-compile stutters on repeat visits
- Mod overlays hide while a game menu is open; the frame meter has size and position settings
- Dark Realm whole fight toggle in Boss Match and Training (only for bosses that have a Dark Realm)
- Fixed: ThreadState crash and wrong values under Wine/Proton
- Includes Zack7214's v1.8.67, v1.8.68 (Deflect! on boss projectiles) and v1.8.69 (S and up need 30+ seconds at S rank)
- Fixed: closing a game menu while holding the left stick no longer fires a soul core or skill; the stick still steps the menu (report #192)
- New settings are added to your ini files automatically

Details:
- The shader swap only replaces the game's exact v2.02 file; any other version is left alone and logged. The original is kept in Nioh3Mod_shader_dx12 and goes back with Restore Vanilla Game or after a Steam verify.
- Menu: long values start further left, "Restart needed:" shows before the preset name, injected keys no longer switch the input type.
- **Frame meter size and position:** new Meter size (50-150 %) and Position X / Y rows under Display Overlays > Frame meter settings (ini: FrameMeterScale, FrameMeterX, FrameMeterY in [Practice]). The defaults keep the old placement.
- **Boss aggression settings (Training, [BossAI]):** AttackCooldownPct, AttackRecoveryPct and GroupTurnsTogether (enemies in a group attack together). All default to the game's own behaviour (100 / 100 / 0).
- **Older inis:** a [Patches] key missing from your ini now reads the shipped default instead of 0.
- **Frame generation:** frames shown through the frame generation proxy now count as rendered frames in the FPS counter.

For a fresh installation use Nioh3-Setup.exe, Nioh3-Setup-Linux.pyz, or the full-install ZIP (includes the loader). Existing installs update through Nioh3Updater or the in-game Update page.
