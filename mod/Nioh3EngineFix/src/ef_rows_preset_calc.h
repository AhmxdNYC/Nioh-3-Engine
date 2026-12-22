// ef_rows_preset_calc.h - the keys a preset in the ini decides at the start of the game (extraperf::Configure, vrs_config.h). A save that
// ends such a preset (Preset = 0; also when the player sets World shading or the render distance against it) writes all of them: they stand in the ini as they were before it, not as the player sees them.
// Included after common/save_diff_calc.h, in the same namespace (ef_rows.cpp). Pure.
#pragma once
namespace presetleave {
inline constexpr const wchar_t* kKeys[][2] = {
    {L"ExtraPerf", L"XCLD"}, {L"ExtraPerf", L"XFOG"}, {L"ExtraPerf", L"XGI"}, {L"ExtraPerf", L"XSHD"}, {L"ExtraPerf", L"XSHF"}, {L"ExtraPerf", L"XLOD"},
    {L"ExtraPerf", L"XTER"}, {L"ExtraPerf", L"XPRT"}, {L"ExtraPerf", L"XAO"}, {L"ExtraPerf", L"XFOGS"}, {L"ExtraPerf", L"XSSR"}, {L"ExtraPerf", L"XRES"},
    {L"ExtraPerf", L"SkipRenewFilter"}, {L"ExtraPerf", L"RenderDistance"}, {L"ExtraPerf", L"ParticleAmount"},
    {L"Perf", L"VrsLayouts"}, {L"Perf", L"VrsRate"}, {L"Perf", L"VrsKeepCharacters"}, {L"Perf", L"VrsSkipSkinned"}, {L"Perf", L"VrsWideExclude"}, {L"Perf", L"VrsCeiling"}};
// The player set by hand what the preset would decide again at the next start: World shading or the skipped post filter (a Handheld preset turns
// them on when they are off) or the render distance (Handheld 60 caps it). `keys` = what the save writes.
inline bool SetByHand(const std::vector<std::wstring>& keys, bool presetShades, bool presetCapsDistance) {
    for (size_t i = 0; i + 2 < keys.size(); i += 3)
        for (const auto& k : kKeys) {
            if (!savediff::KeyEq(k[0], keys[i].c_str()) || !savediff::KeyEq(k[1], keys[i + 1].c_str())) continue;
            if (savediff::KeyEq(k[0], L"Perf") || savediff::KeyEq(k[1], L"SkipRenewFilter") ? presetShades : presetCapsDistance && savediff::KeyEq(k[1], L"RenderDistance")) return true;
        }
    return false;
}
// `base` without them: savediff::Pick takes a key it has no old value for.
inline std::vector<std::wstring> Without(const std::vector<std::wstring>& base) {
    std::vector<std::wstring> out;
    for (size_t i = 0; i + 2 < base.size(); i += 3) {
        bool mine = false;
        for (const auto& k : kKeys) mine |= savediff::KeyEq(k[0], base[i].c_str()) && savediff::KeyEq(k[1], base[i + 1].c_str());
        if (!mine) out.insert(out.end(), base.begin() + (long)i, base.begin() + (long)i + 3);
    }
    return out;
}
}  // namespace presetleave
