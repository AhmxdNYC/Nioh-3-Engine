R"data(
; other_mods.inc - what the menu knows about mods by other people (their shortcuts, for the Hotkeys page) and about files of ours that are not
; made any more. Data only: menu/other_mods.h reads it. A mod with a manifest.ini needs nothing here; one that is not here still shows the
; settings of its own ini, and the keys in it by their names.
;
; [Mod]
; Name=      its name on the page
; Files=     it is there when one of these files is in the game folder ('|' between them)
; Ini=       its settings file, or the first of several that is there. NoIni=1: its keys count without it too, with their default
; On=        section.key: switched off there means no keys
; Stem=      its file name in the mod list, when all its keys are here: nothing else of it is listed
; Help=      the line about its keys
; With=      section.key|default: the key that is held together with the rows marked 'with'
; Key=       section.key|default|label|kind. kind: with, codes (four numbers: key, Ctrl, Shift, Alt), or nothing.
;            A default auto:X: the mod takes X while the setting says auto
; [Old]
; Files=     our own files of earlier versions: a copy that was left behind is no mod of somebody else's

[Mod]
Name=OptiScaler
Files=dxgi.dll|OptiScaler.dll|winmm.dll|version.dll|OptiScaler.asi
Ini=OptiScaler.ini
On=Menu.OverlayMenu
Help=OptiScaler shortcut key.
Key=Menu.ShortcutKey|auto:Insert|OptiScaler overlay menu
Key=Menu.FpsShortcutKey|auto:Page Up|OptiScaler FPS overlay
Key=Menu.FpsCycleShortcutKey|auto:Page Down|OptiScaler FPS cycle
Key=Menu.FGShortcutKey|auto:Home|OptiScaler Frame Gen toggle

[Mod]
Name=ReShade
Files=dxgi.dll|d3d12.dll|ReShade64.dll|ReShade.asi
Ini=ReShade.ini
Help=ReShade input shortcut.
Key=INPUT.KeyOverlay|36,0,0,0|ReShade overlay menu|codes
Key=INPUT.KeyEffects|0,0,0,0|ReShade toggle effects|codes
Key=INPUT.KeyScreenshot|44,0,0,0|ReShade screenshot|codes

[Mod]
Name=Nioh 3 Skill Mod
Stem=Nioh3SkillMod
Files=Nioh3SkillMod.asi|update\Nioh3SkillMod.asi|scripts\Nioh3SkillMod.asi|plugins\Nioh3SkillMod.asi
Ini=Nioh3SkillMod\SkillMod.yaml|Nioh3SkillMod\SkillMod.default.yaml
NoIni=1
Help=Opens the Skill Mod options window.
Key=general.menu_key|F5|Open Skill Mod menu

[Mod]
Name=Yokai Morph Revival
Stem=YokaiMorphRevival
Files=plugins\YokaiMorphRevival.dll
Ini=plugins\YokaiMorphRevival.ini
On=General.Enabled
Help=Yokai Morph Revival KB/M binding.
With=General.KbmYokaiModKey|LAlt
Key=General.KbmYokaiModKey|LAlt|Yokai Ability modifier
Key=General.KbmSlot1Key|Q|Yokai Ability Slot 1|with
Key=General.KbmSlot2Key|E|Yokai Ability Slot 2|with
Key=General.KbmSlot3Key|M4|Yokai Ability Slot 3|with
Key=General.KbmBurstKey|F|Yokai Burst Counter|with
Key=General.KbmUltGsKey|M5|Ultimate Guardian Spirit|with
Key=General.KbmShrineMenuKey|L|Yokai Shrine Attunement

[Mod]
Name=Nioh3fps
Stem=nioh3fps
Files=nioh3fps.asi|nioh3fps.dll
Ini=nioh3fps.ini
On=nioh3fps.Enabled
Help=Nioh3fps shortcut key.
Key=nioh3fps.ToggleKey|F10|Toggle FPS smoothing
Key=nioh3fps.DumpKey|Ctrl+F10|Dump FPS log
Key=nioh3fps.MarkerKey|F9|Add FPS log marker

[Old]
Files=Nioh3Engine|Nioh3BossRematch|Nioh3DarkRealm
)data"
