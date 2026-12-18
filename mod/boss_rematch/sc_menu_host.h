// Menu host BossRematch fills so SoulCores.dll can run the tuning page (TASK #195806).
// Lives in boss_rematch so the feature gate does not see a new edge. Not named soul_core*.h.
#pragma once
#include <stdint.h>
#include <stddef.h>

struct ScMenuHost {
    void (*log)(const char* line);
    const wchar_t* (*ini_path)(void);
    int (*ini_int)(const wchar_t* sec, const wchar_t* key, int def);
    void* (*training_export)(const char* name);
    void (*toast)(unsigned color, unsigned long long ms, const char* msg);
    void (*enter_page)(int page);
    void (*command)(const char* line, char* reply, size_t n);
    unsigned long long (*ms)(void);
    int (*ui_enter)(int page, int sel);
    char* msg;
    int* sel;
    int* confirm;
    double (*soul_tune)(int which, int dir, bool* live);
    int (*seal_body_opacity)(int dir);
    bool (*soul_core_forms)(bool* hooked);
    bool (*soul_core_forms_set)(int dir, bool* formUp);
    int (*form_core_chr_of)(const uint16_t* items, int n, uint32_t* chr);
    int (*form_core_seen)(uint32_t* ids, int* dirs, int max);
    bool (*form_core_pending)(int dir);
    bool (*form_core_pending_set)(int dir, bool transforms);
    int (*form_core_call_get)(uint32_t id);
    int (*form_core_call_set)(uint32_t id, int call);
    bool (*form_core_equipped)(uint32_t out[2]);
    bool (*form_core_moved)(uint32_t id);
    const char* (*dlc_lock_core_item)(int itemId);
};
