#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "totk_mod.h"

#ifndef TOTK_HOST_TEST
#include "../../host/dm.h"
#include "../../host/plat/plat.h"
#include <sys/mman.h>
#include <unistd.h>
extern int dm_guest_stop_all(uint64_t timeout_ns);
extern void dm_guest_resume_all(void);
#endif

#include <inttypes.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef TOTK_HOST_TEST
static uint8_t *g_test_main_base;
static size_t g_test_main_size;
static char g_test_build_id[64];
typedef struct { uint64_t a, b; } test_range_t;
static test_range_t g_test_ranges[32];
static int g_test_nranges;

void totk_test_set_main(void *base, size_t size, const char *build_id) {
    g_test_main_base = (uint8_t *)base;
    g_test_main_size = size;
    snprintf(g_test_build_id, sizeof g_test_build_id, "%s", build_id ? build_id : "");
}

void totk_test_clear_ranges(void) { g_test_nranges = 0; }

void totk_test_add_range(void *base, size_t size) {
    if (g_test_nranges < 32 && base && size) {
        uint64_t a = (uint64_t)(uintptr_t)base;
        g_test_ranges[g_test_nranges].a = a;
        g_test_ranges[g_test_nranges].b = a + size;
        g_test_nranges++;
    }
}
#endif

// ---- Timing ----
static int64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

// ---- Murmur3 x86_32 (seed 0), identical to TOTK GameData & TotkMurmur3.java ----
uint32_t totk_hash32(const char *s) {
    if (!s) return 0;
    const uint8_t *d = (const uint8_t *)s;
    uint32_t n = (uint32_t)strlen(s), h = 0, k;
    const uint32_t c1 = 0xcc9e2d51u, c2 = 0x1b873593u;
    uint32_t nb = n & ~3u;
    for (uint32_t i = 0; i < nb; i += 4) {
        memcpy(&k, d + i, 4);
        k *= c1;
        k = (k << 15) | (k >> 17);
        k *= c2;
        h ^= k;
        h = (h << 13) | (h >> 19);
        h = h * 5u + 0xe6546b64u;
    }
    k = 0;
    switch (n & 3u) {
        case 3: k ^= (uint32_t)d[nb + 2] << 16; /* fall through */
        case 2: k ^= (uint32_t)d[nb + 1] << 8;  /* fall through */
        case 1:
            k ^= (uint32_t)d[nb];
            k *= c1;
            k = (k << 15) | (k >> 17);
            k *= c2;
            h ^= k;
            break;
        default: break;
    }
    h ^= n;
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

// ---- Module / ASLR helpers ----
static uint64_t main_base_addr(void) {
#ifdef TOTK_HOST_TEST
    return (uint64_t)(uintptr_t)g_test_main_base;
#else
    for (int i = 0; i < g_nmod; i++) {
        if (!g_mod[i].nro && g_mod[i].loaded && !strcmp(g_mod[i].name, "main")) {
            return (uint64_t)(uintptr_t)g_mod[i].base;
        }
    }
    return 0;
#endif
}

int totk_version_ok(void) {
#ifdef TOTK_HOST_TEST
    return g_test_main_base && !strcmp(g_test_build_id, TOTK_143_BUILD_ID);
#else
    return main_base_addr() != 0 && !strcmp(dm_main_build(), TOTK_143_BUILD_ID);
#endif
}

uint64_t totk_rebase(uint64_t emu70_addr) {
    uint64_t base = main_base_addr();
    if (!base) return 0;
    return base + (emu70_addr - TOTK_MAIN_EMU_BASE);
}

static int addr_plausible(uint64_t addr, size_t len) {
    if (addr < 0x10000ULL) return 0;
    if (len > 0 && addr + len < addr) return 0;
    return 1;
}

int totk_safe_read(uint64_t addr, void *out, size_t len) {
    if (!len) return 1;
    if (!out || !addr_plausible(addr, len)) return 0;
#ifdef TOTK_HOST_TEST
    for (int i = 0; i < g_test_nranges; i++) {
        if (addr >= g_test_ranges[i].a && addr + len <= g_test_ranges[i].b) {
            memcpy(out, (const void *)(uintptr_t)addr, len);
            return 1;
        }
    }
    if (g_test_main_base && addr >= (uint64_t)(uintptr_t)g_test_main_base &&
        addr + len <= (uint64_t)(uintptr_t)g_test_main_base + g_test_main_size) {
        memcpy(out, (const void *)(uintptr_t)addr, len);
        return 1;
    }
    return 0;
#else
    return plat_mem_read(addr, out, len) == 0;
#endif
}

int totk_safe_write(uint64_t addr, const void *src, size_t len) {
    if (!len) return 1;
    if (!src || !addr_plausible(addr, len)) return 0;
#ifdef TOTK_HOST_TEST
    for (int i = 0; i < g_test_nranges; i++) {
        if (addr >= g_test_ranges[i].a && addr + len <= g_test_ranges[i].b) {
            memcpy((void *)(uintptr_t)addr, src, len);
            return 1;
        }
    }
    if (g_test_main_base && addr >= (uint64_t)(uintptr_t)g_test_main_base &&
        addr + len <= (uint64_t)(uintptr_t)g_test_main_base + g_test_main_size) {
        memcpy((void *)(uintptr_t)addr, src, len);
        return 1;
    }
    return 0;
#else
    return plat_mem_write(addr, src, len) == 0;
#endif
}

int totk_readable(uint64_t addr, size_t len) {
    uint8_t probe[64];
    if (!len) return 1;
    if (!addr_plausible(addr, len)) return 0;
    if (len <= sizeof probe) return totk_safe_read(addr, probe, len);
    return totk_safe_read(addr, probe, 8) && totk_safe_read(addr + len - 8, probe, 8);
}

// ---- Global lock protecting cached table metadata & scan generation ----
static pthread_mutex_t g_mem_mu = PTHREAD_MUTEX_INITIALIZER;
static _Atomic uint32_t g_epoch = 1;
static _Atomic int g_scan_busy = 0;
static int64_t g_last_scan_ms = -1000000;
static char g_status[160] = "waiting for world";

#define MAP_WINDOW 0x40000u
#define CACHE_SLOTS 512u

typedef struct {
    uint32_t hash;
    uint32_t rec_idx;
    uint8_t state; // 0 = empty, 1 = found, 2 = miss
} hash_cache_slot_t;

typedef struct {
    uint64_t emu_type;
    uint32_t stride;
    uint32_t min_run;
    uint32_t count_off;
    uint32_t data_off;
    uint32_t copy_off;
    const char *label;
    uint64_t addr;
    uint32_t records;
    uint8_t *map_buf;
    size_t map_len;
    hash_cache_slot_t cache[CACHE_SLOTS];
} gd_table_t;

static gd_table_t g_tbl_int       = {.emu_type = 0x70039419a8ULL, .stride = 0x28, .min_run = 64, .label = "Int"};
static gd_table_t g_tbl_int_arr   = {.emu_type = 0x7003941a00ULL, .stride = 0x40, .min_run = 16, .count_off = 0x20, .data_off = 0x28, .copy_off = 0x38, .label = "IntArray"};
static gd_table_t g_tbl_str_arr   = {.emu_type = 0x7003941f40ULL, .stride = 0x90, .min_run = 16, .count_off = 0x70, .data_off = 0x78, .copy_off = 0x88, .label = "Str64Array"};
static gd_table_t g_tbl_enum      = {.emu_type = 0x7003941b28ULL, .stride = 0x38, .min_run = 16, .label = "Enum"};
static gd_table_t g_tbl_bool      = {.emu_type = 0x70039418e8ULL, .stride = 0x18, .min_run = 16, .label = "Bool"};
static gd_table_t g_tbl_float     = {.emu_type = 0x7003941a68ULL, .stride = 0x28, .min_run = 16, .label = "Float"};
static gd_table_t g_tbl_enum_arr  = {.emu_type = 0x7003941b80ULL, .stride = 0x50, .min_run = 16, .count_off = 0x20, .data_off = 0x28, .copy_off = 0x38, .label = "EnumArray"};

static gd_table_t *const g_all_tables[] = {
    &g_tbl_int, &g_tbl_int_arr, &g_tbl_str_arr, &g_tbl_enum, &g_tbl_bool, &g_tbl_float, &g_tbl_enum_arr
};

// Component / actor addresses discovered in heap
static _Atomic uint64_t g_life_rec = 0;
static _Atomic uint64_t g_stamina_keys = 0;
static _Atomic uint64_t g_battery_keys = 0;
static _Atomic uint64_t g_cookbuff_keys = 0;
static _Atomic uint64_t g_ultrahand_obj = 0;
static _Atomic uint64_t g_ring_start = 0;
static _Atomic uint64_t g_link_proc = 0;
static _Atomic uint64_t g_held_weapon = 0;

static pthread_mutex_t g_gear_mu = PTHREAD_MUTEX_INITIALIZER;
static uint64_t g_gear_addrs[64];
static int g_gear_count = 0;
static int64_t g_gear_last_ms = -1000000;

static const uint32_t kStaminaKeys[4]  = {0x6eecea3au, 0xf9212c74u, 0x21044752u, 0x19176d73u};
static const uint32_t kBatteryKeys[4]  = {0xdc0cac64u, 0xafd01d68u, 0x1d31a0d0u, 0x3a5cd515u};
static const uint32_t kCookBuffKeys[3] = {0x9a88e165u, 0xbd8f37d1u, 0xc5fd29b8u};

static void clear_table_locked(gd_table_t *t) {
    t->addr = 0;
    t->records = 0;
    free(t->map_buf);
    t->map_buf = NULL;
    t->map_len = 0;
    memset(t->cache, 0, sizeof t->cache);
}

void totk_mem_reset_caches(void) {
    atomic_fetch_add(&g_epoch, 1);
    pthread_mutex_lock(&g_mem_mu);
    for (size_t i = 0; i < sizeof g_all_tables / sizeof g_all_tables[0]; i++) {
        clear_table_locked(g_all_tables[i]);
    }
    g_last_scan_ms = -1000000;
    snprintf(g_status, sizeof g_status, "waiting for world");
    pthread_mutex_unlock(&g_mem_mu);

    atomic_store(&g_life_rec, 0);
    atomic_store(&g_stamina_keys, 0);
    atomic_store(&g_battery_keys, 0);
    atomic_store(&g_cookbuff_keys, 0);
    atomic_store(&g_ultrahand_obj, 0);
    atomic_store(&g_ring_start, 0);
    atomic_store(&g_link_proc, 0);
    atomic_store(&g_held_weapon, 0);

    pthread_mutex_lock(&g_gear_mu);
    g_gear_count = 0;
    g_gear_last_ms = -1000000;
    pthread_mutex_unlock(&g_gear_mu);
}

// ---- Validators ----
static int valid_table_at(gd_table_t *t, uint64_t p) {
    uint64_t type = totk_rebase(t->emu_type);
    if (!type || !p) return 0;
    uint64_t prev = 0;
    if (!totk_safe_read(p - t->stride, &prev, 8) || prev == type) return 0;
    for (uint32_t i = 0; i < t->min_run; i++) {
        uint64_t v = 0;
        if (!totk_safe_read(p + (uint64_t)i * t->stride, &v, 8) || v != type) return 0;
    }
    return 1;
}

static int table_still_there(gd_table_t *t, uint64_t p) {
    uint64_t type = totk_rebase(t->emu_type);
    uint64_t v = 0;
    return type && p && totk_safe_read(p, &v, 8) && v == type;
}

static int valid_life_rec(uint64_t p) {
    uint64_t type = totk_rebase(0x700368e850ULL);
    uint8_t b[16];
    uint32_t life = totk_hash32("PlayerStatus.Life");
    if (!type || !p || !totk_safe_read(p, b, sizeof b)) return 0;
    uint64_t vt = 0; uint32_t h = 0;
    memcpy(&vt, b, 8);
    memcpy(&h, b + 12, 4);
    return vt == type && h == life;
}

static int valid_stamina_keys(uint64_t p) {
    uint32_t b[5];
    return p && totk_safe_read(p, b, sizeof b) && memcmp(b, kStaminaKeys, sizeof kStaminaKeys) == 0;
}

static int valid_battery_keys(uint64_t p) {
    uint8_t b[0x2c];
    return p && totk_safe_read(p, b, sizeof b) && memcmp(b, kBatteryKeys, sizeof kBatteryKeys) == 0;
}

static int valid_cookbuff_keys(uint64_t p) {
    uint8_t b[0x68];
    if (!p || p < 0x58) return 0;
    return totk_safe_read(p - 0x58, b, sizeof b) && memcmp(b + 0x58, kCookBuffKeys, sizeof kCookBuffKeys) == 0;
}

static int valid_ultrahand(uint64_t p) {
    uint64_t vt0 = totk_rebase(0x7003694c88ULL);
    uint64_t vt1 = totk_rebase(0x7002d027d8ULL);
    uint64_t pair[2];
    float probe = 0;
    return vt0 && vt1 && p && totk_safe_read(p, pair, 16) && pair[0] == vt0 && pair[1] == vt1 &&
           totk_safe_read(p + 0xd0, &probe, 4);
}

static int valid_actor_proc(uint64_t p) {
    uint64_t proc_vt = totk_rebase(0x7003633078ULL);
    uint64_t act_vt = totk_rebase(0x70039012f8ULL);
    uint64_t vt = 0, actor = 0, avt = 0;
    return proc_vt && act_vt && p && totk_safe_read(p, &vt, 8) && vt == proc_vt &&
           totk_safe_read(p + 8, &actor, 8) && actor && totk_safe_read(actor, &avt, 8) && avt == act_vt;
}

// Reads the hash map [table - MAP_WINDOW, table) backward in 4 KiB slices so partial heap starts still succeed.
static void capture_table_locked(gd_table_t *t, uint64_t found) {
    clear_table_locked(t);
    uint64_t type = totk_rebase(t->emu_type);
    uint32_t n = 0;
    uint64_t probe = 0;
    while (n < 131072u && totk_safe_read(found + (uint64_t)n * t->stride, &probe, 8) && probe == type) n++;
    t->addr = found;
    t->records = n;

    uint8_t *tmp = (uint8_t *)malloc(MAP_WINDOW);
    if (!tmp) return;
    size_t got = 0;
    while (got < MAP_WINDOW) {
        size_t step = 0x1000u;
        if (got + step > MAP_WINDOW) step = MAP_WINDOW - got;
        uint64_t src = found - got - step;
        if (!totk_safe_read(src, tmp + MAP_WINDOW - got - step, step)) break;
        got += step;
    }
    if (got >= 8) {
        t->map_buf = (uint8_t *)malloc(got);
        if (t->map_buf) {
            memcpy(t->map_buf, tmp + MAP_WINDOW - got, got);
            t->map_len = got;
        }
    }
    free(tmp);
}

// ---- Single-pass scanner over [anon:nxnative guest] rw ranges ----
typedef struct { uint64_t a, b; } mem_range_t;

static int collect_scan_ranges(mem_range_t *out, int max_ranges) {
#ifdef TOTK_HOST_TEST
    int n = g_test_nranges < max_ranges ? g_test_nranges : max_ranges;
    for (int i = 0; i < n; i++) {
        out[i].a = g_test_ranges[i].a;
        out[i].b = g_test_ranges[i].b;
    }
    return n;
#else
    int n = 0;
    FILE *f = fopen("/proc/self/maps", "r");
    if (!f) return 0;
    char line[512];
    while (n < max_ranges && fgets(line, sizeof line, f)) {
        uint64_t a = 0, b = 0;
        char perm[8] = "";
        if (sscanf(line, "%" SCNx64 "-%" SCNx64 " %7s", &a, &b, perm) != 3) continue;
        if (perm[0] != 'r' || perm[1] != 'w') continue;
        if (strstr(line, "[anon:nxnative guest]")) {
            out[n].a = a;
            out[n].b = b;
            n++;
        }
    }
    fclose(f);
    return n;
#endif
}

static void run_single_pass_scan(uint32_t expected_epoch) {
    if (!totk_version_ok()) return;

    int need_tbl[7] = {0};
    uint64_t tbl_vt[7] = {0};
    int any_needed = 0;

    pthread_mutex_lock(&g_mem_mu);
    for (size_t i = 0; i < 7; i++) {
        gd_table_t *t = g_all_tables[i];
        tbl_vt[i] = totk_rebase(t->emu_type);
        if (!t->addr || !table_still_there(t, t->addr)) {
            if (t->addr) clear_table_locked(t);
            need_tbl[i] = 1;
            any_needed = 1;
        }
    }
    pthread_mutex_unlock(&g_mem_mu);

    uint64_t life_vt = totk_rebase(0x700368e850ULL);
    uint64_t uh_vt = totk_rebase(0x7003694c88ULL);
    uint64_t proc_vt = totk_rebase(0x7003633078ULL);
    uint32_t life_hash = totk_hash32("PlayerStatus.Life");

    int need_life = !valid_life_rec(atomic_load(&g_life_rec));
    int need_stam = !valid_stamina_keys(atomic_load(&g_stamina_keys));
    int need_bat  = !valid_battery_keys(atomic_load(&g_battery_keys));
    int need_cook = !valid_cookbuff_keys(atomic_load(&g_cookbuff_keys));
    int need_uh   = !valid_ultrahand(atomic_load(&g_ultrahand_obj));
    int need_ring = atomic_load(&g_ring_start) == 0;

    if (need_life || need_stam || need_bat || need_cook || need_uh || need_ring) any_needed = 1;
    if (!any_needed) return;

    uint64_t lo_vt = proc_vt, hi_vt = proc_vt;
    for (size_t i = 0; i < 7; i++) {
        if (tbl_vt[i] < lo_vt) lo_vt = tbl_vt[i];
        if (tbl_vt[i] > hi_vt) hi_vt = tbl_vt[i];
    }
    if (life_vt < lo_vt) lo_vt = life_vt;
    if (life_vt > hi_vt) hi_vt = life_vt;
    if (uh_vt < lo_vt) lo_vt = uh_vt;
    if (uh_vt > hi_vt) hi_vt = uh_vt;

    mem_range_t ranges[512];
    int nr = collect_scan_ranges(ranges, 512);
    const size_t CHUNK = 1u << 20;
    const size_t SUBCHUNK = 16u << 10;
    uint8_t *buf = (uint8_t *)malloc(CHUNK + 32);
    if (!buf) return;

    uint64_t found_tbl[7] = {0};
    uint64_t found_life = 0, found_stam = 0, found_bat = 0, found_cook = 0, found_uh = 0, found_ring = 0;

    for (int r = 0; r < nr && atomic_load(&g_epoch) == expected_epoch; r++) {
        uint64_t start = (ranges[r].a + 3ULL) & ~3ULL;
        uint64_t end = ranges[r].b;
        for (uint64_t c = start; c < end && atomic_load(&g_epoch) == expected_epoch; ) {
            size_t want = (size_t)((end - c) < CHUNK + 16 ? (end - c) : CHUNK + 16);
            size_t step = CHUNK;
            if (!totk_safe_read(c, buf, want)) {
                want = (size_t)((end - c) < SUBCHUNK + 16 ? (end - c) : SUBCHUNK + 16);
                step = SUBCHUNK;
                if (!totk_safe_read(c, buf, want)) {
                    c += SUBCHUNK;
                    continue;
                }
            }
            size_t scan_end = want > 16 ? want - 16 : 0;
            if (scan_end > step) scan_end = step;
            for (size_t o = 0; o < scan_end; o += 4) {
                uint32_t w0;
                memcpy(&w0, buf + o, 4);
                if (need_stam && !found_stam && w0 == kStaminaKeys[0] && o + 16 <= want &&
                    memcmp(buf + o, kStaminaKeys, sizeof kStaminaKeys) == 0 && valid_stamina_keys(c + o)) {
                    found_stam = c + o;
                } else if (need_bat && !found_bat && w0 == kBatteryKeys[0] && o + 16 <= want &&
                    memcmp(buf + o, kBatteryKeys, sizeof kBatteryKeys) == 0 && valid_battery_keys(c + o)) {
                    found_bat = c + o;
                } else if (need_cook && !found_cook && w0 == kCookBuffKeys[0] && o + 12 <= want &&
                    memcmp(buf + o, kCookBuffKeys, sizeof kCookBuffKeys) == 0 && valid_cookbuff_keys(c + o)) {
                    found_cook = c + o;
                }
                if (((c + o) & 7ULL) != 0 || o + 8 > want) continue;
                uint64_t q;
                memcpy(&q, buf + o, 8);
                if (q < lo_vt || q > hi_vt) continue;

                if (need_life && !found_life && q == life_vt && o + 16 <= want) {
                    uint32_t lh = 0;
                    memcpy(&lh, buf + o + 12, 4);
                    if (lh == life_hash) found_life = c + o;
                }
                if (need_uh && !found_uh && q == uh_vt && valid_ultrahand(c + o)) {
                    found_uh = c + o;
                }
                if (need_ring && !found_ring && q == proc_vt && valid_actor_proc(c + o)) {
                    uint64_t actor = 0;
                    if (totk_safe_read(c + o + 8, &actor, 8) && actor) found_ring = actor + 0x10;
                }
                for (size_t i = 0; i < 7; i++) {
                    if (need_tbl[i] && !found_tbl[i] && q == tbl_vt[i] && valid_table_at(g_all_tables[i], c + o)) {
                        found_tbl[i] = c + o;
                    }
                }
            }
            // Stop early if everything requested has been found
            int left = 0;
            for (size_t i = 0; i < 7; i++) if (need_tbl[i] && !found_tbl[i]) left = 1;
            if ((need_life && !found_life) || (need_stam && !found_stam) || (need_bat && !found_bat) ||
                (need_cook && !found_cook) || (need_uh && !found_uh) || (need_ring && !found_ring)) left = 1;
            if (!left) break;
            c += step;
        }
        int left = 0;
        for (size_t i = 0; i < 7; i++) if (need_tbl[i] && !found_tbl[i]) left = 1;
        if ((need_life && !found_life) || (need_stam && !found_stam) || (need_bat && !found_bat) ||
            (need_cook && !found_cook) || (need_uh && !found_uh) || (need_ring && !found_ring)) left = 1;
        if (!left) break;
    }
    free(buf);

    if (atomic_load(&g_epoch) != expected_epoch) return;

    pthread_mutex_lock(&g_mem_mu);
    for (size_t i = 0; i < 7; i++) {
        if (found_tbl[i] && !g_all_tables[i]->addr) capture_table_locked(g_all_tables[i], found_tbl[i]);
    }
    if (g_tbl_int.addr) {
        snprintf(g_status, sizeof g_status, "Int 0x%" PRIx64 " (%u)", g_tbl_int.addr, g_tbl_int.records);
    } else {
        snprintf(g_status, sizeof g_status, "scanning world (%d ranges)", nr);
    }
    pthread_mutex_unlock(&g_mem_mu);

    if (found_life) atomic_store(&g_life_rec, found_life);
    if (found_stam) atomic_store(&g_stamina_keys, found_stam);
    if (found_bat)  atomic_store(&g_battery_keys, found_bat);
    if (found_cook) atomic_store(&g_cookbuff_keys, found_cook);
    if (found_uh)   atomic_store(&g_ultrahand_obj, found_uh);
    if (found_ring) atomic_store(&g_ring_start, found_ring);
}

static void *scan_worker_thread(void *arg) {
    uint32_t ep = (uint32_t)(uintptr_t)arg;
    run_single_pass_scan(ep);
    pthread_mutex_lock(&g_mem_mu);
    g_last_scan_ms = now_ms();
    pthread_mutex_unlock(&g_mem_mu);
    atomic_store(&g_scan_busy, 0);
    return NULL;
}

void totk_mem_warm_lookups(int force_immediate) {
    if (!totk_version_ok()) return;
    if (force_immediate) {
        while (atomic_load(&g_scan_busy)) {
            struct timespec ts = {0, 1000000L};
            nanosleep(&ts, NULL);
        }
        run_single_pass_scan(atomic_load(&g_epoch));
        return;
    }
    if (atomic_load(&g_scan_busy)) return;

    int64_t now = now_ms();
    int64_t last = 0;
    int missing = 0;
    pthread_mutex_lock(&g_mem_mu);
    last = g_last_scan_ms;
    for (size_t i = 0; i < 7; i++) {
        if (!g_all_tables[i]->addr || !table_still_there(g_all_tables[i], g_all_tables[i]->addr)) {
            missing = 1;
            break;
        }
    }
    pthread_mutex_unlock(&g_mem_mu);

    if (!missing) {
        if (!valid_life_rec(atomic_load(&g_life_rec)) ||
            !valid_stamina_keys(atomic_load(&g_stamina_keys)) ||
            !valid_battery_keys(atomic_load(&g_battery_keys)) ||
            !valid_cookbuff_keys(atomic_load(&g_cookbuff_keys)) ||
            !valid_ultrahand(atomic_load(&g_ultrahand_obj)) ||
            atomic_load(&g_ring_start) == 0) {
            missing = 1;
        }
    }
    if (!missing || now - last < 4000) return;

    if (atomic_exchange(&g_scan_busy, 1) == 0) {
        pthread_mutex_lock(&g_mem_mu);
        g_last_scan_ms = now;
        pthread_mutex_unlock(&g_mem_mu);
        pthread_t th;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        uint32_t ep = atomic_load(&g_epoch);
        if (pthread_create(&th, &attr, scan_worker_thread, (void *)(uintptr_t)ep) != 0) {
            atomic_store(&g_scan_busy, 0);
        }
        pthread_attr_destroy(&attr);
    }
}

int totk_table_ready(void) {
    int ok = 0;
    pthread_mutex_lock(&g_mem_mu);
    ok = g_tbl_int.addr && table_still_there(&g_tbl_int, g_tbl_int.addr);
    pthread_mutex_unlock(&g_mem_mu);
    return ok;
}

const char *totk_mem_status(void) { return g_status; }

void totk_mem_diag(char *out, int cap) {
    if (!out || cap <= 0) return;
    int t_int = 0, t_flt = 0, t_bool = 0, t_enum = 0, t_ia = 0, t_sa = 0, t_ea = 0;
    pthread_mutex_lock(&g_mem_mu);
    t_int = g_tbl_int.addr != 0;
    t_flt = g_tbl_float.addr != 0;
    t_bool = g_tbl_bool.addr != 0;
    t_enum = g_tbl_enum.addr != 0;
    t_ia = g_tbl_int_arr.addr != 0;
    t_sa = g_tbl_str_arr.addr != 0;
    t_ea = g_tbl_enum_arr.addr != 0;
    pthread_mutex_unlock(&g_mem_mu);
    snprintf(out, (size_t)cap,
             "ver=%d int=%d flt=%d bool=%d enum=%d ia=%d sa=%d ea=%d life=%d stam=%d bat=%d cook=%d uh=%d ring=%d link=%d",
             totk_version_ok(), t_int, t_flt, t_bool, t_enum, t_ia, t_sa, t_ea,
             valid_life_rec(atomic_load(&g_life_rec)),
             valid_stamina_keys(atomic_load(&g_stamina_keys)),
             valid_battery_keys(atomic_load(&g_battery_keys)),
             valid_cookbuff_keys(atomic_load(&g_cookbuff_keys)),
             valid_ultrahand(atomic_load(&g_ultrahand_obj)),
             atomic_load(&g_ring_start) != 0,
             atomic_load(&g_link_proc) != 0);
}

// ---- Record lookup inside cached GameData tables ----
static uint64_t lookup_record(gd_table_t *t, const char *key, uint32_t hash_or_0) {
    uint32_t h = key ? totk_hash32(key) : hash_or_0;
    pthread_mutex_lock(&g_mem_mu);
    if (!t->addr || !table_still_there(t, t->addr)) {
        pthread_mutex_unlock(&g_mem_mu);
        return 0;
    }
    uint32_t slot = h % CACHE_SLOTS;
    for (uint32_t step = 0; step < CACHE_SLOTS; step++) {
        uint32_t p = (slot + step) % CACHE_SLOTS;
        hash_cache_slot_t *c = &t->cache[p];
        if (c->state == 0) {
            // Miss in RAM cache: search map_buf from end backwards
            uint32_t idx = ~0u;
            if (t->map_buf && t->map_len >= 8) {
                for (size_t off = t->map_len - 8; ; off -= 8) {
                    uint32_t eh = 0, eidx = 0;
                    memcpy(&eh, t->map_buf + off, 4);
                    memcpy(&eidx, t->map_buf + off + 4, 4);
                    if (eh == h && eidx < t->records) {
                        idx = eidx;
                        break;
                    }
                    if (off < 8) break;
                }
            }
            c->hash = h;
            c->rec_idx = idx;
            c->state = (idx == ~0u) ? 2 : 1;
            uint64_t res = (idx == ~0u) ? 0 : (t->addr + (uint64_t)idx * t->stride);
            pthread_mutex_unlock(&g_mem_mu);
            return res;
        }
        if (c->hash == h) {
            uint64_t res = (c->state == 1 && c->rec_idx < t->records)
                ? (t->addr + (uint64_t)c->rec_idx * t->stride) : 0;
            pthread_mutex_unlock(&g_mem_mu);
            return res;
        }
    }
    pthread_mutex_unlock(&g_mem_mu);
    return 0;
}

static int read_array_ref(gd_table_t *t, const char *key, uint32_t hash_or_0, uint32_t *count_out, uint64_t *data_out, uint64_t *copy_out) {
    uint64_t rec = lookup_record(t, key, hash_or_0);
    if (!rec) return 0;
    uint8_t r[0x90];
    uint64_t want_vt = totk_rebase(t->emu_type);
    if (!totk_safe_read(rec, r, t->stride)) return 0;
    uint64_t vt = 0;
    memcpy(&vt, r, 8);
    if (vt != want_vt) return 0;
    uint32_t cnt = 0;
    uint64_t data = 0, copy = 0;
    memcpy(&cnt, r + t->count_off, 4);
    memcpy(&data, r + t->data_off, 8);
    memcpy(&copy, r + t->copy_off, 8);
    if (cnt == 0 || cnt > 4096 || !data || !copy) return 0;
    if (count_out) *count_out = cnt;
    if (data_out) *data_out = data;
    if (copy_out) *copy_out = copy;
    return 1;
}

int totk_get_int(const char *key, int32_t *out) {
    uint64_t rec = lookup_record(&g_tbl_int, key, 0);
    if (!rec) return 0;
    return totk_safe_read(rec + 0x1c, out, 4);
}

int totk_set_int(const char *key, int32_t val) {
    uint64_t rec = lookup_record(&g_tbl_int, key, 0);
    if (!rec) return 0;
    int32_t pair[2] = {val, val};
    return totk_safe_write(rec + 0x1c, pair, sizeof pair);
}

int totk_get_float(const char *key, float *out) {
    uint64_t rec = lookup_record(&g_tbl_float, key, 0);
    if (!rec) return 0;
    return totk_safe_read(rec + 0x1c, out, 4);
}

int totk_set_float(const char *key, float val) {
    uint64_t rec = lookup_record(&g_tbl_float, key, 0);
    if (!rec) return 0;
    float pair[2] = {val, val};
    return totk_safe_write(rec + 0x1c, pair, sizeof pair);
}

int totk_get_bool(const char *key, int *out) {
    uint64_t rec = lookup_record(&g_tbl_bool, key, 0);
    if (!rec) return 0;
    uint8_t b = 0;
    if (!totk_safe_read(rec + 0x16, &b, 1)) return 0;
    if (out) *out = b != 0;
    return 1;
}

int totk_set_bool(const char *key, int val) {
    uint64_t rec = lookup_record(&g_tbl_bool, key, 0);
    if (!rec) return 0;
    uint8_t v[2] = {(uint8_t)(val ? 1 : 0), (uint8_t)(val ? 1 : 0)};
    return totk_safe_write(rec + 0x16, v, 2);
}

int totk_get_enum(const char *key, uint32_t *out) {
    uint64_t rec = lookup_record(&g_tbl_enum, key, 0);
    if (!rec) return 0;
    return totk_safe_read(rec + 0x1c, out, 4);
}

int totk_set_enum(const char *key, uint32_t val) {
    uint64_t rec = lookup_record(&g_tbl_enum, key, 0);
    if (!rec) return 0;
    uint32_t pair[2] = {val, val};
    return totk_safe_write(rec + 0x1c, pair, sizeof pair);
}

int totk_get_int_array(const char *key, uint32_t hash_or_0, int idx, int32_t *out) {
    uint32_t cnt = 0; uint64_t data = 0, copy = 0;
    if (!read_array_ref(&g_tbl_int_arr, key, hash_or_0, &cnt, &data, &copy)) return 0;
    if (idx < 0 || (uint32_t)idx >= cnt) return 0;
    return totk_safe_read(data + (uint64_t)idx * 4, out, 4);
}

int totk_set_int_array(const char *key, uint32_t hash_or_0, int idx, int32_t val) {
    uint32_t cnt = 0; uint64_t data = 0, copy = 0;
    if (!read_array_ref(&g_tbl_int_arr, key, hash_or_0, &cnt, &data, &copy)) return 0;
    if (idx < 0 || (uint32_t)idx >= cnt) return 0;
    return totk_safe_write(data + (uint64_t)idx * 4, &val, 4) &&
           totk_safe_write(copy + (uint64_t)idx * 4, &val, 4);
}

int totk_get_enum_array(const char *key, int idx, uint32_t *out) {
    uint32_t cnt = 0; uint64_t data = 0, copy = 0;
    if (!read_array_ref(&g_tbl_enum_arr, key, 0, &cnt, &data, &copy)) return 0;
    if (idx < 0 || (uint32_t)idx >= cnt) return 0;
    return totk_safe_read(data + (uint64_t)idx * 4, out, 4);
}

int totk_set_enum_array(const char *key, int idx, uint32_t val) {
    uint32_t cnt = 0; uint64_t data = 0, copy = 0;
    if (!read_array_ref(&g_tbl_enum_arr, key, 0, &cnt, &data, &copy)) return 0;
    if (idx < 0 || (uint32_t)idx >= cnt) return 0;
    return totk_safe_write(data + (uint64_t)idx * 4, &val, 4) &&
           totk_safe_write(copy + (uint64_t)idx * 4, &val, 4);
}

int totk_get_str_array(const char *key, int idx, char *out, size_t out_sz) {
    uint32_t cnt = 0; uint64_t data = 0, copy = 0;
    if (!out || !out_sz) return 0;
    if (!read_array_ref(&g_tbl_str_arr, key, 0, &cnt, &data, &copy)) return 0;
    if (idx < 0 || (uint32_t)idx >= cnt) return 0;
    char buf[65] = {0};
    if (!totk_safe_read(data + (uint64_t)idx * 0x50 + 0xc, buf, 64)) return 0;
    buf[64] = 0;
    snprintf(out, out_sz, "%s", buf);
    return 1;
}

int totk_set_str_array(const char *key, int idx, const char *val) {
    uint32_t cnt = 0; uint64_t data = 0, copy = 0;
    if (!read_array_ref(&g_tbl_str_arr, key, 0, &cnt, &data, &copy)) return 0;
    if (idx < 0 || (uint32_t)idx >= cnt) return 0;
    char buf[64] = {0};
    if (val) strncpy(buf, val, sizeof buf - 1);
    uint64_t off = (uint64_t)idx * 0x50 + 0xc;
    return totk_safe_write(data + off, buf, sizeof buf) &&
           totk_safe_write(copy + off, buf, sizeof buf);
}

int totk_pouch_list_int(const char *cat, const char *col, totk_pouch_item_t *out, int max_items, int *used_out, int *cap_out) {
    char name_key[64], col_key[64];
    snprintf(name_key, sizeof name_key, "Pouch.%s.Content.Name", cat);
    snprintf(col_key, sizeof col_key, "Pouch.%s.Content.%s", cat, col);
    uint32_t ncnt = 0, ccnt = 0;
    uint64_t ndata = 0, ncopy = 0, cdata = 0, ccopy = 0;
    if (!read_array_ref(&g_tbl_str_arr, name_key, 0, &ncnt, &ndata, &ncopy)) return 0;
    if (!read_array_ref(&g_tbl_int_arr, col_key, 0, &ccnt, &cdata, &ccopy) || ccnt != ncnt) return 0;
    if (cap_out) *cap_out = (int)ncnt;

    int32_t *vals = (int32_t *)malloc(ccnt * sizeof(int32_t));
    if (!vals) return 0;
    if (!totk_safe_read(cdata, vals, ccnt * sizeof(int32_t))) {
        free(vals);
        return 0;
    }
    int used = 0;
    for (uint32_t i = 0; i < ncnt; i++) {
        char nm[65] = {0};
        if (!totk_safe_read(ndata + (uint64_t)i * 0x50 + 0xc, nm, 64)) {
            free(vals);
            return 0;
        }
        nm[64] = 0;
        if (!nm[0]) break;
        if (out && used < max_items) {
            out[used].slot = (int)i;
            memcpy(out[used].name, nm, 65);
            out[used].value = vals[i];
        }
        used++;
    }
    free(vals);
    if (used_out) *used_out = used;
    return 1;
}

int totk_pouch_list_names(const char *cat, char names[][65], int max_items, int *used_out, int *cap_out) {
    char name_key[64];
    snprintf(name_key, sizeof name_key, "Pouch.%s.Content.Name", cat);
    uint32_t ncnt = 0;
    uint64_t ndata = 0, ncopy = 0;
    if (!read_array_ref(&g_tbl_str_arr, name_key, 0, &ncnt, &ndata, &ncopy)) return 0;
    if (cap_out) *cap_out = (int)ncnt;
    int used = 0;
    for (uint32_t i = 0; i < ncnt; i++) {
        char nm[65] = {0};
        if (!totk_safe_read(ndata + (uint64_t)i * 0x50 + 0xc, nm, 64)) return 0;
        nm[64] = 0;
        if (!nm[0]) break;
        if (names && used < max_items) memcpy(names[used], nm, 65);
        used++;
    }
    if (used_out) *used_out = used;
    return 1;
}

int totk_set_pouch_int(const char *cat, const char *col, int slot, int32_t val) {
    char key[64];
    snprintf(key, sizeof key, "Pouch.%s.Content.%s", cat, col);
    return totk_set_int_array(key, 0, slot, val);
}

int totk_set_pouch_name(const char *cat, int slot, const char *name) {
    char key[64];
    snprintf(key, sizeof key, "Pouch.%s.Content.Name", cat);
    return totk_set_str_array(key, slot, name);
}

// ---- Live component readers/writers ----
int totk_player_int(const char *key, uint64_t *addr_out, int32_t *val_out) {
    uint64_t rec = atomic_load(&g_life_rec);
    if (!valid_life_rec(rec)) return 0;
    uint64_t vt = totk_rebase(0x700368e850ULL);
    uint32_t h = totk_hash32(key);
    for (int i = 0; i < 8; i++) {
        uint8_t b[16];
        uint64_t r = rec + (uint64_t)i * 16ULL;
        if (!totk_safe_read(r, b, 16)) break;
        uint64_t rvt = 0; uint32_t rh = 0; int32_t rv = 0;
        memcpy(&rvt, b, 8);
        memcpy(&rv, b + 8, 4);
        memcpy(&rh, b + 12, 4);
        if (rvt != vt) break;
        if (rh == h) {
            if (addr_out) *addr_out = r + 8;
            if (val_out) *val_out = rv;
            return 1;
        }
    }
    return 0;
}

int totk_set_player_int(const char *key, int32_t val) {
    uint64_t a = 0;
    if (!totk_player_int(key, &a, NULL)) return 0;
    return totk_safe_write(a, &val, 4);
}

int totk_stamina_read(uint64_t *addr_out, float *val_out) {
    uint64_t keys = atomic_load(&g_stamina_keys);
    if (!valid_stamina_keys(keys)) return 0;
    uint64_t a = keys + 16;
    if (addr_out) *addr_out = a;
    if (val_out && !totk_safe_read(a, val_out, 4)) return 0;
    return 1;
}

int totk_battery_read(uint64_t *addr_out, float *val_out) {
    uint64_t keys = atomic_load(&g_battery_keys);
    if (!valid_battery_keys(keys)) return 0;
    uint64_t a = keys + 0x28;
    if (addr_out) *addr_out = a;
    if (val_out && !totk_safe_read(a, val_out, 4)) return 0;
    return 1;
}

int totk_cook_buff_read(uint64_t *cur_addr_out, uint64_t *last_addr_out, totk_cook_buff_t *cur_out) {
    uint64_t keys = atomic_load(&g_cookbuff_keys);
    if (!valid_cookbuff_keys(keys)) return 0;
    uint64_t cur = keys - 0x58;
    uint64_t last = keys - 0x14;
    if (cur_addr_out) *cur_addr_out = cur;
    if (last_addr_out) *last_addr_out = last;
    if (cur_out && !totk_safe_read(cur, cur_out, sizeof *cur_out)) return 0;
    return 1;
}

int totk_apply_cook_buff(int32_t type, int32_t level, float frames) {
    uint64_t cur = 0, last = 0;
    if (!totk_cook_buff_read(&cur, &last, NULL)) return 0;
    // Write level and frames before type so the game never reads the new type with old level/time
    if (!totk_safe_write(cur + 4, &level, 4)) return 0;
    float fs[2] = {frames, frames};
    if (!totk_safe_write(cur + 8, fs, sizeof fs)) return 0;
    if (!totk_safe_write(cur, &type, 4)) return 0;
    if (type > 0) {
        totk_safe_write(last + 4, &level, 4);
        totk_safe_write(last + 8, &frames, 4);
        totk_safe_write(last, &type, 4);
    }
    return 1;
}

uint64_t totk_ultrahand_params(void) {
    uint64_t p = atomic_load(&g_ultrahand_obj);
    return valid_ultrahand(p) ? p : 0;
}

// ---- Actor ring walk ----
typedef int (*actor_visit_fn)(uint64_t proc, void *ctx);

static int walk_actors(actor_visit_fn fn, void *ctx) {
    uint64_t start = atomic_load(&g_ring_start);
    uint64_t act_vt = totk_rebase(0x70039012f8ULL);
    if (!start || !act_vt) return 0;
    uint64_t node = start;
    for (int steps = 0; steps < 100000; steps++) {
        uint64_t vt = 0, proc = 0;
        if (totk_safe_read(node - 0x10, &vt, 8) && vt == act_vt &&
            totk_safe_read(node - 0x10 + 0xf0, &proc, 8) && proc) {
            if (fn(proc, ctx)) return 1;
        }
        uint64_t next = 0;
        if (!totk_safe_read(node + 0x18, &next, 8) || !next) break;
        if (next == start) return 1;
        node = next;
    }
    atomic_store(&g_ring_start, 0);
    return 0;
}

static int is_link_proc(uint64_t p) {
    uint64_t vt = 0, name = 0, proc_vt = totk_rebase(0x7003633078ULL);
    char n[8] = {0};
    return proc_vt && p && totk_safe_read(p, &vt, 8) && vt == proc_vt &&
           totk_safe_read(p + 0x18, &name, 8) && name &&
           totk_safe_read(name, n, 7) && strcmp(n, "Player") == 0;
}

static int find_link_visitor(uint64_t proc, void *ctx) {
    if (is_link_proc(proc)) { *(uint64_t *)ctx = proc; return 1; }
    return 0;
}

uint64_t totk_link_proc(void) {
    uint64_t p = atomic_load(&g_link_proc);
    if (is_link_proc(p)) return p;
    uint64_t found = 0;
    walk_actors(find_link_visitor, &found);
    if (found) atomic_store(&g_link_proc, found);
    return found;
}

int totk_link_pos(float pos[3]) {
    uint64_t proc = totk_link_proc();
    if (!proc) return 0;
    return totk_safe_read(proc + 0x2b4, pos, 12);
}

// ---- Held melee weapon perks ----
static int is_melee_name(const char *n) {
    return !strncmp(n, "Weapon_Sword_", 13) || !strncmp(n, "Weapon_Lsword_", 14) || !strncmp(n, "Weapon_Spear_", 13);
}

static int proc_near(uint64_t proc, const char *want, const float link[3], float *dist2_out, char *got_out) {
    uint64_t vt = 0, name = 0, proc_vt = totk_rebase(0x7003633078ULL);
    uint32_t state = 0;
    char n[64] = {0};
    float p[3] = {0};
    if (!proc_vt || !totk_safe_read(proc, &vt, 8) || vt != proc_vt) return 0;
    if (!totk_safe_read(proc + 0x18, &name, 8) || !name) return 0;
    if (!totk_safe_read(name, n, sizeof n - 1)) return 0;
    if (want && want[0] ? strcmp(n, want) != 0 : !is_melee_name(n)) return 0;
    if (!totk_safe_read(proc + 0x24, &state, 4) || state < 4 || state > 6) return 0;
    if (!totk_safe_read(proc + 0x2b4, p, sizeof p)) return 0;
    float dx = p[0] - link[0], dy = p[1] - link[1], dz = p[2] - link[2];
    float d2 = dx * dx + dy * dy + dz * dz;
    if (d2 > 9.0f) return 0;
    if (dist2_out) *dist2_out = d2;
    if (got_out) memcpy(got_out, n, 64);
    return 1;
}

static uint64_t perk_bits_addr(uint64_t proc) {
    uint64_t comps = 0, weapon = 0, vt = 0;
    uint64_t want_vt = totk_rebase(0x7003633db8ULL);
    if (!want_vt || !totk_safe_read(proc + 0x228, &comps, 8) || !comps) return 0;
    if (!totk_safe_read(comps + 0x208, &weapon, 8) || !weapon) return 0;
    if (!totk_safe_read(weapon + 0x458, &vt, 8) || vt != want_vt) return 0;
    return totk_readable(weapon + 0x498, 16) ? (weapon + 0x498) : 0;
}

typedef struct {
    const char *want;
    float link[3];
    float best_d2;
    uint64_t found_proc;
    char found_name[64];
} held_search_t;

static int held_weapon_visitor(uint64_t proc, void *ctx) {
    held_search_t *s = (held_search_t *)ctx;
    float d2 = 0;
    char n[64] = {0};
    if (proc_near(proc, s->want, s->link, &d2, n) && d2 < s->best_d2 && perk_bits_addr(proc)) {
        s->best_d2 = d2;
        s->found_proc = proc;
        memcpy(s->found_name, n, 64);
    }
    return 0;
}

uint64_t totk_held_weapon_perks(char name_out[64], uint64_t *proc_out) {
    uint64_t link = totk_link_proc();
    if (!link) return 0;
    float lp[3] = {0};
    if (!totk_safe_read(link + 0x2b4, lp, sizeof lp)) return 0;

    char want[65] = {0};
    int32_t slot = -1;
    if (totk_get_int_array("Pouch.Weapon.EquipIndex", 0, 0, &slot) && slot >= 0) {
        totk_get_str_array("Pouch.Weapon.Content.Name", slot, want, sizeof want);
    }

    uint64_t p = atomic_load(&g_held_weapon);
    char got[64] = {0};
    if (p && proc_near(p, want, lp, NULL, got)) {
        uint64_t bits = perk_bits_addr(p);
        if (bits) {
            if (name_out) memcpy(name_out, got, 64);
            if (proc_out) *proc_out = p;
            return bits;
        }
    }

    held_search_t hs = {want, {lp[0], lp[1], lp[2]}, 1e9f, 0, {0}};
    walk_actors(held_weapon_visitor, &hs);
    if (hs.found_proc) {
        atomic_store(&g_held_weapon, hs.found_proc);
        if (name_out) memcpy(name_out, hs.found_name, 64);
        if (proc_out) *proc_out = hs.found_proc;
        return perk_bits_addr(hs.found_proc);
    }
    return 0;
}

// ---- Loaded weapon/bow/shield gear durability holders ----
static int read_gear_at(uint64_t p, totk_gear_t *g) {
    uint64_t h_vt = totk_rebase(0x7003655b20ULL);
    uint64_t r_vt = totk_rebase(0x7003675670ULL);
    uint8_t b[0x48];
    if (!h_vt || !r_vt || !totk_safe_read(p, b, sizeof b)) return 0;
    uint64_t v0 = 0, v1 = 0, v2 = 0, v3 = 0, owner = 0, name_ptr = 0;
    memcpy(&v0, b, 8);
    memcpy(&v1, b + 0x08, 8);
    memcpy(&v2, b + 0x18, 8);
    memcpy(&v3, b + 0x28, 8);
    memcpy(&owner, b + 0x40, 8);
    if (v0 != h_vt || v1 != r_vt || v2 != r_vt || v3 != r_vt || !owner) return 0;
    if (!totk_safe_read(owner + 0x18, &name_ptr, 8) || !name_ptr) return 0;
    memset(g->name, 0, sizeof g->name);
    if (!totk_safe_read(name_ptr, g->name, 8) || memcmp(g->name, "Weapon_", 7) != 0) return 0;
    totk_safe_read(name_ptr, g->name, sizeof g->name - 1);
    g->name[sizeof g->name - 1] = 0;
    g->addr = p;
    g->owner = owner;
    memcpy(&g->life, b + 0x10, 4);
    memcpy(&g->max_life, b + 0x20, 4);
    memcpy(&g->extra_life, b + 0x30, 4);
    return 1;
}

typedef struct {
    uint64_t addrs[64];
    int count;
} gear_collect_t;

static int gear_visitor(uint64_t proc, void *ctx) {
    gear_collect_t *gc = (gear_collect_t *)ctx;
    if (gc->count >= 64) return 1;
    uint64_t name_ptr = 0, comp = 0, life = 0, cur = 0;
    char prefix[8] = {0};
    if (!totk_safe_read(proc + 0x18, &name_ptr, 8) || !name_ptr) return 0;
    if (!totk_safe_read(name_ptr, prefix, 7) || memcmp(prefix, "Weapon_", 7) != 0) return 0;
    if (!totk_safe_read(proc + 0x228, &comp, 8) || !comp) return 0;
    if (!totk_safe_read(comp + 0x2f8, &life, 8) || !life) return 0;
    if (!totk_safe_read(life + 0x1830, &cur, 8) || cur < 8) return 0;
    totk_gear_t g;
    if (read_gear_at(cur - 8, &g)) gc->addrs[gc->count++] = cur - 8;
    return 0;
}

int totk_gear_list(totk_gear_t *out, int max_out) {
    int64_t now = now_ms();
    int rescan = 0;
    pthread_mutex_lock(&g_gear_mu);
    if (now - g_gear_last_ms >= 2000) {
        g_gear_last_ms = now;
        rescan = 1;
    }
    pthread_mutex_unlock(&g_gear_mu);

    if (rescan) {
        gear_collect_t gc = {{0}, 0};
        walk_actors(gear_visitor, &gc);
        pthread_mutex_lock(&g_gear_mu);
        g_gear_count = gc.count;
        if (gc.count > 0) memcpy(g_gear_addrs, gc.addrs, (size_t)gc.count * sizeof(uint64_t));
        pthread_mutex_unlock(&g_gear_mu);
    }

    uint64_t local[64];
    int n = 0;
    pthread_mutex_lock(&g_gear_mu);
    n = g_gear_count;
    if (n > 0) memcpy(local, g_gear_addrs, (size_t)n * sizeof(uint64_t));
    pthread_mutex_unlock(&g_gear_mu);

    int kept = 0;
    for (int i = 0; i < n && kept < max_out; i++) {
        totk_gear_t g;
        if (read_gear_at(local[i], &g)) out[kept++] = g;
    }
    return kept;
}

int totk_set_gear_life(const totk_gear_t *g, int32_t life, int32_t extra_life) {
    totk_gear_t now;
    if (!g || !read_gear_at(g->addr, &now) || now.owner != g->owner) return 0;
    return totk_safe_write(g->addr + 0x10, &life, 4) &&
           totk_safe_write(g->addr + 0x30, &extra_life, 4);
}

// ---- PauseMgr, WorldSpeed, Physics Gravity & LowGravityMgr slot swap ----
int totk_pause_active(uint32_t type) {
    if (!totk_version_ok()) return 0;
    uint64_t mgr = 0, entries = 0;
    uint32_t count = 0;
    uint64_t ptr = totk_rebase(0x7003add388ULL);
    if (!ptr || !totk_safe_read(ptr, &mgr, 8) || !mgr) return 0;
    if (!totk_safe_read(mgr, &count, 4) || !count || count > 256) return 0;
    if (!totk_safe_read(mgr + 8, &entries, 8) || !entries) return 0;

    uint8_t buf[256 * 0x20];
    if (!totk_safe_read(entries, buf, (size_t)count * 0x20)) return 0;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t id = 0; int32_t n = 0;
        memcpy(&id, buf + (size_t)i * 0x20 + 8, 4);
        memcpy(&n, buf + (size_t)i * 0x20 + 0x1c, 4);
        if ((type == 0 || id == type) && n > 0) return 1;
    }
    return 0;
}

uint64_t totk_world_speed_addr(float *cur_scale_out) {
    if (!totk_version_ok()) return 0;
    uint64_t ptr = totk_rebase(0x7003ada848ULL);
    uint64_t base = 0;
    uint32_t pair[2] = {0};
    if (!ptr || !totk_safe_read(ptr, &base, 8) || !base) return 0;
    if (!totk_safe_read(base + 0xb0, pair, 8)) return 0;
    float v = 0, next = 0;
    memcpy(&v, pair, 4);
    memcpy(&next, pair + 1, 4);
    if (!(v >= 0.0f && v <= 10.0f)) return 0;
    if (!(pair[1] == 0x7fc00000u || (next >= 0.0f && next <= 10.0f))) return 0;
    if (cur_scale_out) *cur_scale_out = v;
    return base + 0xb0;
}

uint64_t totk_gravity_scale_addr(float *cur_scale_out) {
    if (!totk_version_ok()) return 0;
    uint64_t p = 0;
    if (!totk_safe_read(totk_rebase(0x7003ad27c8ULL), &p, 8) || !p) return 0;
    if (!totk_safe_read(p + 0xc8, &p, 8) || !p) return 0;
    if (!totk_safe_read(p + 0xc0, &p, 8) || !p) return 0;
    float probe = 0;
    if (!totk_safe_read(p + 0x70, &probe, 4)) return 0;
    if (cur_scale_out) *cur_scale_out = probe;
    return p + 0x70;
}

int totk_pause_gravity_reset(int pause) {
    if (!totk_version_ok()) return -1;
    uint64_t slot = totk_rebase(0x70036d7dd8ULL);
    uint64_t expect = totk_rebase(pause ? 0x7001fb7d90ULL : 0x7001b6b8d8ULL);
    uint64_t value  = totk_rebase(pause ? 0x7001b6b8d8ULL : 0x7001fb7d90ULL);
    uint64_t cur = 0;
    if (!slot || !totk_safe_read(slot, &cur, 8)) return -1;
    if (cur == value) return 1; // already in desired state
    if (cur != expect) return -1;

#ifdef TOTK_HOST_TEST
    return totk_safe_write(slot, &value, 8) ? 1 : -1;
#else
    long ps_raw = sysconf(_SC_PAGESIZE);
    uint64_t ps = ps_raw > 0 ? (uint64_t)ps_raw : 4096ULL;
    uint64_t pg = slot & ~(ps - 1ULL);
    uint64_t st = 0, sz = 0;
    int orig_prot = PROT_READ;
    if (plat_mem_region(pg, &st, &sz, &orig_prot) != 0) orig_prot = PROT_READ;
    if (dm_guest_stop_all(20000000ULL) != 0) return 0; // retry next tick
    if (mprotect((void *)(uintptr_t)pg, (size_t)ps, PROT_READ | PROT_WRITE) != 0) {
        dm_guest_resume_all();
        return -1;
    }
    __atomic_store_n((uint64_t *)(uintptr_t)slot, value, __ATOMIC_SEQ_CST);
    mprotect((void *)(uintptr_t)pg, (size_t)ps, orig_prot);
    dm_guest_resume_all();
    return 1;
#endif
}
