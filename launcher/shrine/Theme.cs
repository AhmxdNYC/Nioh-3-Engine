// Written by gen_theme.py from theme.json. Do not edit: change theme.json and run python3 launcher/shrine/gen_theme.py
using System;
using System.Collections.Generic;
using System.Text.RegularExpressions;

namespace Shrine {
    internal static class Theme {
        // Surfaces, dark to light
        public const string Ink = "#060607";
        public const string Dialog = "#0A0A0C";
        public const string PanelDeep = "#0F1012";
        public const string Bar = "#101113";
        public const string Background = "#121315";
        public const string Panel = "#131417";
        public const string PanelRaised = "#191A1E";
        public const string ExpandBg = "#161512";
        public const string Field = "#161719";
        public const string RowHover = "#17181B";
        public const string BarPressed = "#1A1B1E";
        public const string Menu = "#1B1C1F";
        public const string EdgeFaint = "#202125";
        public const string Toast = "#232427";
        public const string HoverMid = "#26272B";
        public const string EdgeSoft = "#28292E";
        public const string SwitchOff = "#2B2C30";
        public const string BarHover = "#2E2F33";
        public const string MenuHover = "#2E2F34";
        // Edges and lines
        public const string Edge = "#33343A";
        public const string FooterLine = "#3A3B3E";
        public const string MenuLine = "#3A3B40";
        public const string EdgeStrong = "#45464D";
        public const string SidebarLine = "#47484A";
        public const string MenuEdge = "#4A4B50";
        public const string TitleLine = "#535456";
        public const string BarLine = "#57585A";
        public const string ToastEdge = "#5A5B60";
        public const string GroupLine = "#5C5D60";
        public const string Disabled = "#5D616E";
        public const string FieldEdge = "#67686A";
        public const string Divider = "#6E6F72";
        public const string BarButtonEdge = "#707174";
        public const string TreeLine = "#77787A";
        public const string DropEdge = "#808183";
        // Text, bright to dim
        public const string White = "#FFFFFF";
        public const string Text = "#F4F5F8";
        public const string TextMod = "#F0F1F3";
        public const string TextBar = "#EDEEF1";
        public const string TextSoft = "#DADCE2";
        public const string TextDrop = "#CFD0D4";
        public const string TextHint = "#C6C7CB";
        public const string TextBody = "#BFC2CB";
        public const string TextCount = "#B4B5B9";
        public const string TextMuted = "#A9ADB8";
        public const string TextModOff = "#9FA0A5";
        public const string TextWhy = "#969AA6";
        public const string TextDim = "#8B8F9C";
        public const string TextFaint = "#787C89";
        // Accent (gold)
        public const string Accent = "#F2B94B";
        public const string AccentGlow = "#2EF2B94B";
        public const string AccentHover = "#FFC75A";
        public const string AccentBright = "#FFCB66";
        public const string AccentLight = "#FFD479";
        public const string AccentInk = "#17130A";
        public const string AccentPressed = "#C98F2B";
        public const string AccentPressedEdge = "#DDA338";
        public const string AccentLine = "#9A7429";
        public const string SwitchOn = "#EBB62A";
        public const string IconLine = "#F8F1E1";
        public const string IconEmoji = "#FFEBC2";
        public const string ExpandEdge = "#E3C67C";
        public const string PackTitle = "#D9B565";
        public const string GroupTitle = "#D9A845";
        public const string AccentBg = "#2A2415";
        public const string AccentButtonBg = "#2A2212";
        public const string AccentButtonEdge = "#70551F";
        public const string AccentIconBg = "#382D16";
        public const string NoticeEdge = "#3A3222";
        public const string Selection = "#54421B";
        public const string LaunchEdgeHover = "#A88A54";
        public const string LaunchEdgeTop = "#7A5E2E";
        public const string LaunchEdgeBottom = "#483820";
        // Ok (green)
        public const string Ok = "#43CC8A";
        public const string OkText = "#84DFB0";
        public const string OkTextLive = "#73DBA6";
        public const string OkTextSent = "#8CC486";
        public const string OkTextLaunch = "#8CBD86";
        public const string OkCheck = "#7DCD88";
        public const string OkBg = "#17251E";
        public const string OkBgSaves = "#16251D";
        public const string OkBgBanner = "#15211B";
        public const string OkBgHover = "#1D2E25";
        public const string OkEdge = "#2B4C3B";
        public const string OkEdgeSaves = "#294937";
        public const string OkEdgeHover = "#38644D";
        // Warn (amber)
        public const string Warn = "#F7A23B";
        public const string WarnText = "#FFCC66";
        public const string WarnTag = "#F2C037";
        public const string WarnTextLaunch = "#F2D24B";
        public const string WarnBg = "#201A10";
        public const string WarnBgTag = "#30260F";
        public const string WarnBgIcon = "#32280F";
        public const string WarnEdge = "#5A4420";
        public const string WarnEdgeTag = "#69490F";
        // Error (red)
        public const string Error = "#F13C42";
        public const string ErrorText = "#F98A8D";
        public const string ErrorTextBanner = "#F88282";
        public const string ErrorTextSetting = "#E07C75";
        public const string ErrorTextSent = "#E88572";
        public const string ErrorTextButton = "#F5C6C6";
        public const string ErrorTextCapture = "#F5B1AB";
        public const string ErrorTextConfirm = "#F89F9F";
        public const string ErrorTextDelete = "#FFF5F5";
        public const string ErrorBg = "#2A1517";
        public const string ErrorBgCapture = "#2C1A1B";
        public const string ErrorBgConfirm = "#381A1A";
        public const string ErrorBgButton = "#381C1C";
        public const string ErrorBgDelete = "#5E1C1E";
        public const string ErrorEdge = "#552828";
        public const string ErrorEdgeCapture = "#552E2B";
        public const string ErrorEdgeConfirm = "#702929";
        public const string ErrorEdgeButton = "#723131";
        public const string ErrorEdgeDelete = "#932D32";
        public const string CloseButton = "#C42B1C";
        // See-through
        public const string Clear = "#00000000";
        public const string MaskFull = "#FF000000";
        public const string DropVeil = "#D9121315";
        // The same colors as Windows wants them for the title bar: 0x00BBGGRR
        public const int InkBgr = 0x00070606;
        public const int DialogBgr = 0x000C0A0A;
        public const int PanelDeepBgr = 0x0012100F;
        public const int BarBgr = 0x00131110;
        public const int BackgroundBgr = 0x00151312;
        public const int PanelBgr = 0x00171413;
        public const int PanelRaisedBgr = 0x001E1A19;
        public const int ExpandBgBgr = 0x00121516;
        public const int FieldBgr = 0x00191716;
        public const int RowHoverBgr = 0x001B1817;
        public const int BarPressedBgr = 0x001E1B1A;
        public const int MenuBgr = 0x001F1C1B;
        public const int EdgeFaintBgr = 0x00252120;
        public const int ToastBgr = 0x00272423;
        public const int HoverMidBgr = 0x002B2726;
        public const int EdgeSoftBgr = 0x002E2928;
        public const int SwitchOffBgr = 0x00302C2B;
        public const int BarHoverBgr = 0x00332F2E;
        public const int MenuHoverBgr = 0x00342F2E;
        public const int EdgeBgr = 0x003A3433;
        public const int FooterLineBgr = 0x003E3B3A;
        public const int MenuLineBgr = 0x00403B3A;
        public const int EdgeStrongBgr = 0x004D4645;
        public const int SidebarLineBgr = 0x004A4847;
        public const int MenuEdgeBgr = 0x00504B4A;
        public const int TitleLineBgr = 0x00565453;
        public const int BarLineBgr = 0x005A5857;
        public const int ToastEdgeBgr = 0x00605B5A;
        public const int GroupLineBgr = 0x00605D5C;
        public const int DisabledBgr = 0x006E615D;
        public const int FieldEdgeBgr = 0x006A6867;
        public const int DividerBgr = 0x00726F6E;
        public const int BarButtonEdgeBgr = 0x00747170;
        public const int TreeLineBgr = 0x007A7877;
        public const int DropEdgeBgr = 0x00838180;
        public const int WhiteBgr = 0x00FFFFFF;
        public const int TextBgr = 0x00F8F5F4;
        public const int TextModBgr = 0x00F3F1F0;
        public const int TextBarBgr = 0x00F1EEED;
        public const int TextSoftBgr = 0x00E2DCDA;
        public const int TextDropBgr = 0x00D4D0CF;
        public const int TextHintBgr = 0x00CBC7C6;
        public const int TextBodyBgr = 0x00CBC2BF;
        public const int TextCountBgr = 0x00B9B5B4;
        public const int TextMutedBgr = 0x00B8ADA9;
        public const int TextModOffBgr = 0x00A5A09F;
        public const int TextWhyBgr = 0x00A69A96;
        public const int TextDimBgr = 0x009C8F8B;
        public const int TextFaintBgr = 0x00897C78;
        public const int AccentBgr = 0x004BB9F2;
        public const int AccentHoverBgr = 0x005AC7FF;
        public const int AccentBrightBgr = 0x0066CBFF;
        public const int AccentLightBgr = 0x0079D4FF;
        public const int AccentInkBgr = 0x000A1317;
        public const int AccentPressedBgr = 0x002B8FC9;
        public const int AccentPressedEdgeBgr = 0x0038A3DD;
        public const int AccentLineBgr = 0x0029749A;
        public const int SwitchOnBgr = 0x002AB6EB;
        public const int IconLineBgr = 0x00E1F1F8;
        public const int IconEmojiBgr = 0x00C2EBFF;
        public const int ExpandEdgeBgr = 0x007CC6E3;
        public const int PackTitleBgr = 0x0065B5D9;
        public const int GroupTitleBgr = 0x0045A8D9;
        public const int AccentBgBgr = 0x0015242A;
        public const int AccentButtonBgBgr = 0x0012222A;
        public const int AccentButtonEdgeBgr = 0x001F5570;
        public const int AccentIconBgBgr = 0x00162D38;
        public const int NoticeEdgeBgr = 0x0022323A;
        public const int SelectionBgr = 0x001B4254;
        public const int LaunchEdgeHoverBgr = 0x00548AA8;
        public const int LaunchEdgeTopBgr = 0x002E5E7A;
        public const int LaunchEdgeBottomBgr = 0x00203848;
        public const int OkBgr = 0x008ACC43;
        public const int OkTextBgr = 0x00B0DF84;
        public const int OkTextLiveBgr = 0x00A6DB73;
        public const int OkTextSentBgr = 0x0086C48C;
        public const int OkTextLaunchBgr = 0x0086BD8C;
        public const int OkCheckBgr = 0x0088CD7D;
        public const int OkBgBgr = 0x001E2517;
        public const int OkBgSavesBgr = 0x001D2516;
        public const int OkBgBannerBgr = 0x001B2115;
        public const int OkBgHoverBgr = 0x00252E1D;
        public const int OkEdgeBgr = 0x003B4C2B;
        public const int OkEdgeSavesBgr = 0x00374929;
        public const int OkEdgeHoverBgr = 0x004D6438;
        public const int WarnBgr = 0x003BA2F7;
        public const int WarnTextBgr = 0x0066CCFF;
        public const int WarnTagBgr = 0x0037C0F2;
        public const int WarnTextLaunchBgr = 0x004BD2F2;
        public const int WarnBgBgr = 0x00101A20;
        public const int WarnBgTagBgr = 0x000F2630;
        public const int WarnBgIconBgr = 0x000F2832;
        public const int WarnEdgeBgr = 0x0020445A;
        public const int WarnEdgeTagBgr = 0x000F4969;
        public const int ErrorBgr = 0x00423CF1;
        public const int ErrorTextBgr = 0x008D8AF9;
        public const int ErrorTextBannerBgr = 0x008282F8;
        public const int ErrorTextSettingBgr = 0x00757CE0;
        public const int ErrorTextSentBgr = 0x007285E8;
        public const int ErrorTextButtonBgr = 0x00C6C6F5;
        public const int ErrorTextCaptureBgr = 0x00ABB1F5;
        public const int ErrorTextConfirmBgr = 0x009F9FF8;
        public const int ErrorTextDeleteBgr = 0x00F5F5FF;
        public const int ErrorBgBgr = 0x0017152A;
        public const int ErrorBgCaptureBgr = 0x001B1A2C;
        public const int ErrorBgConfirmBgr = 0x001A1A38;
        public const int ErrorBgButtonBgr = 0x001C1C38;
        public const int ErrorBgDeleteBgr = 0x001E1C5E;
        public const int ErrorEdgeBgr = 0x00282855;
        public const int ErrorEdgeCaptureBgr = 0x002B2E55;
        public const int ErrorEdgeConfirmBgr = 0x00292970;
        public const int ErrorEdgeButtonBgr = 0x00313172;
        public const int ErrorEdgeDeleteBgr = 0x00322D93;
        public const int CloseButtonBgr = 0x001C2BC4;
        // Font sizes
        public const double FontMicro = 10.5;
        public const double FontTiny = 11;
        public const double FontSmall = 11.5;
        public const double FontNote = 12;
        public const double FontControl = 12.5;
        public const double FontButton = 13;
        public const double FontLabel = 13.5;
        public const double FontBase = 14;
        public const double FontPack = 14.5;
        public const double FontFooter = 15;
        public const double FontWarning = 15.5;
        public const double FontInput = 16;
        public const double FontHint = 16.5;
        public const double FontMod = 17;
        public const double FontMore = 17.5;
        public const double FontTitle = 18;
        public const double FontCount = 19;
        public const double FontDrop = 20.5;
        public const double FontGroup = 21.5;
        public const double FontOverlay = 24;
        public const double FontPage = 34;
        public const double FontHero = 42;
        // Corner radii
        public const double RadiusNone = 0;
        public const double RadiusHair = 1;
        public const double RadiusLine = 2;
        public const double RadiusDot = 3;
        public const double RadiusChip = 4;
        public const double RadiusKey = 5;
        public const double RadiusButton = 6;
        public const double RadiusTag = 7;
        public const double RadiusCard = 8;
        public const double RadiusMenu = 9;
        public const double RadiusThumb = 9.5;
        public const double RadiusPanel = 10;
        public const double RadiusDialog = 12;
        public const double RadiusSwitch = 13;
        public const double RadiusRound = 14;

        static readonly Dictionary<string, string> Values = new Dictionary<string, string> {
            { "ink", "#060607" },
            { "dialog", "#0A0A0C" },
            { "panelDeep", "#0F1012" },
            { "bar", "#101113" },
            { "background", "#121315" },
            { "panel", "#131417" },
            { "panelRaised", "#191A1E" },
            { "expandBg", "#161512" },
            { "field", "#161719" },
            { "rowHover", "#17181B" },
            { "barPressed", "#1A1B1E" },
            { "menu", "#1B1C1F" },
            { "edgeFaint", "#202125" },
            { "toast", "#232427" },
            { "hoverMid", "#26272B" },
            { "edgeSoft", "#28292E" },
            { "switchOff", "#2B2C30" },
            { "barHover", "#2E2F33" },
            { "menuHover", "#2E2F34" },
            { "edge", "#33343A" },
            { "footerLine", "#3A3B3E" },
            { "menuLine", "#3A3B40" },
            { "edgeStrong", "#45464D" },
            { "sidebarLine", "#47484A" },
            { "menuEdge", "#4A4B50" },
            { "titleLine", "#535456" },
            { "barLine", "#57585A" },
            { "toastEdge", "#5A5B60" },
            { "groupLine", "#5C5D60" },
            { "disabled", "#5D616E" },
            { "fieldEdge", "#67686A" },
            { "divider", "#6E6F72" },
            { "barButtonEdge", "#707174" },
            { "treeLine", "#77787A" },
            { "dropEdge", "#808183" },
            { "white", "#FFFFFF" },
            { "text", "#F4F5F8" },
            { "textMod", "#F0F1F3" },
            { "textBar", "#EDEEF1" },
            { "textSoft", "#DADCE2" },
            { "textDrop", "#CFD0D4" },
            { "textHint", "#C6C7CB" },
            { "textBody", "#BFC2CB" },
            { "textCount", "#B4B5B9" },
            { "textMuted", "#A9ADB8" },
            { "textModOff", "#9FA0A5" },
            { "textWhy", "#969AA6" },
            { "textDim", "#8B8F9C" },
            { "textFaint", "#787C89" },
            { "accent", "#F2B94B" },
            { "accentGlow", "#2EF2B94B" },
            { "accentHover", "#FFC75A" },
            { "accentBright", "#FFCB66" },
            { "accentLight", "#FFD479" },
            { "accentInk", "#17130A" },
            { "accentPressed", "#C98F2B" },
            { "accentPressedEdge", "#DDA338" },
            { "accentLine", "#9A7429" },
            { "switchOn", "#EBB62A" },
            { "iconLine", "#F8F1E1" },
            { "iconEmoji", "#FFEBC2" },
            { "expandEdge", "#E3C67C" },
            { "packTitle", "#D9B565" },
            { "groupTitle", "#D9A845" },
            { "accentBg", "#2A2415" },
            { "accentButtonBg", "#2A2212" },
            { "accentButtonEdge", "#70551F" },
            { "accentIconBg", "#382D16" },
            { "noticeEdge", "#3A3222" },
            { "selection", "#54421B" },
            { "launchEdgeHover", "#A88A54" },
            { "launchEdgeTop", "#7A5E2E" },
            { "launchEdgeBottom", "#483820" },
            { "ok", "#43CC8A" },
            { "okText", "#84DFB0" },
            { "okTextLive", "#73DBA6" },
            { "okTextSent", "#8CC486" },
            { "okTextLaunch", "#8CBD86" },
            { "okCheck", "#7DCD88" },
            { "okBg", "#17251E" },
            { "okBgSaves", "#16251D" },
            { "okBgBanner", "#15211B" },
            { "okBgHover", "#1D2E25" },
            { "okEdge", "#2B4C3B" },
            { "okEdgeSaves", "#294937" },
            { "okEdgeHover", "#38644D" },
            { "warn", "#F7A23B" },
            { "warnText", "#FFCC66" },
            { "warnTag", "#F2C037" },
            { "warnTextLaunch", "#F2D24B" },
            { "warnBg", "#201A10" },
            { "warnBgTag", "#30260F" },
            { "warnBgIcon", "#32280F" },
            { "warnEdge", "#5A4420" },
            { "warnEdgeTag", "#69490F" },
            { "error", "#F13C42" },
            { "errorText", "#F98A8D" },
            { "errorTextBanner", "#F88282" },
            { "errorTextSetting", "#E07C75" },
            { "errorTextSent", "#E88572" },
            { "errorTextButton", "#F5C6C6" },
            { "errorTextCapture", "#F5B1AB" },
            { "errorTextConfirm", "#F89F9F" },
            { "errorTextDelete", "#FFF5F5" },
            { "errorBg", "#2A1517" },
            { "errorBgCapture", "#2C1A1B" },
            { "errorBgConfirm", "#381A1A" },
            { "errorBgButton", "#381C1C" },
            { "errorBgDelete", "#5E1C1E" },
            { "errorEdge", "#552828" },
            { "errorEdgeCapture", "#552E2B" },
            { "errorEdgeConfirm", "#702929" },
            { "errorEdgeButton", "#723131" },
            { "errorEdgeDelete", "#932D32" },
            { "closeButton", "#C42B1C" },
            { "clear", "#00000000" },
            { "maskFull", "#FF000000" },
            { "dropVeil", "#D9121315" },
            { "fontMicro", "10.5" },
            { "fontTiny", "11" },
            { "fontSmall", "11.5" },
            { "fontNote", "12" },
            { "fontControl", "12.5" },
            { "fontButton", "13" },
            { "fontLabel", "13.5" },
            { "fontBase", "14" },
            { "fontPack", "14.5" },
            { "fontFooter", "15" },
            { "fontWarning", "15.5" },
            { "fontInput", "16" },
            { "fontHint", "16.5" },
            { "fontMod", "17" },
            { "fontMore", "17.5" },
            { "fontTitle", "18" },
            { "fontCount", "19" },
            { "fontDrop", "20.5" },
            { "fontGroup", "21.5" },
            { "fontOverlay", "24" },
            { "fontPage", "34" },
            { "fontHero", "42" },
            { "radiusNone", "0" },
            { "radiusHair", "1" },
            { "radiusLine", "2" },
            { "radiusDot", "3" },
            { "radiusChip", "4" },
            { "radiusKey", "5" },
            { "radiusButton", "6" },
            { "radiusTag", "7" },
            { "radiusCard", "8" },
            { "radiusMenu", "9" },
            { "radiusThumb", "9.5" },
            { "radiusPanel", "10" },
            { "radiusDialog", "12" },
            { "radiusSwitch", "13" },
            { "radiusRound", "14" },
            { "spaceButton", "12,5" },
            { "spaceButtonSmall", "10,5" },
            { "spaceField", "8,5" },
            { "spaceCard", "16,14" },
            { "spaceBanner", "12,10" },
        };

        // Window.xaml writes @name@ where a value of the theme goes.
        public static string Fill(string text) {
            return Regex.Replace(text, "@([A-Za-z0-9]+)@", delegate(Match m) {
                string value;
                if (!Values.TryGetValue(m.Groups[1].Value, out value))
                    throw new InvalidOperationException("theme.json has no value named " + m.Groups[1].Value + ".");
                return value;
            });
        }
    }
}
