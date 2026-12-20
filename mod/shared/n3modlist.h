// Which modules the loader loads, in this fixed order (pure, testable).
// Step 1: the 4 current binaries, unchanged code, renamed to module .dlls in their target folders.
#pragma once
#include <string>
#include <vector>

struct ModSpec {
    const wchar_t* name;  // [Mods] key in Nioh3Engine.ini
    const wchar_t* rel;   // path under the game root
};

static const ModSpec kMods[] = {
    // First: its Nioh3Mod_Init publishes the "colorfilters" service (audit #7) that the PSO look hook reads at startup.
    {L"ColorFilters", L"Mods\\ColorFilters\\Nioh3ColorFilters.dll"},
    // Standalone Weather & Time of Day (split out of Training so sky overrides work independently).
    {L"Weather", L"Mods\\Weather\\Nioh3Weather.dll"},
    // Before EngineFix: the worker resolves Nioh3Diagnostics_GetApi while it starts (TASK #196197).
    {L"Diagnostics", L"Performance\\Diagnostics\\Nioh3Diagnostics.dll"},
    // Before EngineFix: the worker resolves Nioh3FramePacing_GetApi while it starts (TASK #196252).
    {L"FramePacing", L"Performance\\FramePacing\\Nioh3FramePacing.dll"},
    // Before EngineFix: the worker resolves Nioh3Streaming_GetApi while it starts (TASK #196279).
    {L"Streaming", L"Performance\\Streaming\\Nioh3Streaming.dll"},
    // Before EngineFix: DllMain resolves Nioh3FpsShaders_GetApi for the shader-file swap (TASK #196308).
    {L"FpsShaders", L"Performance\\FpsShaders\\Nioh3FpsShaders.dll"},
    {L"EngineFix", L"Performance\\EngineFix\\Nioh3EngineFix.dll"},
    // 2.0.28 (S25): Soul Cores is its own mod (the soul core forms left BossRematch). Needs no other mod: its own [Mods] SoulCores
    // switch and its own tab (page.SoulCores). Kept before BossRematch (TASK #195806 order; nothing depends on it now).
    {L"SoulCores", L"Mods\\SoulCores\\Nioh3SoulCores.dll"},
    {L"BossRematch", L"Mods\\BossRematch\\Nioh3BossRematch.dll"},
    {L"BossInsert", L"Mods\\BossInsert\\Nioh3BossInsert.dll"},
    // Enemy AI: its own mod since 2.0.28 (no load order against Training).
    {L"EnemyAI", L"Mods\\EnemyAI\\Nioh3EnemyAI.dll"},
    // The three meters are pure users of the tools (Frames / Combat, Core tick; tools batch B): no load order against Training.
    {L"StyleMeter", L"Mods\\StyleMeter\\Nioh3StyleMeter.dll"},
    {L"FrameMeter", L"Mods\\FrameMeter\\Nioh3FrameMeter.dll"},
    {L"DpsMeter", L"Mods\\DpsMeter\\Nioh3DpsMeter.dll"},
    // Before Training: Training's ini load and pump resolve each one's GetApi (TASK #197465, split out of Training).
    {L"ExtraWeapons", L"Mods\\ExtraWeapons\\Nioh3ExtraWeapons.dll"},
    {L"ArtsProficiency", L"Mods\\ArtsProficiency\\Nioh3ArtsProficiency.dll"},
    // PlayerLog: not here since 2.0.28. It is a hidden tool (Mods\\Tools\\PlayerLog, Tool=1) the loader always loads.
    // TokoyamiWatch: not here since 2.0.28. It is a hidden tool (Mods\\Tools\\TokoyamiWatch, Tool=1) the loader always loads.
    {L"Training", L"Mods\\Training\\Nioh3Training.dll"},
    {L"CamKi", L"Mods\\CamKi\\Nioh3CamKiProbe.dll"},
    // Standalone side mod (needs no other mod: own boss roster and game-menu check, B11). Off by default: [Mods] Jumpscare (Mods page /
    // Mod Forge) is its only switch, read live; the old [Jumpscare] Enabled moves there once (anything but 1 -> [Mods] Jumpscare=0).
    {L"Jumpscare", L"Mods\\Jumpscare\\Nioh3Jumpscare.dll"},
    // 2.0.28: Boss Rush is its own mod (was inside BossRematch). Needs no other mod: it binds the tools (Trips, Bosses, Combat) through
    // Core v4 whenever they publish, so the order does not matter; its own [Mods] BossRush switch and its own tab (page.BossRush).
    {L"BossRush", L"Mods\\BossRush\\Nioh3BossRush.dll"},
};

// [Mods] Name=0 turns a module off; anything else (or absent) = on. Order stays kMods order.
template <class IniFn>
std::vector<const ModSpec*> mods_enabled(IniFn ini_int) {
    std::vector<const ModSpec*> out;
    for (auto& m : kMods)
        if (ini_int(m.name) != 0) out.push_back(&m);
    return out;
}

// Layout-1 leftover check (#163962): a module "Dir\Nioh3X.dll" was shipped as root "Nioh3X.asi" before layout 2.
// If that root .asi is still in the game folder, the ASI loader loads it too, so the loader must skip the module
// (both copies would hook everything twice). Returns the root .asi file name for a module path.
inline std::wstring legacy_asi_name(const wchar_t* rel) {
    std::wstring r(rel);
    size_t s = r.find_last_of(L"\\/");
    std::wstring base = s == std::wstring::npos ? r : r.substr(s + 1);
    size_t dot = base.find_last_of(L'.');
    if (dot != std::wstring::npos) base.resize(dot);
    return base + L".asi";
}
