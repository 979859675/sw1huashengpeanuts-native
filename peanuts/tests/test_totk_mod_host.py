"""TOTK 1.4.3 real-time mod menu host C layer, JNI bridge, and Android UI wiring tests.
Compiles dm/peanuts/totk_mod/{totk_mem,totk_mod}.c with -Wall -Wextra -Werror and ASan+UBSan
(when clang/gcc runtime supports it) against a synthetic TOTK 1.4.3 guest memory layout, plus
verifies JNI compilation, CMakeLists, libnxhost.map, zero offset collisions with patches.py,
ProGuard keep rules, and GameActivity/GameSettings/SidePanel/GameAreas/GameHelp parity."""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]

HARNESS_C = r'''
#define TOTK_HOST_TEST 1
#include "dm/peanuts/totk_mod/totk_mem.c"
#include "dm/peanuts/totk_mod/totk_mod.c"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks = 0, fails = 0;
#define CHECK(c, msg) do { checks++; if (!(c)) { fails++; fprintf(stderr, "FAIL line %d: %s\n", __LINE__, msg); } } while (0)

static uint8_t *g_main_mem;
static uint8_t *g_heap;
static const size_t MAIN_SZ = 0x04000000u;
static const size_t HEAP_SZ = 0x02000000u;

static uint64_t rb(uint64_t emu) { return (uint64_t)(uintptr_t)g_main_mem + (emu - TOTK_MAIN_EMU_BASE); }

static void w32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void w64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }
static void wf32(uint8_t *p, float v) { memcpy(p, &v, 4); }

static void set_map_entry(uint8_t *table, int slot, const char *key, uint32_t idx) {
    uint8_t *e = table - 8 - (size_t)slot * 8;
    w32(e, totk_hash32(key));
    w32(e + 4, idx);
}

int main(int argc, char **argv) {
    const char *prefs_dir = argc > 1 ? argv[1] : "/tmp";
    g_main_mem = (uint8_t *)calloc(1, MAIN_SZ);
    g_heap = (uint8_t *)calloc(1, HEAP_SZ);
    assert(g_main_mem && g_heap);

    w64(g_main_mem + (0x70036d7dd8ULL - TOTK_MAIN_EMU_BASE), rb(0x7001fb7d90ULL));

    size_t off = 0x100000;
    #define HALLOC(sz) ({ uint8_t *r = g_heap + off; off = (off + (sz) + 63u) & ~63u; r; })

    uint8_t *int_map_and_tbl = HALLOC(0x40000 + 68 * 0x28);
    uint8_t *int_tbl = int_map_and_tbl + 0x40000;
    for (int i = 0; i < 68; i++) w64(int_tbl + i * 0x28, rb(0x70039419a8ULL));
    set_map_entry(int_tbl, 0, "PlayerStatus.CurrentRupee", 0);
    set_map_entry(int_tbl, 1, "PlayerStatus.MaxLife", 1);
    set_map_entry(int_tbl, 2, "PlayerStatus.ExtraLife", 2);
    w32(int_tbl + 0 * 0x28 + 0x1c, 500);
    w32(int_tbl + 0 * 0x28 + 0x20, 500);
    w32(int_tbl + 1 * 0x28 + 0x1c, 40);
    w32(int_tbl + 1 * 0x28 + 0x20, 40);

    uint8_t *flt_tbl = HALLOC(0x10000 + 20 * 0x28) + 0x10000;
    for (int i = 0; i < 20; i++) w64(flt_tbl + i * 0x28, rb(0x7003941a68ULL));
    set_map_entry(flt_tbl, 0, "PlayerStatus.MaxStamina", 0);
    set_map_entry(flt_tbl, 1, "PlayerStatus.MaxEnergy", 1);
    set_map_entry(flt_tbl, 2, "PlayerStatus.Energy", 2);
    wf32(flt_tbl + 0 * 0x28 + 0x1c, 1000.0f); wf32(flt_tbl + 0 * 0x28 + 0x20, 1000.0f);
    wf32(flt_tbl + 1 * 0x28 + 0x1c, 3000.0f); wf32(flt_tbl + 1 * 0x28 + 0x20, 3000.0f);
    wf32(flt_tbl + 2 * 0x28 + 0x1c, 3000.0f); wf32(flt_tbl + 2 * 0x28 + 0x20, 3000.0f);

    uint8_t *bool_tbl = HALLOC(0x40000 + 64 * 0x18) + 0x40000;
    for (int i = 0; i < 64; i++) w64(bool_tbl + i * 0x18, rb(0x70039418e8ULL));
    int bidx = 0;
    for (int t = 1; t <= 15; t++) {
        char k1[48], k2[48], k3[48];
        snprintf(k1, sizeof k1, "IsActivateCannon.Tower%02d", t);
        snprintf(k2, sizeof k2, "IsOpenCannon.Tower%02d", t);
        snprintf(k3, sizeof k3, "IsVisitLocation.Tower%02d", t);
        set_map_entry(bool_tbl, bidx, k1, (uint32_t)bidx); bidx++;
        set_map_entry(bool_tbl, bidx, k2, (uint32_t)bidx); bidx++;
        set_map_entry(bool_tbl, bidx, k3, (uint32_t)bidx); bidx++;
    }
    set_map_entry(bool_tbl, bidx, "IsVisitLocation.Dungeon001", (uint32_t)bidx); bidx++;
    set_map_entry(bool_tbl, bidx, "IsVisitLocation.CheckPoint001", (uint32_t)bidx); bidx++;
    set_map_entry(bool_tbl, bidx, "CheckPoint_IsDisplayFoliage.CheckPoint001", (uint32_t)bidx); bidx++;

    uint8_t *enum_tbl = HALLOC(0x40000 + 20 * 0x38) + 0x40000;
    for (int i = 0; i < 20; i++) w64(enum_tbl + i * 0x38, rb(0x7003941b28ULL));
    set_map_entry(enum_tbl, 0, "DungeonState.Dungeon001", 0);
    w32(enum_tbl + 0 * 0x38 + 0x1c, totk_hash32("Appear"));
    set_map_entry(enum_tbl, 1, "ArrivalPointState.CheckPoint001", 1);
    w32(enum_tbl + 1 * 0x38 + 0x1c, totk_hash32("Close"));

    uint8_t *ia_tbl = HALLOC(0x40000 + 40 * 0x40) + 0x40000;
    for (int i = 0; i < 40; i++) w64(ia_tbl + i * 0x40, rb(0x7003941a00ULL));
    uint8_t *sa_tbl = HALLOC(0x40000 + 24 * 0x90) + 0x40000;
    for (int i = 0; i < 24; i++) w64(sa_tbl + i * 0x90, rb(0x7003941f40ULL));
    uint8_t *ea_tbl = HALLOC(0x40000 + 20 * 0x50) + 0x40000;
    for (int i = 0; i < 20; i++) w64(ea_tbl + i * 0x50, rb(0x7003941b80ULL));

    int ia_i = 0, sa_i = 0, ea_i = 0;
    #define ADD_IA(name, h_override, cnt, fill) do { \
        uint8_t *d = HALLOC((cnt) * 4), *cp = HALLOC((cnt) * 4); \
        for (int k = 0; k < (cnt); k++) { w32(d + k * 4, (uint32_t)(fill)); w32(cp + k * 4, (uint32_t)(fill)); } \
        uint8_t *r = ia_tbl + ia_i * 0x40; \
        w32(r + 0x20, (cnt)); w64(r + 0x28, (uint64_t)(uintptr_t)d); w64(r + 0x38, (uint64_t)(uintptr_t)cp); \
        uint8_t *me = ia_tbl - 8 - (size_t)ia_i * 8; \
        w32(me, (h_override) ? (h_override) : totk_hash32(name)); w32(me + 4, (uint32_t)ia_i); \
        ia_i++; \
    } while (0)
    #define ADD_SA(name, cnt) do { \
        uint8_t *d = HALLOC((cnt) * 0x50), *cp = HALLOC((cnt) * 0x50); \
        uint8_t *r = sa_tbl + sa_i * 0x90; \
        w32(r + 0x70, (cnt)); w64(r + 0x78, (uint64_t)(uintptr_t)d); w64(r + 0x88, (uint64_t)(uintptr_t)cp); \
        set_map_entry(sa_tbl, sa_i, name, (uint32_t)sa_i); \
        sa_i++; \
    } while (0)
    #define ADD_EA(name, cnt, fill_str) do { \
        uint8_t *d = HALLOC((cnt) * 4), *cp = HALLOC((cnt) * 4); \
        uint32_t fh = totk_hash32(fill_str); \
        for (int k = 0; k < (cnt); k++) { w32(d + k * 4, fh); w32(cp + k * 4, fh); } \
        uint8_t *r = ea_tbl + ea_i * 0x50; \
        w32(r + 0x20, (cnt)); w64(r + 0x28, (uint64_t)(uintptr_t)d); w64(r + 0x38, (uint64_t)(uintptr_t)cp); \
        set_map_entry(ea_tbl, ea_i, name, (uint32_t)ea_i); \
        ea_i++; \
    } while (0)

    ADD_IA("Pouch.Weapon.ValidNum", 0, 1, 4);
    ADD_IA("Pouch.Weapon.EquipIndex", 0, 1, 0);
    ADD_SA("Pouch.Weapon.Content.Name", 20);
    ADD_IA("Pouch.Weapon.Content.Life", 0, 20, -1);
    ADD_IA("Pouch.Weapon.Content.Effect.Value", 0, 20, 0);
    ADD_IA("Pouch.Weapon.Content.ExtraLife", 0, 20, 0);
    ADD_IA("Pouch.Weapon.Content.RecordExtraLife", 0, 20, -1);
    ADD_IA(NULL, 0x6796852bu, 20, -1);
    ADD_EA("Pouch.Weapon.Content.Effect.Type", 20, "None");

    ADD_IA("Pouch.Bow.ValidNum", 0, 1, 5);
    ADD_IA("Pouch.Bow.EquipIndex", 0, 1, -1);
    ADD_IA("Pouch.Shield.ValidNum", 0, 1, 4);
    ADD_IA("Pouch.Shield.EquipIndex", 0, 1, -1);

    ADD_SA("Pouch.Material.Content.Name", 16);
    ADD_IA("Pouch.Material.Content.StockNum", 0, 16, -1);
    ADD_IA(NULL, 0xb532a540u, 16, -1);
    ADD_IA(NULL, 0xe50dcb79u, 16, -1);
    ADD_IA("Pouch.Material.EquipIndex", 0, 1, 1);

    ADD_SA("Pouch.SpecialParts.Content.Name", 16);
    ADD_IA("Pouch.SpecialParts.Content.StockNum", 0, 16, -1);
    ADD_IA(NULL, 0x3bdba89cu, 16, -1);

    ADD_SA("Pouch.Arrow.Content.Name", 4);
    ADD_IA("Pouch.Arrow.Content.StockNum", 0, 4, -1);
    ADD_SA("Pouch.KeyItem.Content.Name", 16);
    ADD_IA("Pouch.KeyItem.Content.StockNum", 0, 16, -1);

    ADD_SA("Pouch.Food.Content.Name", 16);
    ADD_IA("Pouch.Food.Content.StockNum", 0, 16, -1);
    ADD_IA("Pouch.Food.Content.Price", 0, 16, -1);
    ADD_IA("Pouch.Food.Content.LifeRecover", 0, 16, -1);
    ADD_IA("Pouch.Food.Content.Effect.Level", 0, 16, 0);
    ADD_IA("Pouch.Food.Content.Effect.Time", 0, 16, 0);
    ADD_EA("Pouch.Food.Content.Effect.Type", 16, "None");
    ADD_SA("Pouch.Food.Content.MaterialName", 80);

    uint8_t *p_int = HALLOC(48);
    w64(p_int + 0, rb(0x700368e850ULL));  w32(p_int + 8, 20);  w32(p_int + 12, totk_hash32("PlayerStatus.Life"));
    w64(p_int + 16, rb(0x700368e850ULL)); w32(p_int + 24, 40); w32(p_int + 28, totk_hash32("PlayerStatus.MaxLife"));
    w64(p_int + 32, rb(0x700368e850ULL)); w32(p_int + 40, 0);  w32(p_int + 44, totk_hash32("PlayerStatus.ExtraLife"));

    uint8_t *stam = HALLOC(24);
    memcpy(stam, kStaminaKeys, 16); wf32(stam + 16, 400.0f);

    uint8_t *bat = HALLOC(0x40);
    memcpy(bat, kBatteryKeys, 16); wf32(bat + 0x28, 1200.0f);

    uint8_t *cook_blk = HALLOC(0x80);
    uint8_t *cook_keys = cook_blk + 0x58;
    memcpy(cook_keys, kCookBuffKeys, 12);

    uint8_t *uh = HALLOC(0x120);
    w64(uh, rb(0x7003694c88ULL));
    w64(uh + 8, rb(0x7002d027d8ULL));
    wf32(uh + 0xd0, 20.0f); wf32(uh + 0xdc, 20.0f); wf32(uh + 0xd4, -20.0f);
    wf32(uh + 0xbc, 45.0f); wf32(uh + 0xcc, 45.0f); wf32(uh + 0xc0, -45.0f);

    uint8_t *ws_obj = HALLOC(0x100);
    wf32(ws_obj + 0xb0, 1.0f); w32(ws_obj + 0xb4, 0x7fc00000u);
    w64(g_main_mem + (0x7003ada848ULL - TOTK_MAIN_EMU_BASE), (uint64_t)(uintptr_t)ws_obj);

    uint8_t *phys0 = HALLOC(0x100), *phys1 = HALLOC(0x100), *physP = HALLOC(0x100);
    w64(g_main_mem + (0x7003ad27c8ULL - TOTK_MAIN_EMU_BASE), (uint64_t)(uintptr_t)phys0);
    w64(phys0 + 0xc8, (uint64_t)(uintptr_t)phys1);
    w64(phys1 + 0xc0, (uint64_t)(uintptr_t)physP);
    wf32(physP + 0x70, 1.0f);

    uint8_t *link_proc = HALLOC(0x300), *link_actor = HALLOC(0x100), *link_name = HALLOC(32);
    strcpy((char *)link_name, "Player");
    w64(link_proc, rb(0x7003633078ULL));
    w64(link_proc + 8, (uint64_t)(uintptr_t)link_actor);
    w64(link_proc + 0x18, (uint64_t)(uintptr_t)link_name);
    w32(link_proc + 0x24, 4);
    wf32(link_proc + 0x2b4, 10.0f); wf32(link_proc + 0x2b8, 20.0f); wf32(link_proc + 0x2bc, 30.0f);
    w64(link_actor, rb(0x70039012f8ULL));
    w64(link_actor + 0xf0, (uint64_t)(uintptr_t)link_proc);

    uint8_t *wep_proc = HALLOC(0x300), *wep_actor = HALLOC(0x100), *wep_name = HALLOC(32);
    uint8_t *wep_comps = HALLOC(0x400), *wep_comp = HALLOC(0x500), *wep_life = HALLOC(0x2000), *wep_holder = HALLOC(0x60);
    strcpy((char *)wep_name, "Weapon_Sword_070");
    w64(wep_proc, rb(0x7003633078ULL));
    w64(wep_proc + 8, (uint64_t)(uintptr_t)wep_actor);
    w64(wep_proc + 0x18, (uint64_t)(uintptr_t)wep_name);
    w32(wep_proc + 0x24, 4);
    wf32(wep_proc + 0x2b4, 10.5f); wf32(wep_proc + 0x2b8, 20.0f); wf32(wep_proc + 0x2bc, 30.0f);
    w64(wep_proc + 0x228, (uint64_t)(uintptr_t)wep_comps);
    w64(wep_comps + 0x208, (uint64_t)(uintptr_t)wep_comp);
    w64(wep_comp + 0x458, rb(0x7003633db8ULL));
    w64(wep_comp + 0x498, 0x05ULL);
    w64(wep_comps + 0x2f8, (uint64_t)(uintptr_t)wep_life);
    w64(wep_life + 0x1830, (uint64_t)(uintptr_t)(wep_holder + 8));
    w64(wep_holder + 0x00, rb(0x7003655b20ULL));
    w64(wep_holder + 0x08, rb(0x7003675670ULL)); w32(wep_holder + 0x10, 12);
    w64(wep_holder + 0x18, rb(0x7003675670ULL)); w32(wep_holder + 0x20, 40);
    w64(wep_holder + 0x28, rb(0x7003675670ULL)); w32(wep_holder + 0x30, 15);
    w64(wep_holder + 0x40, (uint64_t)(uintptr_t)wep_proc);
    w64(wep_actor, rb(0x70039012f8ULL));
    w64(wep_actor + 0xf0, (uint64_t)(uintptr_t)wep_proc);

    w64(link_actor + 0x28, (uint64_t)(uintptr_t)(wep_actor + 0x10));
    w64(wep_actor + 0x28, (uint64_t)(uintptr_t)(link_actor + 0x10));

    totk_test_set_main(g_main_mem, MAIN_SZ, "wrongbuild");
    totk_test_add_range(g_heap, HEAP_SZ);
    CHECK(!totk_version_ok(), "wrong build id rejected");

    totk_test_set_main(g_main_mem, MAIN_SZ, TOTK_143_BUILD_ID);
    CHECK(totk_version_ok(), "1.4.3 build id accepted");

    nxhost_totk_set_config(1, prefs_dir);
    totk_mem_warm_lookups(1);
    CHECK(totk_table_ready(), "Int table found in single pass");

    char st[4096];
    nxhost_totk_state(st, sizeof st);
    CHECK(strstr(st, "in_world=1\n") && strstr(st, "hearts_life=20\n") && strstr(st, "rupees=500\n"), "state snapshot reads live player stats");

    nxhost_totk_set_flag("infinite_health", "1");
    nxhost_totk_set_flag("infinite_stamina", "1");
    nxhost_totk_set_flag("infinite_battery", "1");
    nxhost_totk_set_flag("lock_rupees", "1");
    nxhost_totk_set_flag("locked_rupees", "88888");
    nxhost_totk_set_flag("uh_infinite", "1");
    nxhost_totk_set_flag("unbreakable", "1");
    nxhost_totk_set_flag("time_scale", "0.5");
    nxhost_totk_set_flag("time_on", "1");
    nxhost_totk_set_flag("gravity_scale", "0.25");
    nxhost_totk_set_flag("gravity_on", "1");
    nxhost_totk_set_flag("perk_bit_set", "53:1");

    totk_set_pouch_name("Weapon", 0, "Weapon_Sword_070");
    totk_set_pouch_int("Weapon", "Life", 0, 12);

    totk_mod_tick();

    int32_t hp = 0, rup = 0, wlife = 0; float cur_st = 0, cur_bat = 0, uh_far = 0, ws[2] = {0}, gr = 0; uint64_t pk = 0;
    totk_player_int("PlayerStatus.Life", NULL, &hp);
    totk_get_int("PlayerStatus.CurrentRupee", &rup);
    totk_stamina_read(NULL, &cur_st);
    totk_battery_read(NULL, &cur_bat);
    memcpy(&uh_far, uh + 0xd0, 4);
    memcpy(ws, ws_obj + 0xb0, 8);
    memcpy(&gr, physP + 0x70, 4);
    memcpy(&wlife, wep_holder + 0x10, 4);
    memcpy(&pk, wep_comp + 0x498, 8);

    CHECK(hp == 40, "infinite health refilled life to max");
    CHECK(rup == 88888, "locked rupees updated value+copy");
    CHECK(cur_st == 1000.0f, "infinite stamina refilled");
    CHECK(cur_bat == 3000.0f, "infinite battery refilled");
    CHECK(uh_far == 1000.0f, "ultrahand range boosted");
    CHECK(wlife == 40, "unbreakable repaired held weapon actor");
    CHECK(ws[0] == 0.5f && ws[1] == 0.5f, "world speed target & current set");
    CHECK(gr == 0.25f, "gravity scale set");
    uint64_t slot_v = 0; memcpy(&slot_v, g_main_mem + (0x70036d7dd8ULL - TOTK_MAIN_EMU_BASE), 8);
    CHECK(slot_v == rb(0x7001b6b8d8ULL), "LowGravityMgr vtable slot swapped to empty fn");
    CHECK(pk == (0x05ULL | (1ULL << 53)), "weapon perk bit 53 ORed onto original bits");

    nxhost_totk_set_flag("uh_infinite", "0");
    nxhost_totk_set_flag("time_on", "0");
    nxhost_totk_set_flag("gravity_on", "0");
    nxhost_totk_set_flag("perk_bit_set", "53:0");
    totk_mod_tick();

    memcpy(&uh_far, uh + 0xd0, 4);
    memcpy(ws, ws_obj + 0xb0, 8);
    memcpy(&gr, physP + 0x70, 4);
    memcpy(&slot_v, g_main_mem + (0x70036d7dd8ULL - TOTK_MAIN_EMU_BASE), 8);
    memcpy(&pk, wep_comp + 0x498, 8);
    CHECK(uh_far == 20.0f, "ultrahand restored original far range");
    CHECK(ws[0] == 1.0f && ws[1] == 1.0f, "world speed restored to 1.0");
    CHECK(gr == 1.0f, "gravity restored to 1.0");
    CHECK(slot_v == rb(0x7001fb7d90ULL), "LowGravityMgr vtable slot restored");
    CHECK(pk == 0x05ULL, "weapon perks restored original bits");

    char out[256];
    CHECK(nxhost_totk_action("add_gear", "Weapon", "Weapon_Sword_001", 36, 0, 0, out, sizeof out), "add_gear weapon ok");
    CHECK(nxhost_totk_action("create_meal", "Item_Cook_C_17", "AttackUp|3|1800|2", 40, 0, 0, out, sizeof out), "create_meal ok");
    CHECK(nxhost_totk_action("add_stack_item", "Material", "Item_Ore_A", 25, 0, 0, out, sizeof out), "add material 1 ok");
    CHECK(nxhost_totk_action("add_stack_item", "Material", "Item_Fruit_A", 10, 0, 0, out, sizeof out), "add material 2 ok");
    CHECK(nxhost_totk_action("remove_pouch_item", "Material", "Item_Ore_A", 0, 0, 0, out, sizeof out), "remove material 1 compacted");
    int32_t mat_eq = -1; totk_get_int_array("Pouch.Material.EquipIndex", 0, 0, &mat_eq);
    CHECK(mat_eq == 0, "remove compacted Material EquipIndex 1 -> 0");

    CHECK(nxhost_totk_action("unlock_all_towers", "", "", 0, 0, 0, out, sizeof out), "unlock towers ok");
    CHECK(nxhost_totk_action("mark_all_shrines", "", "", 0, 0, 0, out, sizeof out), "mark shrines ok");
    CHECK(nxhost_totk_action("unlock_all_lightroots", "", "", 0, 0, 0, out, sizeof out), "unlock lightroots ok");

    int b_tw = 0, b_sh = 0, b_lr = 0; uint32_t lr_enum = 0;
    totk_get_bool("IsActivateCannon.Tower15", &b_tw);
    totk_get_bool("IsVisitLocation.Dungeon001", &b_sh);
    totk_get_bool("CheckPoint_IsDisplayFoliage.CheckPoint001", &b_lr);
    totk_get_enum("ArrivalPointState.CheckPoint001", &lr_enum);
    CHECK(b_tw && b_sh && b_lr && lr_enum == totk_hash32("Open"), "all travel unlock flags written");

    char list_buf[8192];
    int ln = nxhost_totk_list("pouch", "Food", list_buf, sizeof list_buf);
    CHECK(ln > 0 && strstr(list_buf, "Item_Cook_C_17\t2\t40\t"), "list food pouch returns created meal");

    nxhost_totk_set_flag("item_mult", "5");
    nxhost_totk_set_flag("item_mult_on", "1");
    g_inv_next_ms = 0;
    totk_mod_tick();
    totk_set_pouch_int("Material", "StockNum", 0, 12);
    g_inv_next_ms = 0;
    totk_mod_tick();
    totk_pouch_item_t mitems[8]; int mused = 0, mcap = 0;
    totk_pouch_list_int("Material", "StockNum", mitems, 8, &mused, &mcap);
    CHECK(mused == 1 && mitems[0].value == 20, "item multiplier multiplied +2 pickup x5 -> 20");

    printf("totk_mod_host_test: %d checks, %d failed\n", checks, fails);
    free(g_heap);
    free(g_main_mem);
    return fails != 0;
}
'''

JNI_STUB = r'''
#pragma once
#include <stdint.h>
typedef uint8_t jboolean;
typedef int32_t jint;
typedef int32_t jsize;
typedef uint16_t jchar;
typedef void* jobject;
typedef void* jclass;
typedef void* jstring;
#define JNIEXPORT
#define JNICALL
struct JNINativeInterface {
    const char *(*GetStringUTFChars)(const struct JNINativeInterface **env, jstring s, jboolean *iscopy);
    void (*ReleaseStringUTFChars)(const struct JNINativeInterface **env, jstring s, const char *utf);
    jstring (*NewStringUTF)(const struct JNINativeInterface **env, const char *utf);
    jstring (*NewString)(const struct JNINativeInterface **env, const jchar *u, jsize len);
};
typedef const struct JNINativeInterface *JNIEnv;
'''


class TotkModHostTests(unittest.TestCase):
    def test_c_host_harness(self):
        cc = shutil.which('cc') or shutil.which('gcc') or shutil.which('clang')
        if not cc:
            self.skipTest('no C compiler')
        with tempfile.TemporaryDirectory(prefix='totk_host_') as td:
            src = Path(td) / 'harness.c'
            exe = Path(td) / 'harness'
            prefs = Path(td) / 'prefs'
            prefs.mkdir()
            src.write_text(HARNESS_C, encoding='utf-8')
            cmd = [cc, '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
                   '-fsanitize=address,undefined', '-pthread', f'-I{ROOT}', str(src), '-lm', '-o', str(exe)]
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode != 0 and 'libasan' in r.stderr:
                cmd = [c for c in cmd if not c.startswith('-fsanitize=')]
                r = subprocess.run(cmd, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            run = subprocess.run([str(exe), str(prefs)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + '\n' + run.stderr)
            self.assertIn('0 failed', run.stdout)
            self.assertTrue((prefs / 'totk_cheats.ini').is_file())

    def test_jni_compiles(self):
        cc = shutil.which('cc') or shutil.which('gcc') or shutil.which('clang')
        if not cc:
            self.skipTest('no C compiler')
        with tempfile.TemporaryDirectory(prefix='totk_jni_') as td:
            (Path(td) / 'jni.h').write_text(JNI_STUB, encoding='utf-8')
            obj = Path(td) / 'totk_mod_jni.o'
            jni_c = ROOT / 'dm/peanuts/totk_mod/totk_mod_jni.c'
            r = subprocess.run([cc, '-c', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
                                f'-I{td}', str(jni_c), '-o', str(obj)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)

    def test_native_and_android_wiring(self):
        peanuts_c = (ROOT / 'dm/peanuts/peanuts.c').read_text(encoding='utf-8')
        self.assertIn('totk_mod_tick();', peanuts_c)
        host_cmake = (ROOT / 'android/host/CMakeLists.txt').read_text(encoding='utf-8')
        self.assertIn('totk_mod/totk_mem.c', host_cmake)
        self.assertIn('totk_mod/totk_mod.c', host_cmake)
        cpp_cmake = (ROOT / 'android/app/src/main/cpp/CMakeLists.txt').read_text(encoding='utf-8')
        self.assertIn('totk_mod/totk_mod_jni.c', cpp_cmake)
        map_file = (ROOT / 'android/host/libnxhost.map').read_text(encoding='utf-8')
        self.assertIn('nxhost_*;', map_file)
        patches_py = (ROOT / 'dm/games/0100F2C0115B6000/patches.py').read_text(encoding='utf-8')
        self.assertNotIn('036d7dd8', patches_py.lower())

        ga = (ROOT / 'android/app/src/main/java/dev/nxnative/android/GameActivity.java').read_text(encoding='utf-8')
        for marker in ('TotkModOverlay.attach(', 'TotkModOverlay.onHostStarted(', 'TotkModOverlay.detach(', 'TotkModOverlay.onBackPressed('):
            self.assertIn(marker, ga)
        gs = (ROOT / 'android/app/src/main/java/dev/nxnative/android/GameSettings.java').read_text(encoding='utf-8')
        self.assertIn('TotkModPrefs.offered(', gs)
        sp = (ROOT / 'android/app/src/main/java/dev/nxnative/android/SidePanel.java').read_text(encoding='utf-8')
        self.assertIn('totkModRows();', sp)
        areas = (ROOT / 'android/app/src/main/java/dev/peanuts/ui/GameAreas.java').read_text(encoding='utf-8')
        self.assertIn('"实时模组菜单", "mods"', areas)
        help_src = (ROOT / 'android/app/src/main/java/dev/peanuts/ui/GameHelp.java').read_text(encoding='utf-8')
        self.assertIn('m.put("实时模组菜单",', help_src)
        pg = (ROOT / 'android/app/proguard-rules.pro').read_text(encoding='utf-8')
        self.assertIn('dev.nxnative.android.TotkModBridge', pg)
        self.assertIn('dev.peanuts.mods.totk.**', pg)


if __name__ == '__main__':
    unittest.main()
