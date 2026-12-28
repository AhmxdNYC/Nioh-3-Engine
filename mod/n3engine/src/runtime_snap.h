// runtime_snap.h - pure JSON formatting for Core's real runtime capture (<engine root>\Nioh3Runtime.json).
// No Windows calls; tested offline in svc_test.cpp and end-to-end in loader_smoke.exe.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string>
#include <vector>

namespace n3rt {

inline void JsonEsc(std::string& out, const char* s) {
    out.push_back('"');
    for (; s && *s; ++s) {
        const unsigned char c = (unsigned char)*s;
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\b') out += "\\b";
        else if (c == '\f') out += "\\f";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
        else out.push_back((char)c);
    }
    out.push_back('"');
}

inline const char* ModKindName(int kind) {
    switch (kind) {
        case 1: return "core";
        case 2: return "tool";
        case 3: return "performance";
        case 4: return "mod";
        case 5: return "plugin";
        default: return "other";
    }
}

inline const char* ModStateName(int state) {
    switch (state) {
        case 0: return "waiting";
        case 1: return "loading";
        case 2: return "loaded";
        case 3: return "off";
        case 4: return "missing";
        case 5: return "failed";
        case 6: return "faulted";
        case 7: return "skipped";
        default: return "unknown";
    }
}

struct ModRow {
    std::string name, version, file, kind, state;
    uint32_t flags = 0, fault_code = 0;
    uint64_t image = 0, file_size = 0;
    int live_flag = -1;  // -1 = no [Mods] flag registered, 0 = off, 1 = on
};

struct SvcRow {
    std::string name, owner;
    uint32_t version = 0, size = 0;
    bool watched = false;
    std::vector<std::string> acquired_by;
    std::vector<std::string> called_by;
};

struct HookRow {
    uint64_t rva = 0;
    uint32_t len = 0;
    std::string owner;
};

struct TickRow {
    int handle = 0, order = 0;
    std::string owner;
    bool active = false, faulted = false;
    uint64_t calls = 0;
};

struct ComboRow {
    std::string mod, partner, text;
    bool on = false;
    int mod_state = 0, partner_state = 0;
};

struct CtxRow {
    std::string key;
    int64_t value = 0;
};

struct FlagRow {
    std::string name;
    int value = 0;
};

struct Snapshot {
    std::string captured_utc;
    uint32_t pid = 0;
    uint64_t uptime_ms = 0;
    uint64_t game_base = 0;
    uint64_t game_size = 0;
    uint32_t ini_generation = 0;
    int tick_state = 0;
    bool exiting = false;
    std::vector<ModRow> modules;
    std::vector<SvcRow> services;
    std::vector<HookRow> hooks;
    std::vector<TickRow> ticks;
    std::vector<ComboRow> combos;
    std::vector<CtxRow> ctx;
    std::vector<FlagRow> live_flags;
};

inline std::string FormatJson(const Snapshot& s) {
    std::string o;
    o.reserve(8192);
    char b[64];
    o += "{\n";
    o += "  \"schema\": 1,\n";
    o += "  \"source\": \"core_live\",\n";
    o += "  \"captured_utc\": "; JsonEsc(o, s.captured_utc.c_str()); o += ",\n";
    snprintf(b, sizeof b, "  \"pid\": %u,\n", s.pid); o += b;
    snprintf(b, sizeof b, "  \"uptime_ms\": %llu,\n", (unsigned long long)s.uptime_ms); o += b;
    snprintf(b, sizeof b, "  \"game_base\": \"0x%llX\",\n", (unsigned long long)s.game_base); o += b;
    snprintf(b, sizeof b, "  \"game_size\": %llu,\n", (unsigned long long)s.game_size); o += b;
    snprintf(b, sizeof b, "  \"ini_generation\": %u,\n", s.ini_generation); o += b;
    snprintf(b, sizeof b, "  \"tick_state\": %d,\n", s.tick_state); o += b;
    o += "  \"exiting\": "; o += (s.exiting ? "true" : "false"); o += ",\n";

    o += "  \"modules\": [\n";
    for (size_t i = 0; i < s.modules.size(); ++i) {
        const auto& m = s.modules[i];
        o += "    {\"name\": "; JsonEsc(o, m.name.c_str());
        o += ", \"kind\": "; JsonEsc(o, m.kind.c_str());
        o += ", \"state\": "; JsonEsc(o, m.state.c_str());
        o += ", \"version\": "; JsonEsc(o, m.version.c_str());
        o += ", \"file\": "; JsonEsc(o, m.file.c_str());
        snprintf(b, sizeof b, ", \"flags\": %u, \"fault_code\": %u, \"image\": \"0x%llX\", \"file_size\": %llu, \"live_flag\": %d}%s\n",
                 m.flags, m.fault_code, (unsigned long long)m.image, (unsigned long long)m.file_size, m.live_flag,
                 i + 1 < s.modules.size() ? "," : "");
        o += b;
    }
    o += "  ],\n";

    o += "  \"services\": [\n";
    for (size_t i = 0; i < s.services.size(); ++i) {
        const auto& sv = s.services[i];
        o += "    {\"name\": "; JsonEsc(o, sv.name.c_str());
        o += ", \"owner\": "; JsonEsc(o, sv.owner.c_str());
        snprintf(b, sizeof b, ", \"version\": %u, \"size\": %u, \"watched\": %s, \"acquired_by\": [",
                 sv.version, sv.size, sv.watched ? "true" : "false");
        o += b;
        for (size_t j = 0; j < sv.acquired_by.size(); ++j) {
            if (j) o += ", ";
            JsonEsc(o, sv.acquired_by[j].c_str());
        }
        o += "], \"called_by\": [";
        for (size_t j = 0; j < sv.called_by.size(); ++j) {
            if (j) o += ", ";
            JsonEsc(o, sv.called_by[j].c_str());
        }
        o += "]}";
        o += (i + 1 < s.services.size() ? ",\n" : "\n");
    }
    o += "  ],\n";

    o += "  \"hooks\": [\n";
    for (size_t i = 0; i < s.hooks.size(); ++i) {
        const auto& h = s.hooks[i];
        snprintf(b, sizeof b, "    {\"rva\": \"+0x%llX\", \"len\": %u, \"owner\": ", (unsigned long long)h.rva, h.len);
        o += b;
        JsonEsc(o, h.owner.c_str());
        o += (i + 1 < s.hooks.size() ? "},\n" : "}\n");
    }
    o += "  ],\n";

    o += "  \"ticks\": [\n";
    for (size_t i = 0; i < s.ticks.size(); ++i) {
        const auto& t = s.ticks[i];
        snprintf(b, sizeof b, "    {\"handle\": %d, \"order\": %d, \"owner\": ", t.handle, t.order);
        o += b;
        JsonEsc(o, t.owner.c_str());
        snprintf(b, sizeof b, ", \"active\": %s, \"faulted\": %s, \"calls\": %llu}%s\n",
                 t.active ? "true" : "false", t.faulted ? "true" : "false", (unsigned long long)t.calls,
                 i + 1 < s.ticks.size() ? "," : "");
        o += b;
    }
    o += "  ],\n";

    o += "  \"combos\": [\n";
    for (size_t i = 0; i < s.combos.size(); ++i) {
        const auto& c = s.combos[i];
        o += "    {\"mod\": "; JsonEsc(o, c.mod.c_str());
        o += ", \"partner\": "; JsonEsc(o, c.partner.c_str());
        o += ", \"text\": "; JsonEsc(o, c.text.c_str());
        snprintf(b, sizeof b, ", \"on\": %s, \"mod_state\": %d, \"partner_state\": %d}%s\n",
                 c.on ? "true" : "false", c.mod_state, c.partner_state, i + 1 < s.combos.size() ? "," : "");
        o += b;
    }
    o += "  ],\n";

    o += "  \"ctx\": {\n";
    for (size_t i = 0; i < s.ctx.size(); ++i) {
        o += "    "; JsonEsc(o, s.ctx[i].key.c_str());
        snprintf(b, sizeof b, ": %lld%s\n", (long long)s.ctx[i].value, i + 1 < s.ctx.size() ? "," : "");
        o += b;
    }
    o += "  },\n";

    o += "  \"live_flags\": {\n";
    for (size_t i = 0; i < s.live_flags.size(); ++i) {
        o += "    "; JsonEsc(o, s.live_flags[i].name.c_str());
        snprintf(b, sizeof b, ": %d%s\n", s.live_flags[i].value, i + 1 < s.live_flags.size() ? "," : "");
        o += b;
    }
    o += "  }\n";
    o += "}\n";
    return o;
}

}  // namespace n3rt
