// owned_rows.h - settings rows whose value another mod keeps. Included by rematch.cpp inside its namespace, after settings_catalog.h and
// trips_client.h. Test: Nioh3BossRematch/tests/page_defaults_offline.py.
#pragma once
// A row another mod owns (catalog.json "owner"): its value lives in that mod's own ini and goes through its service, never through this
// mod's ini. There is one: the Trips tool's KeepGearInArenas. The owner missing or too old = the row is not listed.
bool OwnedRow(int i) { return kConfigOwner[i][0] != 0; }
bool OwnedListed(int i) { return BrTripsKeepGear() >= 0 && !strcmp(kConfigOwner[i], "Trips") && !strcmp(kConfigSettings[i].key, "KeepGearInArenas"); }
void OwnedRead() {
    for (int i = 0; i < kConfigN; ++i)
        if (OwnedRow(i)) g_configValues.values[(size_t)i] = {OwnedListed(i) ? (BrTripsKeepGear() ? "1" : "0") : kConfigSettings[i].initial, false};
}
bool OwnedSet(int i, const std::string& value) {  // true = changed
    auto& v = g_configValues.values[(size_t)i];
    if (!OwnedListed(i) || v.text == value || !BrTripsKeepGearSet(value != "0")) return false;
    v = {value, false};  // not "changed": this mod's save must not write it
    return true;
}
