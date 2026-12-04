package dev.nxnative.android;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * PEANUTS: JNI bridge to dm/peanuts/totk_mod/totk_mod_jni.c -> libnxhost's nxhost_totk_* APIs.
 * Every call tolerates UnsatisfiedLinkError when the native host is not loaded.
 */
public final class TotkModBridge {
    private TotkModBridge() {}

    public static native void nativeSetConfig(String configDir, String buildId);
    public static native void nativeSetFlag(String key, String value);
    public static native String nativeState();
    public static native String nativeAction(String cmd, String arg1, String arg2, int i1, int i2, int i3);
    public static native String nativeList(String kind, String arg);

    public static void setConfig(String configDir, String buildId) {
        try { nativeSetConfig(configDir != null ? configDir : "", buildId != null ? buildId : ""); }
        catch (UnsatisfiedLinkError ignored) {}
    }

    public static void setFlag(String key, String value) {
        if (key == null) return;
        try { nativeSetFlag(key, value != null ? value : ""); }
        catch (UnsatisfiedLinkError ignored) {}
    }

    public static void setBool(String key, boolean on) {
        setFlag(key, on ? "1" : "0");
    }

    public static String rawState() {
        try {
            String s = nativeState();
            return s != null ? s : "";
        } catch (UnsatisfiedLinkError ignored) {
            return "";
        }
    }

    public static ActionResult action(String cmd, String arg1, String arg2, int i1, int i2, int i3) {
        try {
            String r = nativeAction(cmd != null ? cmd : "", arg1, arg2, i1, i2, i3);
            if (r == null || r.isEmpty()) return new ActionResult(false, "未连接到宿主模块");
            int nl = r.indexOf('\n');
            if (nl < 0) return new ActionResult("1".equals(r.trim()), "");
            boolean ok = "1".equals(r.substring(0, nl).trim());
            String msg = r.substring(nl + 1).trim();
            return new ActionResult(ok, msg);
        } catch (UnsatisfiedLinkError e) {
            return new ActionResult(false, "原生运行库未加载");
        }
    }

    public static ActionResult action(String cmd) {
        return action(cmd, null, null, 0, 0, 0);
    }

    public static ActionResult action(String cmd, int i1) {
        return action(cmd, null, null, i1, 0, 0);
    }

    public static String rawList(String kind, String cat) {
        try {
            String s = nativeList(kind != null ? kind : "", cat);
            return s != null ? s : "";
        } catch (UnsatisfiedLinkError ignored) {
            return "";
        }
    }

    public static final class ActionResult {
        public final boolean ok;
        public final String message;

        ActionResult(boolean ok, String message) {
            this.ok = ok;
            this.message = message;
        }
    }

    public static final class State {
        public boolean enabled, ready, inWorld, paused;
        public String version = "", status = "未连接", diag = "";

        public boolean hasHp;
        public int heartsLife, heartsMax, heartsExtra;

        public boolean hasStamina;
        public float stamina, maxStamina = 1000f;

        public boolean hasBattery;
        public float battery, maxEnergy = 1000f;

        public boolean hasRupees;
        public int rupees;

        public boolean hasBuff;
        public int buffType, buffLevel;
        public String buffName = "None";
        public float buffFrames;

        public boolean hasWorldSpeed, hasGravity, uhReady, heldReady;
        public float worldSpeed = 1f, gravity = 1f;
        public String heldWeapon = "";

        public int validWeapon, validBow, validShield;
        public int equipWeapon = -1, equipBow = -1, equipShield = -1;
        public int towersOn;

        public boolean fRemember = true, fInfHp, fInfStam, fHoldStam, fInfBat, fLockRup;
        public boolean fUhInf, fUnbrk, fMultOn, fBuffHold, fGravOn, fTimeOn;
        public float fMaxStam = 1000f, fBuffFrames = 54000f, fGravScale = 1f, fTimeScale = 1f;
        public int fLockedRup = 999999, fMult = 2, fBuffType = 14, fBuffLv = 3;
        public long fPerkLo, fPerkHi;

        public boolean isPerkOn(int bit) {
            if (bit < 0 || bit >= 128) return false;
            return bit < 64 ? ((fPerkLo >>> bit) & 1L) != 0L : ((fPerkHi >>> (bit - 64)) & 1L) != 0L;
        }
    }

    public static State state() {
        State st = new State();
        String raw = rawState();
        if (raw.isEmpty()) return st;
        Map<String, String> m = new HashMap<>(64);
        for (String line : raw.split("\n")) {
            int eq = line.indexOf('=');
            if (eq > 0) m.put(line.substring(0, eq), line.substring(eq + 1));
        }
        st.enabled = b(m, "enabled");
        st.ready = b(m, "ready");
        st.inWorld = b(m, "in_world");
        st.paused = b(m, "paused");
        st.version = s(m, "version", "");
        st.status = s(m, "status", "扫描中");
        st.diag = s(m, "diag", "");
        st.hasHp = b(m, "has_hp");
        st.heartsLife = i(m, "hearts_life", 0);
        st.heartsMax = i(m, "hearts_max", 0);
        st.heartsExtra = i(m, "hearts_extra", 0);
        st.hasStamina = b(m, "has_stamina");
        st.stamina = f(m, "stamina", 0f);
        st.maxStamina = f(m, "max_stamina", 1000f);
        st.hasBattery = b(m, "has_battery");
        st.battery = f(m, "battery", 0f);
        st.maxEnergy = f(m, "max_energy", 1000f);
        st.hasRupees = b(m, "has_rupees");
        st.rupees = i(m, "rupees", 0);
        st.hasBuff = b(m, "has_buff");
        st.buffType = i(m, "buff_type", 0);
        st.buffName = s(m, "buff_name", "None");
        st.buffLevel = i(m, "buff_level", 0);
        st.buffFrames = f(m, "buff_frames", 0f);
        st.hasWorldSpeed = b(m, "has_ws");
        st.worldSpeed = f(m, "world_speed", 1f);
        st.hasGravity = b(m, "has_grav");
        st.gravity = f(m, "gravity", 1f);
        st.uhReady = b(m, "uh_ready");
        st.heldWeapon = s(m, "held_weapon", "");
        st.heldReady = b(m, "held_ready");
        st.validWeapon = i(m, "valid_weapon", 0);
        st.validBow = i(m, "valid_bow", 0);
        st.validShield = i(m, "valid_shield", 0);
        st.equipWeapon = i(m, "equip_weapon", -1);
        st.equipBow = i(m, "equip_bow", -1);
        st.equipShield = i(m, "equip_shield", -1);
        st.towersOn = i(m, "towers_on", 0);
        st.fRemember = b(m, "f_remember");
        st.fInfHp = b(m, "f_inf_hp");
        st.fInfStam = b(m, "f_inf_stam");
        st.fHoldStam = b(m, "f_hold_stam");
        st.fMaxStam = f(m, "f_max_stam", 1000f);
        st.fInfBat = b(m, "f_inf_bat");
        st.fLockRup = b(m, "f_lock_rup");
        st.fLockedRup = i(m, "f_locked_rup", 999999);
        st.fUhInf = b(m, "f_uh_inf");
        st.fUnbrk = b(m, "f_unbrk");
        st.fMultOn = b(m, "f_mult_on");
        st.fMult = i(m, "f_mult", 2);
        st.fBuffHold = b(m, "f_buff_hold");
        st.fBuffType = i(m, "f_buff_type", 14);
        st.fBuffLv = i(m, "f_buff_lv", 3);
        st.fBuffFrames = f(m, "f_buff_frames", 54000f);
        st.fPerkLo = l(m, "f_perk_lo", 0L);
        st.fPerkHi = l(m, "f_perk_hi", 0L);
        st.fGravOn = b(m, "f_grav_on");
        st.fGravScale = f(m, "f_grav_scale", 1f);
        st.fTimeOn = b(m, "f_time_on");
        st.fTimeScale = f(m, "f_time_scale", 1f);
        return st;
    }

    public static final class PouchEntry {
        public final int slot;
        public final String id;
        public final int value;      // Life for Weapon/Bow/Shield, StockNum otherwise
        public final int extraA;     // effectHash (gear) or lifeRecover (food)
        public final int extraB;     // effectValue (gear) or effectHash (food)
        public final int extraC;     // extraLife (gear) or level (food)
        public final int extraD;     // recordExtraLife (weapon) or time (food)

        PouchEntry(int slot, String id, int value, int extraA, int extraB, int extraC, int extraD) {
            this.slot = slot;
            this.id = id;
            this.value = value;
            this.extraA = extraA;
            this.extraB = extraB;
            this.extraC = extraC;
            this.extraD = extraD;
        }
    }

    public static List<PouchEntry> listPouch(String cat) {
        String raw = rawList("pouch", cat);
        List<PouchEntry> out = new ArrayList<>();
        if (raw.isEmpty()) return out;
        for (String line : raw.split("\n")) {
            if (line.isEmpty()) continue;
            String[] p = line.split("\t", -1);
            if (p.length < 3) continue;
            int slot = parseInt(p[0], -1);
            String id = p[1];
            if (slot < 0 || id.isEmpty()) continue;
            int val = parseInt(p[2], 0);
            int a = p.length > 3 ? parseInt(p[3], 0) : 0;
            int b = p.length > 4 ? parseInt(p[4], 0) : 0;
            int c = p.length > 5 ? parseInt(p[5], 0) : 0;
            int d = p.length > 6 ? parseInt(p[6], 0) : 0;
            out.add(new PouchEntry(slot, id, val, a, b, c, d));
        }
        return out;
    }

    public static boolean[] listTowers() {
        boolean[] out = new boolean[15];
        String raw = rawList("towers", "");
        if (raw.isEmpty()) return out;
        for (String line : raw.split("\n")) {
            String[] p = line.split("\t", -1);
            if (p.length < 2) continue;
            int idx = parseInt(p[0], 0);
            if (idx >= 1 && idx <= 15) out[idx - 1] = "1".equals(p[1].trim());
        }
        return out;
    }

    private static boolean b(Map<String, String> m, String k) { return "1".equals(m.get(k)); }
    private static String s(Map<String, String> m, String k, String d) { String v = m.get(k); return v != null ? v : d; }
    private static int i(Map<String, String> m, String k, int d) { return parseInt(m.get(k), d); }
    private static float f(Map<String, String> m, String k, float d) {
        String v = m.get(k);
        if (v == null || v.isEmpty()) return d;
        try { return Float.parseFloat(v); } catch (NumberFormatException e) { return d; }
    }
    private static long l(Map<String, String> m, String k, long d) {
        String v = m.get(k);
        if (v == null || v.isEmpty()) return d;
        try { return Long.parseUnsignedLong(v); } catch (NumberFormatException e) { return d; }
    }
    private static int parseInt(String v, int d) {
        if (v == null || v.isEmpty()) return d;
        try { return (int) Long.parseLong(v.trim()); } catch (NumberFormatException e) { return d; }
    }

    public static String formatHearts(int quarterHearts) {
        int q = Math.max(0, quarterHearts);
        return String.format(Locale.ROOT, "%.2f", q / 4.0f).replaceAll("\\.?0+$", "");
    }
}
