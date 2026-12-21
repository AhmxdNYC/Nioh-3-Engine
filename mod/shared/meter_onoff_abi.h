// meter_onoff_abi.h - live on/off of a loaded meter from the in-game Mods page (human 2026-12-19: "the mods page is the source of the
// mods being on"). The Mods page writes [Mods] <Name> in Nioh3Engine.ini (next start, same key Mod Forge writes) and, when the meter DLL
// is loaded this session, also calls its SetOn export so the change shows at once. Exported by each meter DLL:
//   int Nioh3StyleMeter_SetOn(int want)   (Mods\StyleMeter\Nioh3StyleMeter.dll, [Mods] StyleMeter)
//   int Nioh3DpsMeter_SetOn(int want)     (Mods\DpsMeter\Nioh3DpsMeter.dll,     [Mods] DpsMeter)
//   int Nioh3FrameMeter_SetOn(int want)   (Mods\FrameMeter\Nioh3FrameMeter.dll, [Mods] FrameMeter)
// want: 1 = on, 0 = off, -1 = flip, -2 = query (no change). Returns the state now (0 / 1); -1 = cannot apply live (e.g. not attached yet).
// The export never writes [Mods] (the caller does) and never persists the old inner key as a switch.
#ifndef N3_METER_ONOFF_ABI_H
#define N3_METER_ONOFF_ABI_H
typedef int (*N3MeterSetOnFn)(int want);
#define N3_METER_SETON_QUERY (-2)
#define N3_METER_SETON_FLIP (-1)
#endif
