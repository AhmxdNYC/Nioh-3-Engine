# Mod Forge colors that are nearly the same

A list from 22 December 2026 (try/16, `f031ef582`), made with `python3 launcher/shrine/gen_theme.py --report REF`. Nothing was merged:
`theme.json` keeps every value the Windows Mod Forge had, each with its own name. The number in brackets is the distance between two
colors (CIE76): below 2 is hard to see, up to 5 is visible side by side. "Transparent" is not in the list.

Font sizes have the same problem: 22 different ones, many half a point apart (11, 11.5, 12, 12.5, 13, 13.5, 14, 14.5, 15, 15.5, 16,
16.5, 17, 17.5, 18, 19). Corner radii: 15 different ones.

## Surfaces, dark to light

| Name | Value | Uses | Nearly the same as | Places (first 4) |
|---|---|---|---|---|
| ink | #060607 | 7 | dialog (1.2), panelDeep (3.1), bar (3.5), background (4.3), panel (5.0) | KeybindsView.cs:592, ModsView.cs:726, ToolsView.cs:834, ToolsView.cs:992 |
| dialog | #0A0A0C | 7 | ink (1.2), panelDeep (1.9), bar (2.3), background (3.1), panel (3.8), expandBg (4.9), field (5.0) | LaunchWatch.cs:118, ModsView.cs:644, ModsView.cs:1126, SettingsView.cs:773 |
| panelDeep | #0F1012 | 11 | bar (0.4), background (1.2), dialog (1.9), panel (1.9), field (3.1), ink (3.1), expandBg (3.8), rowHover (3.8), panelRaised (5.0) | App.cs:216, ModsView.cs:753, OutfitBodyView.cs:21, OutfitBodyView.cs:115 |
| bar | #101113 | 3 | panelDeep (0.4), background (0.8), panel (1.6), dialog (2.3), field (2.7), rowHover (3.4), ink (3.5), expandBg (3.7), panelRaised (4.6), barPressed (4.8) | Window.xaml:747, Window.xaml:1398, Window.xaml:1403 |
| background | #121315 | 3 | bar (0.8), panel (0.9), panelDeep (1.2), field (1.9), rowHover (2.6), dialog (3.1), expandBg (3.5), panelRaised (3.8), barPressed (4.0), ink (4.3), menu (4.5) | Window.xaml:5, Window.xaml:722, Window.xaml:1047 |
| panel | #131417 | 37 | background (0.9), field (1.5), bar (1.6), panelDeep (1.9), rowHover (1.9), panelRaised (3.1), barPressed (3.5), dialog (3.8), menu (4.0), expandBg (4.1), ink (5.0) | App.cs:176, App.cs:687, App.cs:757, App.cs:791 |
| panelRaised | #191A1E | 27 | barPressed (0.9), menu (1.2), rowHover (1.3), field (2.2), panel (3.1), edgeFaint (3.5), background (3.8), bar (4.6), panelDeep (5.0), toast (5.0) | App.cs:815, KeybindsView.cs:245, KeybindsView.cs:345, KeybindsView.cs:348 |
| expandBg | #161512 | 1 | background (3.5), bar (3.7), field (3.7), panelDeep (3.8), panel (4.1), rowHover (4.5), dialog (4.9) | Window.xaml:1012 |
| field | #161719 | 3 | rowHover (0.9), panel (1.5), background (1.9), barPressed (2.2), panelRaised (2.2), bar (2.7), menu (2.7), panelDeep (3.1), expandBg (3.7), dialog (5.0) | Window.xaml:763, Window.xaml:768, Window.xaml:773 |
| rowHover | #17181B | 1 | field (0.9), panelRaised (1.3), barPressed (1.5), panel (1.9), menu (2.0), background (2.6), bar (3.4), panelDeep (3.8), expandBg (4.5), edgeFaint (4.6) | ModsList.cs:308 |
| barPressed | #1A1B1E | 1 | menu (0.5), panelRaised (0.9), rowHover (1.5), field (2.2), edgeFaint (3.1), panel (3.5), background (4.0), toast (4.4), bar (4.8) | Window.xaml:487 |
| menu | #1B1C1F | 3 | barPressed (0.5), panelRaised (1.2), rowHover (2.0), edgeFaint (2.6), field (2.7), toast (3.9), panel (4.0), background (4.5) | Window.xaml:667, Window.xaml:690, Window.xaml:789 |
| edgeFaint | #202125 | 41 | toast (1.6), menu (2.6), hoverMid (2.9), barPressed (3.1), panelRaised (3.5), edgeSoft (3.9), rowHover (4.6) | App.cs:218, App.cs:734, App.cs:744, KeybindsView.cs:353 |
| toast | #232427 | 3 | edgeFaint (1.6), hoverMid (1.6), edgeSoft (2.8), menu (3.9), switchOff (3.9), barPressed (4.4), panelRaised (5.0) | ModsView.cs:941, Window.xaml:469, Window.xaml:1381 |
| hoverMid | #26272B | 1 | edgeSoft (1.2), toast (1.6), switchOff (2.4), edgeFaint (2.9), barHover (3.8), menuHover (3.8) | Window.xaml:447 |
| edgeSoft | #28292E | 34 | hoverMid (1.2), switchOff (1.6), menuHover (2.8), toast (2.8), barHover (2.9), edgeFaint (3.9) | App.cs:177, App.cs:802, KeybindsView.cs:49, KeybindsView.cs:245 |
| switchOff | #2B2C30 | 1 | barHover (1.4), edgeSoft (1.6), menuHover (1.6), hoverMid (2.4), toast (3.9) | Window.xaml:116 |
| barHover | #2E2F33 | 2 | menuHover (0.7), switchOff (1.4), edgeSoft (2.9), hoverMid (3.8) | Window.xaml:484, Window.xaml:731 |
| menuHover | #2E2F34 | 3 | barHover (0.7), switchOff (1.6), edgeSoft (2.8), hoverMid (3.8) | Window.xaml:592, Window.xaml:621, Window.xaml:701 |

## Edges and lines

| Name | Value | Uses | Nearly the same as | Places (first 4) |
|---|---|---|---|---|
| edge | #33343A | 18 | menuLine (3.2), footerLine (3.7) | App.cs:757, App.cs:791, App.cs:816, KeybindsView.cs:246 |
| footerLine | #3A3B3E | 1 | menuLine (1.3), edge (3.7) | Window.xaml:1398 |
| menuLine | #3A3B40 | 6 | footerLine (1.3), edge (3.2) | Window.xaml:715, Window.xaml:796, Window.xaml:801, Window.xaml:810 |
| edgeStrong | #45464D | 11 | menuEdge (2.5), sidebarLine (3.3) | KeybindsView.cs:49, ModsView.cs:204, ModsView.cs:941, SavesView.cs:184 |
| sidebarLine | #47484A | 1 | menuEdge (2.4), edgeStrong (3.3) | Window.xaml:841 |
| menuEdge | #4A4B50 | 4 | sidebarLine (2.4), edgeStrong (2.5), titleLine (4.2) | Window.xaml:116, Window.xaml:667, Window.xaml:690, Window.xaml:789 |
| titleLine | #535456 | 1 | barLine (1.7), toastEdge (3.5), groupLine (3.8), menuEdge (4.2) | Window.xaml:1010 |
| barLine | #57585A | 3 | titleLine (1.7), groupLine (2.2), toastEdge (2.3) | Window.xaml:747, Window.xaml:1407, Window.xaml:1415 |
| toastEdge | #5A5B60 | 1 | groupLine (1.5), barLine (2.3), titleLine (3.5) | Window.xaml:1381 |
| groupLine | #5C5D60 | 1 | toastEdge (1.5), barLine (2.2), titleLine (3.8), fieldEdge (4.5) | ModsList.cs:307 |
| disabled | #5D616E | 5 | - | ToolsView.cs:672, ToolsView.cs:676, Window.xaml:127, Window.xaml:356 |
| fieldEdge | #67686A | 3 | divider (2.9), barButtonEdge (3.7), groupLine (4.5) | Window.xaml:763, Window.xaml:768, Window.xaml:773 |
| divider | #6E6F72 | 1 | barButtonEdge (0.8), fieldEdge (2.9), treeLine (3.6) | ModsList.cs:227 |
| barButtonEdge | #707174 | 1 | divider (0.8), treeLine (2.8), fieldEdge (3.7) | Window.xaml:470 |
| treeLine | #77787A | 3 | barButtonEdge (2.8), dropEdge (3.5), divider (3.6) | ModsList.cs:315, ModsList.cs:317, Window.xaml:882 |
| dropEdge | #808183 | 1 | treeLine (3.5) | Window.xaml:1054 |

## Text, bright to dim

| Name | Value | Uses | Nearly the same as | Places (first 4) |
|---|---|---|---|---|
| white | #FFFFFF | 3 | text (3.8), textMod (5.0) | ModsView.cs:921, Window.xaml:123, Window.xaml:320 |
| text | #F4F5F8 | 106 | textMod (1.5), textBar (2.4), white (3.8) | App.cs:185, App.cs:192, App.cs:217, App.cs:687 |
| textMod | #F0F1F3 | 1 | textBar (1.1), text (1.5), white (5.0) | ModsList.cs:372 |
| textBar | #EDEEF1 | 6 | textMod (1.1), text (2.4) | LaunchWatch.cs:107, ModsList.cs:264, Window.xaml:517, Window.xaml:614 |
| textSoft | #DADCE2 | 4 | textDrop (4.4) | App.cs:743, ModsView.cs:1059, OutfitBodyView.cs:147, Window.xaml:27 |
| textDrop | #CFD0D4 | 2 | textHint (3.2), textSoft (4.4) | Window.xaml:1050, Window.xaml:1051 |
| textHint | #C6C7CB | 3 | textDrop (3.2), textBody (3.3) | Window.xaml:765, Window.xaml:770, Window.xaml:775 |
| textBody | #BFC2CB | 3 | textHint (3.3) | App.cs:777, ModsView.cs:1047, SavesView.cs:368 |
| textCount | #B4B5B9 | 4 | textMuted (5.0) | ModsList.cs:188, ModsList.cs:327, ModsView.cs:594, Window.xaml:1020 |
| textMuted | #A9ADB8 | 59 | textCount (5.0) | App.cs:185, App.cs:731, KeybindsView.cs:50, KeybindsView.cs:196 |
| textModOff | #9FA0A5 | 1 | textWhy (4.7) | ModsList.cs:372 |
| textWhy | #969AA6 | 2 | textDim (4.2), textModOff (4.7) | App.cs:712, App.cs:764 |
| textDim | #8B8F9C | 82 | textWhy (4.2) | App.cs:178, App.cs:192, App.cs:675, App.cs:687 |
| textFaint | #787C89 | 10 | - | App.cs:726, ModsView.cs:1028, SavesView.cs:185, SavesView.cs:298 |

## Accent (gold)

| Name | Value | Uses | Nearly the same as | Places (first 4) |
|---|---|---|---|---|
| accent | #F2B94B | 50 | accentHover (5.0) | KeybindsView.cs:246, KeybindsView.cs:391, KeybindsView.cs:475, KeybindsView.cs:486 |
| accentGlow | #2EF2B94B | 1 | - | Reveal.cs:97 |
| accentHover | #FFC75A | 1 | accentBright (4.6), accent (5.0) | Window.xaml:21 |
| accentBright | #FFCB66 | 2 | accentHover (4.6) | KeybindsView.cs:393, Window.xaml:142 |
| accentLight | #FFD479 | 3 | - | App.cs:752, ModsView.cs:1028, Window.xaml:157 |
| accentInk | #17130A | 4 | - | Window.xaml:140, Window.xaml:506, Window.xaml:886, Window.xaml:927 |
| accentPressed | #C98F2B | 1 | - | Window.xaml:160 |
| accentPressedEdge | #DDA338 | 1 | - | Window.xaml:161 |
| accentLine | #9A7429 | 4 | - | KeybindsView.cs:475, ModsView.cs:1318, Window.xaml:196, Window.xaml:1118 |
| switchOn | #EBB62A | 2 | - | Window.xaml:121, Window.xaml:122 |
| iconLine | #F8F1E1 | 3 | - | ModsList.cs:207, ModsList.cs:221, Window.xaml:431 |
| iconEmoji | #FFEBC2 | 1 | - | ModsView.cs:924 |
| expandEdge | #E3C67C | 1 | - | Window.xaml:1012 |
| packTitle | #D9B565 | 2 | - | ModsList.cs:335, ModsList.cs:336 |
| groupTitle | #D9A845 | 1 | - | ToolsView.cs:629 |
| accentBg | #2A2415 | 3 | accentButtonBg (1.6) | SettingsView.cs:351, SettingsView.cs:447, SettingsView.cs:487 |
| accentButtonBg | #2A2212 | 2 | accentBg (1.6) | SavesView.cs:387, Window.xaml:1111 |
| accentButtonEdge | #70551F | 1 | launchEdgeTop (5.0) | Window.xaml:1111 |
| accentIconBg | #382D16 | 1 | - | ModsView.cs:941 |
| noticeEdge | #3A3222 | 2 | - | Window.xaml:980, Window.xaml:1025 |
| selection | #54421B | 1 | - | Window.xaml:183 |
| launchEdgeHover | #A88A54 | 1 | - | Window.xaml:538 |
| launchEdgeTop | #7A5E2E | 1 | accentButtonEdge (5.0) | Window.xaml:542 |
| launchEdgeBottom | #483820 | 1 | - | Window.xaml:543 |

## Ok (green)

| Name | Value | Uses | Nearly the same as | Places (first 4) |
|---|---|---|---|---|
| ok | #43CC8A | 4 | - | App.cs:726, ModsView.cs:349, ModsView.cs:420, ToolsView.cs:862 |
| okText | #84DFB0 | 8 | - | App.cs:178, App.cs:687, KeybindsView.cs:486, KeybindsView.cs:596 |
| okTextLive | #73DBA6 | 2 | - | SettingsView.cs:576, Window.xaml:1330 |
| okTextSent | #8CC486 | 1 | okTextLaunch (4.8) | ToolsView.cs:1031 |
| okTextLaunch | #8CBD86 | 1 | okTextSent (4.8) | LaunchWith.cs:339 |
| okCheck | #7DCD88 | 1 | - | Window.xaml:1402 |
| okBg | #17251E | 10 | okBgSaves (0.9), okBgBanner (2.1), okBgHover (4.4) | App.cs:176, App.cs:687, KeybindsView.cs:390, KeybindsView.cs:474 |
| okBgSaves | #16251D | 1 | okBg (0.9), okBgBanner (2.5), okBgHover (4.2) | Window.xaml:1329 |
| okBgBanner | #15211B | 1 | okBg (2.1), okBgSaves (2.5) | ModsView.cs:351 |
| okBgHover | #1D2E25 | 1 | okBgSaves (4.2), okBg (4.4) | KeybindsView.cs:392 |
| okEdge | #2B4C3B | 11 | okEdgeSaves (1.5) | App.cs:177, App.cs:688, App.cs:734, KeybindsView.cs:391 |
| okEdgeSaves | #294937 | 1 | okEdge (1.5) | Window.xaml:1329 |
| okEdgeHover | #38644D | 1 | - | KeybindsView.cs:393 |

## Warn (amber)

| Name | Value | Uses | Nearly the same as | Places (first 4) |
|---|---|---|---|---|
| warn | #F7A23B | 10 | - | App.cs:705, App.cs:707, App.cs:726, App.cs:741 |
| warnText | #FFCC66 | 15 | - | KeybindsView.cs:222, KeybindsView.cs:486, ModsList.cs:362, ModsView.cs:354 |
| warnTag | #F2C037 | 4 | - | ModsList.cs:207, ModsList.cs:247, ModsList.cs:249, ModsList.cs:563 |
| warnTextLaunch | #F2D24B | 1 | - | LaunchWatch.cs:107 |
| warnBg | #201A10 | 3 | - | ModsList.cs:360, ToolsView.cs:523, ToolsView.cs:864 |
| warnBgTag | #30260F | 1 | warnBgIcon (1.5) | ModsList.cs:250 |
| warnBgIcon | #32280F | 1 | warnBgTag (1.5) | App.cs:750 |
| warnEdge | #5A4420 | 2 | - | ModsList.cs:361, ToolsView.cs:524 |
| warnEdgeTag | #69490F | 1 | - | ModsList.cs:250 |

## Error (red)

| Name | Value | Uses | Nearly the same as | Places (first 4) |
|---|---|---|---|---|
| error | #F13C42 | 1 | - | ToolsView.cs:862 |
| errorText | #F98A8D | 6 | errorTextBanner (4.7) | ModsList.cs:592, ModsView.cs:124, ModsView.cs:700, ModsView.cs:1133 |
| errorTextBanner | #F88282 | 1 | errorText (4.7) | Window.xaml:975 |
| errorTextSetting | #E07C75 | 1 | - | SettingsView.cs:544 |
| errorTextSent | #E88572 | 1 | - | ToolsView.cs:1031 |
| errorTextButton | #F5C6C6 | 1 | - | Window.xaml:971 |
| errorTextCapture | #F5B1AB | 1 | - | Window.xaml:1280 |
| errorTextConfirm | #F89F9F | 1 | - | SavesView.cs:389 |
| errorTextDelete | #FFF5F5 | 1 | - | ModsView.cs:1187 |
| errorBg | #2A1517 | 3 | errorBgCapture (2.7) | ModsView.cs:698, ToolsView.cs:864, Window.xaml:968 |
| errorBgCapture | #2C1A1B | 1 | errorBg (2.7) | Window.xaml:1280 |
| errorBgConfirm | #381A1A | 1 | errorBgButton (1.4) | SavesView.cs:387 |
| errorBgButton | #381C1C | 1 | errorBgConfirm (1.4) | Window.xaml:971 |
| errorBgDelete | #5E1C1E | 1 | - | ModsView.cs:1186 |
| errorEdge | #552828 | 2 | errorEdgeCapture (3.7) | ModsView.cs:699, Window.xaml:968 |
| errorEdgeCapture | #552E2B | 1 | errorEdge (3.7) | Window.xaml:1280 |
| errorEdgeConfirm | #702929 | 1 | errorEdgeButton (4.2) | SavesView.cs:388 |
| errorEdgeButton | #723131 | 1 | errorEdgeConfirm (4.2) | Window.xaml:971 |
| errorEdgeDelete | #932D32 | 1 | - | ModsView.cs:1188 |
| closeButton | #C42B1C | 1 | - | Window.xaml:736 |

## See-through

| Name | Value | Uses | Nearly the same as | Places (first 4) |
|---|---|---|---|---|
| clear | #00000000 | 11 | maskFull (0.0) | ModsList.cs:57, SettingsView.cs:144, SettingsView.cs:145, SettingsView.cs:150 |
| maskFull | #FF000000 | 1 | clear (0.0) | Window.xaml:847 |
| dropVeil | #D9121315 | 1 | - | Window.xaml:1386 |
