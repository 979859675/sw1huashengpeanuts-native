package dev.peanuts.mods.totk;

import android.content.Context;
import android.content.SharedPreferences;

import java.util.Locale;

/**
 * 王国之泪 1.4.3 实时模组悬浮菜单设置与记忆状态。
 * 供启动器游戏详情页（GameSettings）与游戏内（TotkModOverlay / SidePanel）同步读写。
 */
public final class TotkModPrefs {
    private TotkModPrefs() {}

    public static final String TOTK_TITLE_ID = "0100F2C0115B6000";
    public static final String TOTK_143_BUILD = "277178b7dba1b6d4949a84778d4abc58";
    public static final String ON = "启动《王国之泪》时显示实时模组悬浮菜单（可一键收起为边缘悬浮球）";
    public static final String OFF = "隐藏实时模组悬浮菜单";

    private static final String PREFS = "peanuts_totk_mod";
    private static final String K_ENABLED = "enabled";
    private static final String K_BUBBLE_RIGHT = "bubble_right";
    private static final String K_BUBBLE_Y_FRAC = "bubble_y_frac";
    private static final String K_AUTO_OPEN = "auto_open";
    private static final String K_PAUSE_ON_OPEN = "pause_on_open";

    @SuppressWarnings("deprecation")
    private static SharedPreferences prefs(Context c) {
        return c.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_MULTI_PROCESS);
    }

    public static boolean isTotk(String titleId) {
        return titleId != null && TOTK_TITLE_ID.equals(titleId.trim().toUpperCase(Locale.ROOT));
    }

    public static boolean offered(String titleId) {
        return isTotk(titleId);
    }

    /** 默认开启，让玩家进入《王国之泪》即可使用实时模组悬浮菜单；可在菜单内或游戏设置关闭 */
    public static boolean enabled(Context c, String titleId) {
        return isTotk(titleId) && prefs(c).getBoolean(K_ENABLED, true);
    }

    public static void enabled(Context c, String titleId, boolean on) {
        if (isTotk(titleId)) prefs(c).edit().putBoolean(K_ENABLED, on).apply();
    }

    public static boolean autoOpen(Context c) {
        return prefs(c).getBoolean(K_AUTO_OPEN, true);
    }

    public static void autoOpen(Context c, boolean on) {
        prefs(c).edit().putBoolean(K_AUTO_OPEN, on).apply();
    }

    public static boolean pauseOnOpen(Context c) {
        return prefs(c).getBoolean(K_PAUSE_ON_OPEN, false);
    }

    public static void pauseOnOpen(Context c, boolean on) {
        prefs(c).edit().putBoolean(K_PAUSE_ON_OPEN, on).apply();
    }

    public static boolean bubbleRight(Context c) {
        return prefs(c).getBoolean(K_BUBBLE_RIGHT, true);
    }

    public static void bubbleRight(Context c, boolean right) {
        prefs(c).edit().putBoolean(K_BUBBLE_RIGHT, right).apply();
    }

    public static float bubbleYFrac(Context c) {
        return Math.max(0.10f, Math.min(0.85f, prefs(c).getFloat(K_BUBBLE_Y_FRAC, 0.22f)));
    }

    public static void bubbleYFrac(Context c, float frac) {
        float clamped = Math.max(0.08f, Math.min(0.88f, frac));
        prefs(c).edit().putFloat(K_BUBBLE_Y_FRAC, clamped).apply();
    }
}
