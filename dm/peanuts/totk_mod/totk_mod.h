#ifndef TOTK_MOD_H
#define TOTK_MOD_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TOTK_TITLE_ID "0100F2C0115B6000"
#define TOTK_143_BUILD_ID "277178b7dba1b6d4949a84778d4abc58"
#define TOTK_MAIN_EMU_BASE 0x7000000000ULL
#define TOTK_MAX_STACK 999

typedef struct {
    int slot;
    char name[65];
    int32_t value;
} totk_pouch_item_t;

typedef struct {
    uint64_t addr;
    uint64_t owner;
    char name[64];
    int32_t life;
    int32_t max_life;
    int32_t extra_life;
} totk_gear_t;

typedef struct {
    int32_t type;
    int32_t level;
    float frames;
    float frames2;
} totk_cook_buff_t;

// ---- Exported nxhost_totk_* API (visible across libnxhost -> libnxlaunch JNI via #pragma weak) ----
void nxhost_totk_set_config(int enabled, const char *prefs_dir);
void nxhost_totk_set_flag(const char *key, const char *val);
int nxhost_totk_state(char *out, int cap);
int nxhost_totk_action(const char *cmd, const char *arg1, const char *arg2, int i1, int i2, int i3, char *out, int out_cap);
int nxhost_totk_list(const char *kind, const char *cat, char *out, int out_cap);

// ---- Called once per rendered frame from peanuts_tick() ----
void totk_mod_tick(void);

// ---- Internal host memory layer (also testable on Linux host via TOTK_HOST_TEST) ----
uint32_t totk_hash32(const char *s);
int totk_version_ok(void);
uint64_t totk_rebase(uint64_t emu70_addr);
int totk_safe_read(uint64_t addr, void *out, size_t len);
int totk_safe_write(uint64_t addr, const void *src, size_t len);
int totk_readable(uint64_t addr, size_t len);

void totk_mem_reset_caches(void);
void totk_mem_warm_lookups(int force_immediate);
int totk_table_ready(void);
const char *totk_mem_status(void);
void totk_mem_diag(char *out, int cap);

int totk_get_int(const char *key, int32_t *out);
int totk_set_int(const char *key, int32_t val);
int totk_get_float(const char *key, float *out);
int totk_set_float(const char *key, float val);
int totk_get_bool(const char *key, int *out);
int totk_set_bool(const char *key, int val);
int totk_get_enum(const char *key, uint32_t *out);
int totk_set_enum(const char *key, uint32_t val);
int totk_get_int_array(const char *key, uint32_t hash_or_0, int idx, int32_t *out);
int totk_set_int_array(const char *key, uint32_t hash_or_0, int idx, int32_t val);
int totk_get_enum_array(const char *key, int idx, uint32_t *out);
int totk_set_enum_array(const char *key, int idx, uint32_t val);
int totk_get_str_array(const char *key, int idx, char *out, size_t out_sz);
int totk_set_str_array(const char *key, int idx, const char *val);

int totk_pouch_list_int(const char *cat, const char *col, totk_pouch_item_t *out, int max_items, int *used_out, int *cap_out);
int totk_pouch_list_names(const char *cat, char names[][65], int max_items, int *used_out, int *cap_out);
int totk_set_pouch_int(const char *cat, const char *col, int slot, int32_t val);
int totk_set_pouch_name(const char *cat, int slot, const char *name);

int totk_player_int(const char *key, uint64_t *addr_out, int32_t *val_out);
int totk_set_player_int(const char *key, int32_t val);
int totk_stamina_read(uint64_t *addr_out, float *val_out);
int totk_battery_read(uint64_t *addr_out, float *val_out);
int totk_cook_buff_read(uint64_t *cur_addr_out, uint64_t *last_addr_out, totk_cook_buff_t *cur_out);
int totk_apply_cook_buff(int32_t type, int32_t level, float frames);
uint64_t totk_ultrahand_params(void);

uint64_t totk_link_proc(void);
int totk_link_pos(float pos[3]);
uint64_t totk_held_weapon_perks(char name_out[64], uint64_t *proc_out);
int totk_gear_list(totk_gear_t *out, int max_out);
int totk_set_gear_life(const totk_gear_t *g, int32_t life, int32_t extra_life);

int totk_pause_active(uint32_t type);
uint64_t totk_world_speed_addr(float *cur_scale_out);
uint64_t totk_gravity_scale_addr(float *cur_scale_out);
int totk_pause_gravity_reset(int pause);

#ifdef __cplusplus
}
#endif

#endif
