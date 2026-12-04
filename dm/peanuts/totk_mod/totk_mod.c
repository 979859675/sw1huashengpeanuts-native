#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "totk_mod.h"

#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef __GNUC__
#define TOTK_EXPORT __attribute__((visibility("default")))
#else
#define TOTK_EXPORT
#endif

static int64_t mod_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

static _Atomic int g_enabled = 0;
static pthread_mutex_t g_mod_mu = PTHREAD_MUTEX_INITIALIZER;
static char g_prefs_dir[512] = "";

// ---- Persistent & runtime cheat toggles ----
static int g_remember_cheats = 1;
static int g_infinite_health = 0;
static int g_infinite_stamina = 0;
static int g_hold_max_stamina = 0;
static float g_max_stamina_val = 1000.0f;
static float g_full_stamina_seen = 1000.0f;
static int g_infinite_battery = 0;
static int g_lock_rupees = 0;
static int32_t g_locked_rupees = 999999;
static int g_uh_infinite = 0;
static int g_unbreakable = 0;
static int g_item_mult_on = 0;
static int g_item_mult = 2;
static int g_buff_hold = 0;
static int32_t g_buff_hold_type = 14; // AttackUp
static int32_t g_buff_hold_lv = 3;
static float g_buff_hold_frames = 30.0f * 60.0f * 30.0f;
static uint64_t g_perk_mask[2] = {0, 0};
static int g_gravity_on = 0;
static float g_gravity_scale = 1.0f;
static int g_gravity_slot_paused = 0;
static int g_gravity_slot_failed = 0;
static int g_time_on = 0;
static float g_time_scale = 1.0f;

// ---- Runtime tracking state ----
typedef struct { uint64_t addr, owner; int32_t max_extra; } fuse_seen_t;
static fuse_seen_t g_fuse_seen[64];
static int g_nfuse_seen = 0;

typedef struct { uint32_t off; float val; const char *name; } uh_field_t;
static const uh_field_t kUhFields[6] = {
    {0xd0, 1000.0f, "MoveRangeFar"},   {0xdc, 1000.0f, "MoveRangeUpper"},   {0xd4, -1000.0f, "MoveRangeLower"},
    {0xbc, 1200.0f, "CancelFarRange"}, {0xcc, 1200.0f, "CancelUpperRange"}, {0xc0, -1200.0f, "CancelLowerRange"},
};
static uint64_t g_uh_applied = 0;
static float g_uh_saved[6] = {0};

static uint64_t g_perk_bits_addr = 0;
static uint64_t g_perk_orig[2] = {0, 0};
static uint64_t g_perk_written[2] = {0, 0};

typedef struct { char key[80]; int32_t total; } inv_snap_t;
static inv_snap_t g_inv_last[600];
static int g_inv_n = 0;
static uint64_t g_inv_last_proc = 0;
static _Atomic int g_inv_resnap = 1;
static int64_t g_inv_next_ms = 0;
static int64_t g_buff_next_ms = 0;
static int64_t g_perk_next_ms = 0;

// ---- Cook effect enum (index matches GameData CookBuff) ----
static const char *const kCookEnum[] = {
    "None", "ResistHot", "ResistBurn", "ResistCold", "ResistElectric", "ResitLightning", "ResistFreeze", "ResistAncient",
    "SwimSpeedUp", "DecreaseSwimStamina", "SpinAttack", "ClimbWaterfall", "ClimbSpeedUp", "ClimbSpeedUpOnlyHorizontaly",
    "AttackUp", "AttackUpCold", "AttackUpHot", "AttackUpThunderstorm", "AttackUpDark", "AttackUpBone", "QuietnessUp",
    "SandMoveUp", "SnowMoveUp", "WakeWind", "TwiceJump", "EmergencyAvoid", "DefenseUp", "AllSpeed", "MiasmaGuard",
    "MaskBokoblin", "MaskMoriblin", "MaskLizalfos", "MaskLynel", "YigaDisguise", "StalDisguise", "LifeRecover",
    "LifeMaxUp", "StaminaRecover", "ExStaminaMaxUp", "LifeRepair", "DivingMobilityUp", "NotSlippy", "Moisturizing",
    "LightEmission", "RupeeGuard", "FallResist", "SwordBeamUp", "VisualizeLife", "NightMoveSpeedUp", "NightGlow",
    "DecreaseWallJumpStamina", "DecreaseChargeAttackStamina", "EmitTerror", "NoBurning", "NoFallDamage", "NoSlip",
    "RupeeGuardRate", "MaskAll", "DecreaseZonauEnergy", "ZonauEnergyHealUp", "MaskHorablin", "MiasmaDefenseUp",
    "ChargePowerUpCold", "ChargePowerUpHot", "ChargePowerUpThunderstorm", "LightFootprint", "SoulPowerUpLightning",
    "SoulPowerUpWater", "SoulPowerUpWind", "SoulPowerUpFire", "SoulPowerUpSpirit", "EnableUseSwordBeam"
};
static const int kCookEnumCount = (int)(sizeof kCookEnum / sizeof kCookEnum[0]);

static int cook_enum_index(const char *id) {
    if (!id) return -1;
    for (int i = 0; i < kCookEnumCount; i++) {
        if (!strcmp(kCookEnum[i], id)) return i;
    }
    return -1;
}

static const char *cook_enum_name(int32_t idx) {
    if (idx >= 0 && idx < kCookEnumCount) return kCookEnum[idx];
    return "None";
}

// ---- INI persistence for remembered toggles ----
static void save_prefs_locked(void) {
    if (!g_prefs_dir[0] || !g_remember_cheats) return;
    char path[600];
    snprintf(path, sizeof path, "%s/totk_cheats.ini", g_prefs_dir);
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "infinite_health=%d\n", g_infinite_health);
    fprintf(f, "infinite_stamina=%d\n", g_infinite_stamina);
    fprintf(f, "hold_max_stamina=%d\n", g_hold_max_stamina);
    fprintf(f, "max_stamina=%.3f\n", g_max_stamina_val);
    fprintf(f, "infinite_battery=%d\n", g_infinite_battery);
    fprintf(f, "lock_rupees=%d\n", g_lock_rupees);
    fprintf(f, "locked_rupees=%d\n", g_locked_rupees);
    fprintf(f, "uh_infinite=%d\n", g_uh_infinite);
    fprintf(f, "unbreakable=%d\n", g_unbreakable);
    fprintf(f, "item_mult_on=%d\n", g_item_mult_on);
    fprintf(f, "item_mult=%d\n", g_item_mult);
    fprintf(f, "buff_hold=%d\n", g_buff_hold);
    fprintf(f, "buff_type=%d\n", g_buff_hold_type);
    fprintf(f, "buff_level=%d\n", g_buff_hold_lv);
    fprintf(f, "buff_frames=%.1f\n", g_buff_hold_frames);
    fprintf(f, "perk_lo=%llu\n", (unsigned long long)g_perk_mask[0]);
    fprintf(f, "perk_hi=%llu\n", (unsigned long long)g_perk_mask[1]);
    fprintf(f, "gravity_on=%d\n", g_gravity_on);
    fprintf(f, "gravity_scale=%.3f\n", g_gravity_scale);
    fprintf(f, "time_on=%d\n", g_time_on);
    fprintf(f, "time_scale=%.3f\n", g_time_scale);
    fclose(f);
}

static void apply_flag_locked(const char *k, const char *v) {
    if (!k || !v) return;
    if (!strcmp(k, "remember_cheats")) g_remember_cheats = atoi(v) != 0;
    else if (!strcmp(k, "infinite_health")) g_infinite_health = atoi(v) != 0;
    else if (!strcmp(k, "infinite_stamina")) g_infinite_stamina = atoi(v) != 0;
    else if (!strcmp(k, "hold_max_stamina")) g_hold_max_stamina = atoi(v) != 0;
    else if (!strcmp(k, "max_stamina")) {
        float x = strtof(v, NULL);
        if (x >= 200.0f && x <= 3000.0f) g_max_stamina_val = x;
    } else if (!strcmp(k, "infinite_battery")) g_infinite_battery = atoi(v) != 0;
    else if (!strcmp(k, "lock_rupees")) g_lock_rupees = atoi(v) != 0;
    else if (!strcmp(k, "locked_rupees")) {
        long r = strtol(v, NULL, 10);
        if (r < 0) r = 0;
        if (r > 999999) r = 999999;
        g_locked_rupees = (int32_t)r;
    } else if (!strcmp(k, "uh_infinite")) g_uh_infinite = atoi(v) != 0;
    else if (!strcmp(k, "unbreakable")) g_unbreakable = atoi(v) != 0;
    else if (!strcmp(k, "item_mult_on")) {
        int on = atoi(v) != 0;
        if (on != g_item_mult_on) atomic_store(&g_inv_resnap, 1);
        g_item_mult_on = on;
    } else if (!strcmp(k, "item_mult")) {
        int m = atoi(v);
        if (m < 2) m = 2;
        if (m > 10) m = 10;
        g_item_mult = m;
    } else if (!strcmp(k, "buff_hold")) {
        g_buff_hold = atoi(v) != 0;
        g_buff_next_ms = 0;
    } else if (!strcmp(k, "buff_type")) {
        int t = atoi(v);
        if (t == 0 && !isdigit((unsigned char)v[0])) {
            int idx = cook_enum_index(v);
            if (idx >= 0) t = idx;
        }
        if (t >= 0 && t < kCookEnumCount) g_buff_hold_type = t;
        g_buff_next_ms = 0;
    } else if (!strcmp(k, "buff_level")) {
        int lv = atoi(v);
        if (lv < 1) lv = 1;
        if (lv > 3) lv = 3;
        g_buff_hold_lv = lv;
        g_buff_next_ms = 0;
    } else if (!strcmp(k, "buff_frames")) {
        float f = strtof(v, NULL);
        if (f >= 30.0f && f <= 30.0f * 3600.0f) g_buff_hold_frames = f;
        g_buff_next_ms = 0;
    } else if (!strcmp(k, "perk_lo")) {
        g_perk_mask[0] = strtoull(v, NULL, 0);
        g_perk_next_ms = 0;
    } else if (!strcmp(k, "perk_hi")) {
        g_perk_mask[1] = strtoull(v, NULL, 0);
        g_perk_next_ms = 0;
    } else if (!strcmp(k, "perk_bit_set")) {
        int bit = -1, on = 0;
        if (sscanf(v, "%d:%d", &bit, &on) == 2 && bit >= 0 && bit < 128) {
            if (on) g_perk_mask[bit / 64] |= (1ULL << (bit % 64));
            else g_perk_mask[bit / 64] &= ~(1ULL << (bit % 64));
            g_perk_next_ms = 0;
        }
    } else if (!strcmp(k, "gravity_on")) {
        int was = g_gravity_on;
        g_gravity_on = atoi(v) != 0;
        if (was && !g_gravity_on) {
            float normal = 1.0f;
            uint64_t gaddr = totk_gravity_scale_addr(NULL);
            if (gaddr) totk_safe_write(gaddr, &normal, 4);
        }
    } else if (!strcmp(k, "gravity_scale")) {
        float x = strtof(v, NULL);
        if (x >= -5.0f && x <= 10.0f) g_gravity_scale = x;
    } else if (!strcmp(k, "time_on")) {
        int was = g_time_on;
        g_time_on = atoi(v) != 0;
        if (was && !g_time_on) {
            uint64_t saddr = totk_world_speed_addr(NULL);
            float normal[2] = {1.0f, 1.0f};
            if (saddr) totk_safe_write(saddr, normal, sizeof normal);
        }
    } else if (!strcmp(k, "time_scale")) {
        float x = strtof(v, NULL);
        if (x >= 0.0f && x <= 5.0f) g_time_scale = x;
    }
}

static void load_prefs_locked(void) {
    if (!g_prefs_dir[0] || !g_remember_cheats) return;
    char path[600];
    snprintf(path, sizeof path, "%s/totk_cheats.ini", g_prefs_dir);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *val = eq + 1;
        size_t vl = strlen(val);
        while (vl && (val[vl - 1] == '\n' || val[vl - 1] == '\r')) val[--vl] = 0;
        apply_flag_locked(line, val);
    }
    fclose(f);
}

// ---- Tick sub-systems ----
static float full_stamina_locked(void) {
    float max_f = 0.0f;
    if (totk_get_float("PlayerStatus.MaxStamina", &max_f) && max_f > g_full_stamina_seen && max_f <= 3000.0f) {
        g_full_stamina_seen = max_f;
    }
    return g_full_stamina_seen >= 200.0f ? g_full_stamina_seen : 1000.0f;
}

static void tick_ultrahand(int on) {
    if (!on && !g_uh_applied) return;
    uint64_t p = totk_ultrahand_params();
    if (!on) {
        if (p && p == g_uh_applied) {
            for (int i = 0; i < 6; i++) totk_safe_write(p + kUhFields[i].off, &g_uh_saved[i], 4);
        }
        g_uh_applied = 0;
        return;
    }
    if (!p) return;
    if (p != g_uh_applied) {
        int ok = 1;
        for (int i = 0; i < 6; i++) ok = ok && totk_safe_read(p + kUhFields[i].off, &g_uh_saved[i], 4);
        if (!ok) return;
        g_uh_applied = p;
    }
    for (int i = 0; i < 6; i++) {
        totk_safe_write(p + kUhFields[i].off, &kUhFields[i].val, 4);
    }
}

static void tick_hold_gear(void) {
    totk_gear_t list[64];
    int n = totk_gear_list(list, 64);
    for (int i = 0; i < n; i++) {
        const totk_gear_t *g = &list[i];
        int fi = -1;
        for (int j = 0; j < g_nfuse_seen; j++) {
            if (g_fuse_seen[j].addr == g->addr && g_fuse_seen[j].owner == g->owner) { fi = j; break; }
        }
        if (fi < 0) {
            if (g_nfuse_seen < 64) {
                fi = g_nfuse_seen++;
                g_fuse_seen[fi].addr = g->addr;
                g_fuse_seen[fi].owner = g->owner;
                g_fuse_seen[fi].max_extra = g->extra_life;
            }
        } else if (g->extra_life > g_fuse_seen[fi].max_extra) {
            g_fuse_seen[fi].max_extra = g->extra_life;
        }
        int32_t want_extra = fi >= 0 ? g_fuse_seen[fi].max_extra : g->extra_life;
        int32_t want_life = g->max_life > g->life ? g->max_life : g->life;
        if (g->life < g->max_life || g->extra_life < want_extra) {
            totk_set_gear_life(g, want_life, want_extra);
        }
    }
}

static void tick_buff(int64_t now, int hold, int32_t type, int32_t lv, float frames) {
    if (!hold || now < g_buff_next_ms) return;
    g_buff_next_ms = now + 1000;
    totk_cook_buff_t cur = {0};
    if (!totk_cook_buff_read(NULL, NULL, &cur)) return;
    if (cur.type != type || cur.level != lv || cur.frames < frames - 60.0f) {
        totk_apply_cook_buff(type, lv, frames);
    }
}

static void tick_weapon_perks(int64_t now, uint64_t mask0, uint64_t mask1) {
    if (now < g_perk_next_ms) return;
    g_perk_next_ms = now + 250;
    int any = (mask0 | mask1) != 0;
    if (!any && !g_perk_bits_addr) return;
    char wname[64] = {0};
    uint64_t bits = totk_held_weapon_perks(wname, NULL);

    if (g_perk_bits_addr && bits != g_perk_bits_addr) {
        uint64_t cur[2] = {0, 0};
        if (totk_safe_read(g_perk_bits_addr, cur, 16) && cur[0] == g_perk_written[0] && cur[1] == g_perk_written[1]) {
            totk_safe_write(g_perk_bits_addr, g_perk_orig, 16);
        }
        g_perk_bits_addr = 0;
    }
    if (!bits) return;
    if (!g_perk_bits_addr) {
        uint64_t cur[2] = {0, 0};
        if (!totk_safe_read(bits, cur, 16)) return;
        g_perk_bits_addr = bits;
        g_perk_orig[0] = cur[0];
        g_perk_orig[1] = cur[1];
    }
    uint64_t want[2] = {g_perk_orig[0] | mask0, g_perk_orig[1] | mask1};
    uint64_t cur[2] = {0, 0};
    if (totk_safe_read(bits, cur, 16) && (cur[0] != want[0] || cur[1] != want[1])) {
        totk_safe_write(bits, want, 16);
    }
    g_perk_written[0] = want[0];
    g_perk_written[1] = want[1];
    if (!any) g_perk_bits_addr = 0;
}

static void tick_item_multiplier(int64_t now, int on, int mult) {
    if (now < g_inv_next_ms) return;
    g_inv_next_ms = now + 100;
    if (!on || mult < 2) { g_inv_n = 0; return; }
    uint64_t proc = totk_link_proc();
    if (!proc) { g_inv_n = 0; return; }
    if (proc != g_inv_last_proc) { g_inv_last_proc = proc; g_inv_n = 0; }

    static const char *const pouches[4] = {"Material", "SpecialParts", "Arrow", "KeyItem"};
    inv_snap_t cur[600];
    int cur_n = 0;
    struct { const char *pouch; int slot; int cur_idx; int was, now; } ups[64];
    int nups = 0;

    totk_pouch_item_t buf[512];
    for (int pi = 0; pi < 4; pi++) {
        int used = 0, cap = 0;
        if (!totk_pouch_list_int(pouches[pi], "StockNum", buf, 512, &used, &cap)) return;
        for (int i = 0; i < used && i < 512; i++) {
            if (!strcmp(pouches[pi], "KeyItem") && strcmp(buf[i].name, "MinusRupee_00") != 0) continue;
            if (buf[i].value < 0) continue;
            char k[80];
            snprintf(k, sizeof k, "%s/%s", pouches[pi], buf[i].name);
            int idx = -1;
            for (int c = 0; c < cur_n; c++) {
                if (!strcmp(cur[c].key, k)) { idx = c; break; }
            }
            if (idx < 0 && cur_n < 600) {
                idx = cur_n++;
                snprintf(cur[idx].key, sizeof cur[idx].key, "%s", k);
                cur[idx].total = 0;
            }
            if (idx >= 0) cur[idx].total += buf[i].value;

            int was = 0;
            for (int l = 0; l < g_inv_n; l++) {
                if (!strcmp(g_inv_last[l].key, k)) { was = g_inv_last[l].total; break; }
            }
            if (g_inv_n > 0 && buf[i].value > was && nups < 64) {
                ups[nups].pouch = pouches[pi];
                ups[nups].slot = buf[i].slot;
                ups[nups].cur_idx = idx;
                ups[nups].was = was;
                ups[nups].now = buf[i].value;
                nups++;
            }
        }
    }

    int resnap = atomic_exchange(&g_inv_resnap, 0) || g_inv_n == 0 || nups > 8 || totk_pause_active(0);
    if (!resnap) {
        for (int u = 0; u < nups; u++) {
            int gain = ups[u].now - ups[u].was;
            int target = ups[u].now + gain * (mult - 1);
            if (target > TOTK_MAX_STACK) target = TOTK_MAX_STACK;
            if (target > ups[u].now && totk_set_pouch_int(ups[u].pouch, "StockNum", ups[u].slot, target)) {
                if (ups[u].cur_idx >= 0) cur[ups[u].cur_idx].total += (target - ups[u].now);
            }
        }
    }
    g_inv_n = cur_n;
    if (cur_n > 0) memcpy(g_inv_last, cur, (size_t)cur_n * sizeof(inv_snap_t));
}

void totk_mod_tick(void) {
    if (!atomic_load_explicit(&g_enabled, memory_order_relaxed)) return;
    if (!totk_version_ok()) return;

    totk_mem_warm_lookups(0);
    int64_t now = mod_now_ms();

    pthread_mutex_lock(&g_mod_mu);
    int inf_hp = g_infinite_health;
    int inf_stam = g_infinite_stamina;
    int hold_max_stam = g_hold_max_stamina;
    float max_stam_val = g_max_stamina_val;
    int inf_bat = g_infinite_battery;
    int lock_rup = g_lock_rupees;
    int32_t locked_rup = g_locked_rupees;
    int uh_inf = g_uh_infinite;
    int unbrk = g_unbreakable;
    int imult_on = g_item_mult_on;
    int imult = g_item_mult;
    int buff_hold = g_buff_hold;
    int32_t buff_type = g_buff_hold_type;
    int32_t buff_lv = g_buff_hold_lv;
    float buff_frames = g_buff_hold_frames;
    uint64_t mask0 = g_perk_mask[0], mask1 = g_perk_mask[1];
    int grav_on = g_gravity_on;
    float grav_scale = g_gravity_scale;
    int time_on = g_time_on;
    float time_scale = g_time_scale;
    pthread_mutex_unlock(&g_mod_mu);

    tick_item_multiplier(now, imult_on, imult);
    tick_buff(now, buff_hold, buff_type, buff_lv, buff_frames);
    tick_weapon_perks(now, mask0, mask1);
    tick_ultrahand(uh_inf);

    if (grav_on != g_gravity_slot_paused && !g_gravity_slot_failed) {
        int r = totk_pause_gravity_reset(grav_on);
        if (r == 1) g_gravity_slot_paused = grav_on;
        else if (r < 0) g_gravity_slot_failed = 1;
    }
    if (grav_on) {
        uint64_t gaddr = totk_gravity_scale_addr(NULL);
        if (gaddr) totk_safe_write(gaddr, &grav_scale, 4);
    }

    if (time_on) {
        uint64_t saddr = totk_world_speed_addr(NULL);
        if (saddr) {
            float s[2] = {time_scale, time_scale};
            totk_safe_write(saddr, s, sizeof s);
        }
    }

    if (unbrk) tick_hold_gear();

    if (inf_bat) {
        uint64_t baddr = 0; float cur_b = 0.0f, max_b = 0.0f;
        if (totk_battery_read(&baddr, &cur_b) && totk_get_float("PlayerStatus.MaxEnergy", &max_b) && max_b > 0.0f && cur_b < max_b) {
            totk_safe_write(baddr, &max_b, 4);
        }
    }

    if (hold_max_stam) {
        float cur_ms = 0.0f;
        if (totk_get_float("PlayerStatus.MaxStamina", &cur_ms) && fabsf(cur_ms - max_stam_val) > 0.5f) {
            totk_set_float("PlayerStatus.MaxStamina", max_stam_val);
        }
    }

    if (inf_stam) {
        uint64_t saddr = 0; float cur_s = 0.0f;
        if (totk_stamina_read(&saddr, &cur_s)) {
            if (cur_s > g_full_stamina_seen && cur_s <= 3000.0f) g_full_stamina_seen = cur_s;
            float full = full_stamina_locked();
            if (cur_s < full) totk_safe_write(saddr, &full, 4);
        }
    }

    if (lock_rup) {
        int32_t r = 0;
        if (totk_get_int("PlayerStatus.CurrentRupee", &r) && r != locked_rup) {
            totk_set_int("PlayerStatus.CurrentRupee", locked_rup);
        }
    }

    if (inf_hp) {
        int32_t life = 0, maxl = 0;
        uint64_t laddr = 0;
        if (totk_player_int("PlayerStatus.Life", &laddr, &life) &&
            totk_player_int("PlayerStatus.MaxLife", NULL, &maxl) &&
            life < maxl && maxl > 0) {
            totk_safe_write(laddr, &maxl, 4);
        }
    }
}

// ---- Exported Host API ----
TOTK_EXPORT void nxhost_totk_set_config(int enabled, const char *prefs_dir) {
    pthread_mutex_lock(&g_mod_mu);
    if (prefs_dir && prefs_dir[0]) snprintf(g_prefs_dir, sizeof g_prefs_dir, "%s", prefs_dir);
    if (enabled) load_prefs_locked();
    pthread_mutex_unlock(&g_mod_mu);
    atomic_store(&g_enabled, enabled ? 1 : 0);
}

TOTK_EXPORT void nxhost_totk_set_flag(const char *key, const char *val) {
    pthread_mutex_lock(&g_mod_mu);
    apply_flag_locked(key, val);
    if (g_remember_cheats && strcmp(key ? key : "", "remember_cheats") != 0) save_prefs_locked();
    pthread_mutex_unlock(&g_mod_mu);
}

TOTK_EXPORT int nxhost_totk_state(char *out, int cap) {
    if (!out || cap <= 0) return 0;
    int ver = totk_version_ok();
    int ready = totk_table_ready();
    float pos[3] = {0};
    int in_world = totk_link_pos(pos);
    int paused = totk_pause_active(0);

    int32_t hp = 0, max_hp = 0, ex_hp = 0, rup = 0;
    int has_hp = totk_player_int("PlayerStatus.Life", NULL, &hp);
    int has_max_hp = totk_player_int("PlayerStatus.MaxLife", NULL, &max_hp);
    totk_player_int("PlayerStatus.ExtraLife", NULL, &ex_hp);
    int has_rup = totk_get_int("PlayerStatus.CurrentRupee", &rup);

    float stam = 0, max_stam = 1000.0f;
    int has_stam = totk_stamina_read(NULL, &stam);
    totk_get_float("PlayerStatus.MaxStamina", &max_stam);

    float bat = 0, max_e = 3000.0f;
    int has_bat = totk_battery_read(NULL, &bat);
    totk_get_float("PlayerStatus.MaxEnergy", &max_e);

    totk_cook_buff_t cb = {0};
    int has_cb = totk_cook_buff_read(NULL, NULL, &cb);

    float wspeed = 1.0f, grav = 1.0f;
    int has_ws = totk_world_speed_addr(&wspeed) != 0;
    int has_gr = totk_gravity_scale_addr(&grav) != 0;
    int uh_ready = totk_ultrahand_params() != 0;

    char held_w[64] = {0};
    uint64_t held_addr = totk_held_weapon_perks(held_w, NULL);
    int32_t vw = 0, vb = 0, vs = 0, ew = -1, eb = -1, es = -1;
    totk_get_int_array("Pouch.Weapon.ValidNum", 0, 0, &vw);
    totk_get_int_array("Pouch.Bow.ValidNum", 0, 0, &vb);
    totk_get_int_array("Pouch.Shield.ValidNum", 0, 0, &vs);
    totk_get_int_array("Pouch.Weapon.EquipIndex", 0, 0, &ew);
    totk_get_int_array("Pouch.Bow.EquipIndex", 0, 0, &eb);
    totk_get_int_array("Pouch.Shield.EquipIndex", 0, 0, &es);

    int towers_on = 0;
    for (int t = 1; t <= 15; t++) {
        char k[40]; int b = 0;
        snprintf(k, sizeof k, "IsActivateCannon.Tower%02d", t);
        if (totk_get_bool(k, &b) && b) towers_on++;
    }

    char diag[256] = {0};
    totk_mem_diag(diag, sizeof diag);

    pthread_mutex_lock(&g_mod_mu);
    int n = snprintf(out, (size_t)cap,
        "enabled=%d\nbuild_ok=%d\nready=%d\nin_world=%d\npaused=%d\n"
        "status=%s\ndiag=%s\n"
        "has_hp=%d\nhearts_life=%d\nhearts_max=%d\nhearts_extra=%d\n"
        "has_stamina=%d\nstamina=%.1f\nmax_stamina=%.1f\n"
        "has_battery=%d\nbattery=%.1f\nmax_energy=%.1f\n"
        "has_rupees=%d\nrupees=%d\n"
        "has_buff=%d\nbuff_type=%d\nbuff_name=%s\nbuff_level=%d\nbuff_frames=%.1f\n"
        "has_ws=%d\nworld_speed=%.3f\nhas_grav=%d\ngravity=%.3f\nuh_ready=%d\n"
        "held_weapon=%s\nheld_ready=%d\n"
        "valid_weapon=%d\nvalid_bow=%d\nvalid_shield=%d\n"
        "equip_weapon=%d\nequip_bow=%d\nequip_shield=%d\n"
        "towers_on=%d\n"
        "f_remember=%d\nf_inf_hp=%d\nf_inf_stam=%d\nf_hold_stam=%d\nf_max_stam=%.1f\n"
        "f_inf_bat=%d\nf_lock_rup=%d\nf_locked_rup=%d\n"
        "f_uh_inf=%d\nf_unbrk=%d\nf_mult_on=%d\nf_mult=%d\n"
        "f_buff_hold=%d\nf_buff_type=%d\nf_buff_lv=%d\nf_buff_frames=%.1f\n"
        "f_perk_lo=%llu\nf_perk_hi=%llu\n"
        "f_grav_on=%d\nf_grav_scale=%.3f\nf_time_on=%d\nf_time_scale=%.3f\n",
        atomic_load(&g_enabled), ver, ready, in_world, paused,
        totk_mem_status(), diag,
        (has_hp && has_max_hp), hp, max_hp, ex_hp,
        has_stam, stam, max_stam,
        has_bat, bat, max_e,
        has_rup, rup,
        has_cb, cb.type, cook_enum_name(cb.type), cb.level, cb.frames,
        has_ws, wspeed, has_gr, grav, uh_ready,
        held_w, held_addr != 0,
        vw, vb, vs, ew, eb, es,
        towers_on,
        g_remember_cheats, g_infinite_health, g_infinite_stamina, g_hold_max_stamina, g_max_stamina_val,
        g_infinite_battery, g_lock_rupees, g_locked_rupees,
        g_uh_infinite, g_unbreakable, g_item_mult_on, g_item_mult,
        g_buff_hold, g_buff_hold_type, g_buff_hold_lv, g_buff_hold_frames,
        (unsigned long long)g_perk_mask[0], (unsigned long long)g_perk_mask[1],
        g_gravity_on, g_gravity_scale, g_time_on, g_time_scale);
    pthread_mutex_unlock(&g_mod_mu);
    return n > 0 ? (n < cap ? n : cap - 1) : 0;
}

static int pouch_remove_item(const char *pouch, const char *id, int count, char *out, int out_cap) {
    totk_pouch_item_t have[512];
    int used = 0, cap = 0;
    if (!totk_pouch_list_int(pouch, "StockNum", have, 512, &used, &cap)) {
        snprintf(out, (size_t)out_cap, "未找到背包数据，请先进入游戏");
        return 0;
    }
    int slot = -1;
    for (int i = 0; i < used; i++) {
        if (have[i].slot != i) {
            snprintf(out, (size_t)out_cap, "背包索引不连续，已跳过");
            return 0;
        }
        if (!strcmp(have[i].name, id)) slot = i;
    }
    if (slot < 0) {
        snprintf(out, (size_t)out_cap, "背包中已无此物品");
        return 0;
    }
    int left = have[slot].value - count;
    if (count > 0 && left > 0) {
        int ok = totk_set_pouch_int(pouch, "StockNum", slot, left);
        atomic_store(&g_inv_resnap, 1);
        snprintf(out, (size_t)out_cap, ok ? "已调整为 %d" : "写入失败", left);
        return ok;
    }
    static const uint32_t kMatCols[2] = {0xb532a540u, 0xe50dcb79u};
    static const uint32_t kPartCols[1] = {0x3bdba89cu};
    const uint32_t *cols = !strcmp(pouch, "Material") ? kMatCols : !strcmp(pouch, "SpecialParts") ? kPartCols : NULL;
    int ncols = !strcmp(pouch, "Material") ? 2 : !strcmp(pouch, "SpecialParts") ? 1 : 0;

    int last = used - 1;
    int ok = 1;
    for (int s = slot; s < last && ok; s++) {
        ok = totk_set_pouch_int(pouch, "StockNum", s, have[s + 1].value) &&
             totk_set_pouch_name(pouch, s, have[s + 1].name);
        for (int c = 0; c < ncols && ok; c++) {
            int32_t v = -1;
            ok = totk_get_int_array(NULL, cols[c], s + 1, &v) && totk_set_int_array(NULL, cols[c], s, v);
        }
    }
    if (ok) ok = totk_set_pouch_name(pouch, last, "") && totk_set_pouch_int(pouch, "StockNum", last, -1);
    for (int c = 0; c < ncols && ok; c++) totk_set_int_array(NULL, cols[c], last, -1);

    char eq_key[64];
    snprintf(eq_key, sizeof eq_key, "Pouch.%s.EquipIndex", pouch);
    int32_t eq = -1;
    if (ok && totk_get_int_array(eq_key, 0, 0, &eq) && eq >= slot) {
        totk_set_int_array(eq_key, 0, 0, eq == slot ? -1 : eq - 1);
    }
    atomic_store(&g_inv_resnap, 1);
    snprintf(out, (size_t)out_cap, ok ? "已从背包移除" : "移除失败");
    return ok;
}

TOTK_EXPORT int nxhost_totk_action(const char *cmd, const char *arg1, const char *arg2, int i1, int i2, int i3, char *out, int out_cap) {
    (void)i3;
    char dummy[128];
    if (!out || out_cap <= 0) { out = dummy; out_cap = sizeof dummy; }
    out[0] = 0;
    if (!cmd) return 0;

    if (!strcmp(cmd, "warm_scan")) {
        totk_mem_warm_lookups(1);
        snprintf(out, (size_t)out_cap, "ok");
        return 1;
    }
    if (!strcmp(cmd, "refill_hearts")) {
        int32_t maxl = 0;
        if (!totk_player_int("PlayerStatus.MaxLife", NULL, &maxl) || !totk_set_player_int("PlayerStatus.Life", maxl)) {
            snprintf(out, (size_t)out_cap, "未找到生命值数据");
            return 0;
        }
        snprintf(out, (size_t)out_cap, "已回满生命值");
        return 1;
    }
    if (!strcmp(cmd, "set_max_hearts")) {
        int32_t q = i1 * 4;
        if (q < 4) q = 4;
        if (q > 160) q = 160;
        int ok = totk_set_player_int("PlayerStatus.MaxLife", q) && totk_set_int("PlayerStatus.MaxLife", q);
        if (ok) {
            int32_t life = 0;
            if (totk_player_int("PlayerStatus.Life", NULL, &life) && life > q) totk_set_player_int("PlayerStatus.Life", q);
        }
        snprintf(out, (size_t)out_cap, ok ? "心之容器已设为 %d 颗" : "未找到生命值上限", q / 4);
        return ok;
    }
    if (!strcmp(cmd, "set_yellow_hearts")) {
        int32_t q = i1 * 4;
        if (q < 0) q = 0;
        if (q > 120) q = 120;
        int ok = totk_set_player_int("PlayerStatus.ExtraLife", q) && totk_set_int("PlayerStatus.ExtraLife", q);
        snprintf(out, (size_t)out_cap, ok ? "额外黄心已设为 %d 颗" : "未找到黄心字段", q / 4);
        return ok;
    }
    if (!strcmp(cmd, "refill_stamina")) {
        uint64_t addr = 0;
        if (!totk_stamina_read(&addr, NULL)) {
            snprintf(out, (size_t)out_cap, "未找到精力数据");
            return 0;
        }
        pthread_mutex_lock(&g_mod_mu);
        float full = full_stamina_locked();
        pthread_mutex_unlock(&g_mod_mu);
        int ok = totk_safe_write(addr, &full, 4);
        snprintf(out, (size_t)out_cap, ok ? "已回满精力" : "写入失败");
        return ok;
    }
    if (!strcmp(cmd, "set_max_stamina")) {
        float val = (float)i1;
        if (val < 200.0f) val = 200.0f;
        if (val > 3000.0f) val = 3000.0f;
        int ok = totk_set_float("PlayerStatus.MaxStamina", val);
        if (ok) {
            pthread_mutex_lock(&g_mod_mu);
            g_max_stamina_val = val;
            g_full_stamina_seen = val;
            if (g_remember_cheats) save_prefs_locked();
            pthread_mutex_unlock(&g_mod_mu);
            uint64_t addr = 0;
            if (totk_stamina_read(&addr, NULL)) totk_safe_write(addr, &val, 4);
        }
        snprintf(out, (size_t)out_cap, ok ? "精力上限已设为 %.1f 圈" : "未找到精力上限", val / 1000.0f);
        return ok;
    }
    if (!strcmp(cmd, "refill_battery")) {
        uint64_t baddr = 0; float max_b = 0.0f;
        if (!totk_battery_read(&baddr, NULL) || !totk_get_float("PlayerStatus.MaxEnergy", &max_b)) {
            snprintf(out, (size_t)out_cap, "未找到电池数据");
            return 0;
        }
        int ok = totk_safe_write(baddr, &max_b, 4) && totk_set_float("PlayerStatus.Energy", max_b);
        snprintf(out, (size_t)out_cap, ok ? "已充满左纳乌电池" : "写入失败");
        return ok;
    }
    if (!strcmp(cmd, "set_battery_cells")) {
        int cells = i1 < 1 ? 1 : (i1 > 48 ? 48 : i1);
        float new_max = (float)cells * 1000.0f;
        float old_max = 0.0f, cur_b = 0.0f;
        totk_get_float("PlayerStatus.MaxEnergy", &old_max);
        uint64_t baddr = 0;
        totk_battery_read(&baddr, &cur_b);
        int ok = totk_set_float("PlayerStatus.MaxEnergy", new_max);
        if (ok && (new_max > old_max || cur_b > new_max)) {
            if (baddr) totk_safe_write(baddr, &new_max, 4);
            totk_set_float("PlayerStatus.Energy", new_max);
        }
        snprintf(out, (size_t)out_cap, ok ? "电池格数已设为 %d 格" : "未找到电池上限", cells);
        return ok;
    }
    if (!strcmp(cmd, "set_rupees")) {
        int32_t v = i1 < 0 ? 0 : (i1 > 999999 ? 999999 : i1);
        int ok = totk_set_int("PlayerStatus.CurrentRupee", v);
        if (ok) {
            pthread_mutex_lock(&g_mod_mu);
            g_locked_rupees = v;
            if (g_remember_cheats) save_prefs_locked();
            pthread_mutex_unlock(&g_mod_mu);
        }
        snprintf(out, (size_t)out_cap, ok ? "卢比已设为 %d" : "未找到卢比数据", v);
        return ok;
    }
    if (!strcmp(cmd, "add_rupees")) {
        int32_t cur = 0;
        if (!totk_get_int("PlayerStatus.CurrentRupee", &cur)) {
            snprintf(out, (size_t)out_cap, "未找到卢比数据");
            return 0;
        }
        int64_t sum = (int64_t)cur + (int64_t)i1;
        if (sum < 0) sum = 0;
        if (sum > 999999) sum = 999999;
        int ok = totk_set_int("PlayerStatus.CurrentRupee", (int32_t)sum);
        if (ok) {
            pthread_mutex_lock(&g_mod_mu);
            g_locked_rupees = (int32_t)sum;
            pthread_mutex_unlock(&g_mod_mu);
        }
        snprintf(out, (size_t)out_cap, ok ? "当前卢比：%lld" : "写入失败", (long long)sum);
        return ok;
    }
    if (!strcmp(cmd, "apply_buff")) {
        int type = cook_enum_index(arg1);
        if (type <= 0) { snprintf(out, (size_t)out_cap, "无效增益类型"); return 0; }
        int lv = i1 < 1 ? 1 : (i1 > 3 ? 3 : i1);
        int secs = i2 < 1 ? 60 : (i2 > 3600 ? 3600 : i2);
        float frames = (float)secs * 30.0f;
        int ok = totk_apply_cook_buff(type, lv, frames);
        if (ok) {
            pthread_mutex_lock(&g_mod_mu);
            g_buff_hold_type = type;
            g_buff_hold_lv = lv;
            g_buff_hold_frames = frames;
            if (g_remember_cheats) save_prefs_locked();
            pthread_mutex_unlock(&g_mod_mu);
        }
        snprintf(out, (size_t)out_cap, ok ? "已施加料理增益" : "未找到增益组件");
        return ok;
    }
    if (!strcmp(cmd, "clear_buff")) {
        pthread_mutex_lock(&g_mod_mu);
        g_buff_hold = 0;
        if (g_remember_cheats) save_prefs_locked();
        pthread_mutex_unlock(&g_mod_mu);
        int ok = totk_apply_cook_buff(0, 0, 0.0f);
        snprintf(out, (size_t)out_cap, ok ? "已清除当前料理增益" : "未找到增益组件");
        return ok;
    }
    if (!strcmp(cmd, "create_meal")) {
        // arg1 = dishId, arg2 = "EffectEnum|level|seconds|count", i1 = quarterHearts
        if (!arg1 || !arg1[0] || !arg2) return 0;
        char fx_id[64] = "None";
        int lv = 0, secs = 0, cnt = 1;
        char buf2[128];
        snprintf(buf2, sizeof buf2, "%s", arg2);
        char *p1 = strchr(buf2, '|');
        if (p1) {
            *p1++ = 0;
            snprintf(fx_id, sizeof fx_id, "%.63s", buf2);
            sscanf(p1, "%d|%d|%d", &lv, &secs, &cnt);
        } else {
            snprintf(fx_id, sizeof fx_id, "%.63s", buf2);
        }
        if (cnt < 1) cnt = 1;
        if (cnt > 99) cnt = 99;
        int used = 0, cap = 0;
        if (!totk_pouch_list_names("Food", NULL, 0, &used, &cap)) {
            snprintf(out, (size_t)out_cap, "未找到料理背包");
            return 0;
        }
        if (used >= cap) {
            snprintf(out, (size_t)out_cap, "料理背包已满 (%d/%d)", used, cap);
            return 0;
        }
        int slot = used;
        int qh = i1 < 0 ? 0 : (i1 > 160 ? 160 : i1);
        int ok = totk_set_pouch_int("Food", "StockNum", slot, cnt) &&
                 totk_set_pouch_int("Food", "Price", slot, 10) &&
                 totk_set_pouch_int("Food", "LifeRecover", slot, qh) &&
                 totk_set_pouch_int("Food", "Effect.Level", slot, lv) &&
                 totk_set_pouch_int("Food", "Effect.Time", slot, secs) &&
                 totk_set_enum_array("Pouch.Food.Content.Effect.Type", slot, totk_hash32(fx_id));
        for (int k = 0; k < 5 && ok; k++) {
            ok = totk_set_str_array("Pouch.Food.Content.MaterialName", slot * 5 + k, "");
        }
        if (ok) ok = totk_set_pouch_name("Food", slot, arg1);
        snprintf(out, (size_t)out_cap, ok ? "已将料理放入背包第 %d 格" : "制作料理失败", slot + 1);
        return ok;
    }
    if (!strcmp(cmd, "repair_loaded_gear")) {
        totk_gear_t list[64];
        int n = totk_gear_list(list, 64), rep = 0;
        for (int i = 0; i < n; i++) {
            int32_t want = list[i].max_life > list[i].life ? list[i].max_life : list[i].life;
            if (list[i].life < want && totk_set_gear_life(&list[i], want, list[i].extra_life)) rep++;
        }
        snprintf(out, (size_t)out_cap, "已修复 %d 件场景中装备耐久", rep);
        return 1;
    }
    if (!strcmp(cmd, "repair_pouch_slot")) {
        // arg1 = Weapon/Bow/Shield, i1 = slot, i2 = fullLife
        if (!arg1 || i1 < 0 || i2 <= 0) return 0;
        int ok = totk_set_pouch_int(arg1, "Life", i1, i2);
        char nm[65] = {0};
        char nkey[64];
        snprintf(nkey, sizeof nkey, "Pouch.%s.Content.Name", arg1);
        if (totk_get_str_array(nkey, i1, nm, sizeof nm) && nm[0]) {
            totk_gear_t list[64];
            int n = totk_gear_list(list, 64);
            for (int k = 0; k < n; k++) {
                if (!strcmp(list[k].name, nm)) totk_set_gear_life(&list[k], i2, list[k].extra_life);
            }
        }
        snprintf(out, (size_t)out_cap, ok ? "已修满该装备耐久 (%d)" : "修复失败", i2);
        return ok;
    }
    if (!strcmp(cmd, "add_gear")) {
        // arg1 = Weapon/Bow/Shield/Armor, arg2 = id, i1 = maxLife
        if (!arg1 || !arg2 || !arg2[0]) return 0;
        char names[256][65];
        int used = 0, cap = 0;
        if (!totk_pouch_list_names(arg1, names, 256, &used, &cap)) {
            snprintf(out, (size_t)out_cap, "未找到装备背包");
            return 0;
        }
        int armor = !strcmp(arg1, "Armor");
        int bow = !strcmp(arg1, "Bow");
        int weapon = !strcmp(arg1, "Weapon");
        int32_t usable = cap;
        if (!armor) {
            char vkey[64];
            snprintf(vkey, sizeof vkey, "Pouch.%s.ValidNum", arg1);
            totk_get_int_array(vkey, 0, 0, &usable);
        } else {
            for (int i = 0; i < used && i < 256; i++) {
                if (!strcmp(names[i], arg2)) {
                    snprintf(out, (size_t)out_cap, "防具袋中已有该防具");
                    return 0;
                }
            }
        }
        if (used >= usable || used >= cap) {
            snprintf(out, (size_t)out_cap, "%s格已满 (%d/%d)，请先扩容", arg1, used, usable);
            return 0;
        }
        int slot = used;
        int ok = 1;
        if (!armor) {
            int life = i1 > 0 ? i1 : 20;
            char fx_key[64];
            snprintf(fx_key, sizeof fx_key, "Pouch.%s.Content.Effect.Type", arg1);
            ok = totk_set_pouch_int(arg1, "Life", slot, life) &&
                 totk_set_pouch_int(arg1, "Effect.Value", slot, 0) &&
                 totk_set_enum_array(fx_key, slot, totk_hash32("None"));
            if (ok && !bow) ok = totk_set_pouch_int(arg1, "ExtraLife", slot, 0);
            if (ok && weapon) ok = totk_set_int_array(NULL, 0x6796852bu, slot, 0);
        } else {
            uint32_t none_h = totk_hash32("None");
            if (!totk_set_enum_array("Pouch.Armor.Content.ColorVariation", slot, none_h)) {
                totk_set_int_array("Pouch.Armor.Content.ColorVariation", 0, slot, (int32_t)none_h);
            }
        }
        if (ok) ok = totk_set_pouch_name(arg1, slot, arg2);
        snprintf(out, (size_t)out_cap, ok ? "已发放到背包第 %d 格" : "发放装备失败", slot + 1);
        return ok;
    }
    if (!strcmp(cmd, "set_pouch_slots")) {
        if (!arg1) return 0;
        int max_lim = !strcmp(arg1, "Bow") ? 14 : 20;
        int v = i1 < 1 ? 1 : (i1 > max_lim ? max_lim : i1);
        char vkey[64];
        snprintf(vkey, sizeof vkey, "Pouch.%s.ValidNum", arg1);
        int ok = totk_set_int_array(vkey, 0, 0, v);
        snprintf(out, (size_t)out_cap, ok ? "格数上限已设为 %d" : "修改格数失败", v);
        return ok;
    }
    if (!strcmp(cmd, "set_pouch_life")) {
        if (!arg1 || i1 < 0 || i2 < 1) return 0;
        int ok = totk_set_pouch_int(arg1, "Life", i1, i2);
        char nm[65] = {0}, nkey[64];
        snprintf(nkey, sizeof nkey, "Pouch.%s.Content.Name", arg1);
        if (totk_get_str_array(nkey, i1, nm, sizeof nm) && nm[0]) {
            totk_gear_t list[64];
            int n = totk_gear_list(list, 64);
            for (int k = 0; k < n; k++) {
                if (!strcmp(list[k].name, nm)) totk_set_gear_life(&list[k], i2, list[k].extra_life);
            }
        }
        snprintf(out, (size_t)out_cap, ok ? "耐久已更新为 %d" : "更新耐久失败", i2);
        return ok;
    }
    if (!strcmp(cmd, "set_pouch_bonus")) {
        if (!arg1 || !arg2 || i1 < 0) return 0;
        char ekey[64];
        snprintf(ekey, sizeof ekey, "Pouch.%s.Content.Effect.Type", arg1);
        int ok = totk_set_enum_array(ekey, i1, totk_hash32(arg2)) &&
                 totk_set_pouch_int(arg1, "Effect.Value", i1, !strcmp(arg2, "None") ? 0 : i2);
        snprintf(out, (size_t)out_cap, ok ? "已写入词条" : "写入词条失败");
        return ok;
    }
    if (!strcmp(cmd, "set_pouch_fuse_life")) {
        if (i1 < 0 || i2 < 0) return 0;
        int ok = totk_set_pouch_int("Weapon", "ExtraLife", i1, i2);
        totk_set_pouch_int("Weapon", "RecordExtraLife", i1, i2);
        char nm[65] = {0};
        if (totk_get_str_array("Pouch.Weapon.Content.Name", i1, nm, sizeof nm) && nm[0]) {
            totk_gear_t list[64];
            int n = totk_gear_list(list, 64);
            for (int k = 0; k < n; k++) {
                if (!strcmp(list[k].name, nm)) totk_set_gear_life(&list[k], list[k].life, i2);
            }
        }
        snprintf(out, (size_t)out_cap, ok ? "余料耐久已设为 %d" : "写入失败", i2);
        return ok;
    }
    if (!strcmp(cmd, "add_stack_item")) {
        // arg1 = Material/SpecialParts/Arrow/KeyItem, arg2 = id, i1 = amount
        if (!arg1 || !arg2 || !arg2[0]) return 0;
        int amt = i1 < 1 ? 1 : (i1 > TOTK_MAX_STACK ? TOTK_MAX_STACK : i1);
        totk_pouch_item_t have[512];
        int used = 0, cap = 0;
        if (!totk_pouch_list_int(arg1, "StockNum", have, 512, &used, &cap)) {
            snprintf(out, (size_t)out_cap, "未找到背包数据");
            return 0;
        }
        for (int i = 0; i < used && i < 512; i++) {
            if (!strcmp(have[i].name, arg2)) {
                int base = have[i].value > 0 ? have[i].value : 0;
                int next = base + amt;
                if (next > TOTK_MAX_STACK) next = TOTK_MAX_STACK;
                int ok = totk_set_pouch_int(arg1, "StockNum", have[i].slot, next);
                atomic_store(&g_inv_resnap, 1);
                snprintf(out, (size_t)out_cap, ok ? "数量已增加至 %d" : "写入失败", next);
                return ok;
            }
        }
        if (used >= cap) {
            snprintf(out, (size_t)out_cap, "背包已满 (%d/%d)", used, cap);
            return 0;
        }
        int ok = totk_set_pouch_int(arg1, "StockNum", used, amt) && totk_set_pouch_name(arg1, used, arg2);
        atomic_store(&g_inv_resnap, 1);
        snprintf(out, (size_t)out_cap, ok ? "已添加到第 %d 格 (x%d)" : "添加失败", used + 1, amt);
        return ok;
    }
    if (!strcmp(cmd, "set_stack_qty")) {
        if (!arg1 || i1 < 0) return 0;
        int q = i2 < 1 ? 1 : (i2 > TOTK_MAX_STACK ? TOTK_MAX_STACK : i2);
        int ok = totk_set_pouch_int(arg1, "StockNum", i1, q);
        atomic_store(&g_inv_resnap, 1);
        snprintf(out, (size_t)out_cap, ok ? "数量已设为 %d" : "写入失败", q);
        return ok;
    }
    if (!strcmp(cmd, "remove_pouch_item")) {
        if (!arg1 || !arg2) return 0;
        return pouch_remove_item(arg1, arg2, i1, out, out_cap);
    }
    if (!strcmp(cmd, "set_tower")) {
        if (i1 < 1 || i1 > 15) return 0;
        int on = i2 != 0;
        char k1[48], k2[48], k3[48];
        snprintf(k1, sizeof k1, "IsActivateCannon.Tower%02d", i1);
        snprintf(k2, sizeof k2, "IsOpenCannon.Tower%02d", i1);
        snprintf(k3, sizeof k3, "IsVisitLocation.Tower%02d", i1);
        int ok = totk_set_bool(k1, on) && totk_set_bool(k2, on);
        if (ok && on) totk_set_bool(k3, 1);
        snprintf(out, (size_t)out_cap, ok ? "Tower%02d 已更新" : "未找到鸟望台标志", i1);
        return ok;
    }
    if (!strcmp(cmd, "unlock_all_towers")) {
        int n = 0;
        for (int t = 1; t <= 15; t++) {
            char k1[48], k2[48], k3[48];
            snprintf(k1, sizeof k1, "IsActivateCannon.Tower%02d", t);
            snprintf(k2, sizeof k2, "IsOpenCannon.Tower%02d", t);
            snprintf(k3, sizeof k3, "IsVisitLocation.Tower%02d", t);
            if (totk_set_bool(k1, 1) && totk_set_bool(k2, 1)) {
                totk_set_bool(k3, 1);
                n++;
            }
        }
        snprintf(out, (size_t)out_cap, n ? "已解锁 %d 座鸟望台" : "未找到鸟望台数据", n);
        return n > 0;
    }
    if (!strcmp(cmd, "mark_all_shrines")) {
        uint32_t hidden = totk_hash32("Hidden");
        int n = 0;
        for (int s = 0; s <= 200; s++) {
            char ks[48], kv[48];
            snprintf(ks, sizeof ks, "DungeonState.Dungeon%03d", s);
            snprintf(kv, sizeof kv, "IsVisitLocation.Dungeon%03d", s);
            uint32_t st = 0;
            if (totk_get_enum(ks, &st) && st != hidden && totk_set_bool(kv, 1)) n++;
        }
        snprintf(out, (size_t)out_cap, n ? "已在地图标注 %d 座神庙" : "未找到神庙数据", n);
        return n > 0;
    }
    if (!strcmp(cmd, "unlock_all_lightroots")) {
        uint32_t open_h = totk_hash32("Open");
        int n = 0;
        for (int c = 0; c <= 200; c++) {
            char ka[56], kv[56], kf[64];
            snprintf(ka, sizeof ka, "ArrivalPointState.CheckPoint%03d", c);
            snprintf(kv, sizeof kv, "IsVisitLocation.CheckPoint%03d", c);
            snprintf(kf, sizeof kf, "CheckPoint_IsDisplayFoliage.CheckPoint%03d", c);
            if (totk_set_enum(ka, open_h)) {
                totk_set_bool(kv, 1);
                totk_set_bool(kf, 1);
                n++;
            }
        }
        snprintf(out, (size_t)out_cap, n ? "已点亮 %d 处地底树根" : "未找到树根数据", n);
        return n > 0;
    }
    if (!strcmp(cmd, "turn_off_all")) {
        pthread_mutex_lock(&g_mod_mu);
        g_infinite_health = 0;
        g_infinite_stamina = 0;
        g_hold_max_stamina = 0;
        g_infinite_battery = 0;
        g_lock_rupees = 0;
        g_uh_infinite = 0;
        g_unbreakable = 0;
        g_item_mult_on = 0;
        g_buff_hold = 0;
        g_perk_mask[0] = 0;
        g_perk_mask[1] = 0;
        int was_grav = g_gravity_on;
        int was_time = g_time_on;
        g_gravity_on = 0;
        g_time_on = 0;
        if (g_remember_cheats) save_prefs_locked();
        pthread_mutex_unlock(&g_mod_mu);
        if (was_grav) {
            float normal = 1.0f;
            uint64_t ga = totk_gravity_scale_addr(NULL);
            if (ga) totk_safe_write(ga, &normal, 4);
        }
        if (was_time) {
            float normal[2] = {1.0f, 1.0f};
            uint64_t wa = totk_world_speed_addr(NULL);
            if (wa) totk_safe_write(wa, normal, sizeof normal);
        }
        snprintf(out, (size_t)out_cap, "已关闭全部常驻作弊");
        return 1;
    }

    snprintf(out, (size_t)out_cap, "未知指令: %s", cmd);
    return 0;
}

TOTK_EXPORT int nxhost_totk_list(const char *kind, const char *cat, char *out, int out_cap) {
    if (!out || out_cap <= 0 || !kind) return 0;
    out[0] = 0;
    int pos = 0;

    if (!strcmp(kind, "pouch") && cat) {
        int is_gear = !strcmp(cat, "Weapon") || !strcmp(cat, "Bow") || !strcmp(cat, "Shield");
        int is_food = !strcmp(cat, "Food");
        int is_armor = !strcmp(cat, "Armor");

        if (is_armor) {
            char names[256][65];
            int used = 0, cap = 0;
            if (!totk_pouch_list_names(cat, names, 256, &used, &cap)) return 0;
            for (int i = 0; i < used && i < 256 && pos < out_cap - 96; i++) {
                int w = snprintf(out + pos, (size_t)(out_cap - pos), "%d\t%s\t1\n", i, names[i]);
                if (w > 0) pos += (w < out_cap - pos ? w : out_cap - pos - 1);
            }
            return pos;
        }

        totk_pouch_item_t items[512];
        int used = 0, cap = 0;
        if (!totk_pouch_list_int(cat, is_gear ? "Life" : "StockNum", items, 512, &used, &cap)) return 0;

        char fx_key[64], val_key[64], extra_key[64], rec_key[64], lv_key[64], tm_key[64], life_key[64];
        snprintf(fx_key, sizeof fx_key, "Pouch.%s.Content.Effect.Type", cat);
        snprintf(val_key, sizeof val_key, "Pouch.%s.Content.Effect.Value", cat);
        snprintf(extra_key, sizeof extra_key, "Pouch.%s.Content.ExtraLife", cat);
        snprintf(rec_key, sizeof rec_key, "Pouch.%s.Content.RecordExtraLife", cat);
        snprintf(lv_key, sizeof lv_key, "Pouch.%s.Content.Effect.Level", cat);
        snprintf(tm_key, sizeof tm_key, "Pouch.%s.Content.Effect.Time", cat);
        snprintf(life_key, sizeof life_key, "Pouch.%s.Content.LifeRecover", cat);

        for (int i = 0; i < used && i < 512 && pos < out_cap - 160; i++) {
            int s = items[i].slot;
            if (is_gear) {
                uint32_t fxh = 0; int32_t fxv = 0, ex = 0, rec = -1;
                totk_get_enum_array(fx_key, s, &fxh);
                totk_get_int_array(val_key, 0, s, &fxv);
                if (strcmp(cat, "Bow") != 0) totk_get_int_array(extra_key, 0, s, &ex);
                if (!strcmp(cat, "Weapon")) totk_get_int_array(rec_key, 0, s, &rec);
                int w = snprintf(out + pos, (size_t)(out_cap - pos), "%d\t%s\t%d\t%u\t%d\t%d\t%d\n",
                                 s, items[i].name, items[i].value, fxh, fxv, ex, rec);
                if (w > 0) pos += (w < out_cap - pos ? w : out_cap - pos - 1);
            } else if (is_food) {
                uint32_t fxh = 0; int32_t lrec = 0, lv = 0, tm = 0;
                totk_get_enum_array(fx_key, s, &fxh);
                totk_get_int_array(life_key, 0, s, &lrec);
                totk_get_int_array(lv_key, 0, s, &lv);
                totk_get_int_array(tm_key, 0, s, &tm);
                int w = snprintf(out + pos, (size_t)(out_cap - pos), "%d\t%s\t%d\t%d\t%u\t%d\t%d\n",
                                 s, items[i].name, items[i].value, lrec, fxh, lv, tm);
                if (w > 0) pos += (w < out_cap - pos ? w : out_cap - pos - 1);
            } else {
                int w = snprintf(out + pos, (size_t)(out_cap - pos), "%d\t%s\t%d\n", s, items[i].name, items[i].value);
                if (w > 0) pos += (w < out_cap - pos ? w : out_cap - pos - 1);
            }
        }
        return pos;
    }

    if (!strcmp(kind, "gear_loaded")) {
        totk_gear_t list[64];
        int n = totk_gear_list(list, 64);
        for (int i = 0; i < n && pos < out_cap - 128; i++) {
            int w = snprintf(out + pos, (size_t)(out_cap - pos), "%llx\t%s\t%d\t%d\t%d\n",
                             (unsigned long long)list[i].addr, list[i].name,
                             list[i].life, list[i].max_life, list[i].extra_life);
            if (w > 0) pos += (w < out_cap - pos ? w : out_cap - pos - 1);
        }
        return pos;
    }

    if (!strcmp(kind, "towers")) {
        for (int t = 1; t <= 15 && pos < out_cap - 32; t++) {
            char k1[48], k2[48];
            int act = 0, open = 0;
            snprintf(k1, sizeof k1, "IsActivateCannon.Tower%02d", t);
            snprintf(k2, sizeof k2, "IsOpenCannon.Tower%02d", t);
            totk_get_bool(k1, &act);
            totk_get_bool(k2, &open);
            int w = snprintf(out + pos, (size_t)(out_cap - pos), "%d\t%d\n", t, (act || open) ? 1 : 0);
            if (w > 0) pos += (w < out_cap - pos ? w : out_cap - pos - 1);
        }
        return pos;
    }

    return 0;
}
