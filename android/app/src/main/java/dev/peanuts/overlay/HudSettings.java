package dev.peanuts.overlay;

import android.content.Context;
import android.content.SharedPreferences;
import android.app.AlertDialog;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.util.Arrays;
import java.util.HashSet;
import java.util.Set;

/**
 * PEANUTS：性能浮窗面板中附加的预设与样式设置项（与 Overlay.ITEMS 一一对应）。
 */
public final class HudSettings {
    private HudSettings() {}

    /** 与 Overlay.ITEMS 保持一致（键名、中文标签） */
    static final String[][] LABELS = {
            {"fps", "帧率与帧生成时间"},
            {"throttle", "温控降频指示灯（绿 / 黄 / 红）"},
            {"gpu", "单帧 GPU 耗时"},
            {"cpu", "CPU 频率上限"},
            {"battery", "电池温度与电量"},
            {"soc", "SoC 温度（最热 CPU / GPU 核心）"},
            {"graph", "帧生成时间曲线与 1% Low"},
            {"driver", "GPU 驱动"},
            {"tag", "版本标签"},
            {"memory", "内存占用（游戏与系统总计）"},
    };
    private static final String MASTER = "在游戏中显示性能浮窗";

    static final String DEFAULT_PRESET = "full";
    static final String[] MINIMAL = {"fps", "graph"};
    static final String[] NORMAL = {"fps", "graph", "throttle", "soc", "battery", "driver", "tag"};

    static final String[] PILL_MINIMAL = {"fps"};
    static final String[] PILL_NORMAL = {"fps", "graph", "soc"};
    static final String[] PILL_FULL = {"fps", "throttle", "graph", "low", "soc", "battery", "memory"};

    static Set<String> pillItems(String preset) {
        switch (preset) {
            case "minimal": return new HashSet<>(Arrays.asList(PILL_MINIMAL));
            case "normal": return new HashSet<>(Arrays.asList(PILL_NORMAL));
            case "full": return new HashSet<>(Arrays.asList(PILL_FULL));
            default: return null;
        }
    }

    static Set<String> items(String preset) {
        switch (preset) {
            case "minimal": return new HashSet<>(Arrays.asList(MINIMAL));
            case "normal": return new HashSet<>(Arrays.asList(NORMAL));
            case "full": { Set<String> all = new HashSet<>(); for (String[] l : LABELS) all.add(l[0]); return all; }
            default: return null;
        }
    }

    @SuppressWarnings("deprecation")
    private static SharedPreferences prefs(Context c) { return c.getSharedPreferences(Hud.PREFS, Context.MODE_MULTI_PROCESS); }

    public static void rows(Context c, LinearLayout box) {
        SharedPreferences p = prefs(c);
        final Runnable[] sync = new Runnable[1];
        choice(c, box, "预设", new String[] {"精简", "标准", "完整", "自定义"}, new String[] {"minimal", "normal", "full", "custom"}, () -> Hud.preset(p),
                v -> { p.edit().putString(Hud.PRESET, v).apply(); apply(p, box, v, "pill".equals(Hud.style(p))); sync[0].run(); });
        choice(c, box, "样式", new String[] {"胶囊", "表格", "经典"}, new String[] {"pill", "table", "classic"}, () -> Hud.style(p),
                v -> { p.edit().putString(Hud.STYLE, v).apply(); syncTag(c, p, box); });
        choice(c, box, "位置", new String[] {"顶部居中", "右上角", "左上角", "底部居中", "右下角", "左下角"},
                new String[] {"tc", "tr", "tl", "bc", "br", "bl"}, () -> Hud.corner(p),
                v -> p.edit().putString(Hud.CORNER, v).apply());
        choice(c, box, "大小", new String[] {"75%", "100%", "125%", "150%", "200%"}, new String[] {"75", "100", "125", "150", "200"}, () -> String.valueOf(p.getInt(Hud.SCALE, 100)),
                v -> p.edit().putInt(Hud.SCALE, Integer.parseInt(v)).apply());
        choice(c, box, "副屏显示统计时", new String[] {"隐藏主屏浮窗", "保持显示"}, new String[] {"hide", "show"}, () -> p.getBoolean(Hud.HIDE_FOR_STATS, true) ? "hide" : "show",
                v -> p.edit().putBoolean(Hud.HIDE_FOR_STATS, v.equals("hide")).apply());
        sync[0] = () -> {
            boolean custom = "custom".equals(Hud.preset(p));
            for (int i = 0; i < box.getChildCount(); i++) {
                View v = box.getChildAt(i);
                if (v instanceof CheckBox && !String.valueOf(((CheckBox) v).getText()).startsWith(MASTER)) v.setVisibility(custom ? View.VISIBLE : View.GONE);
            }
        };
        sync[0].run();
        syncTag(c, p, box);
    }

    private static void syncTag(Context c, SharedPreferences p, LinearLayout box) {
        for (int i = 0; i < box.getChildCount(); i++) {
            View v = box.getChildAt(i);
            if (v instanceof CheckBox && "版本标签".equals(String.valueOf(((CheckBox) v).getText()))) tagBox(p, (CheckBox) v, Hud.tagOn(c), "pill".equals(Hud.style(p)));
        }
    }

    private static void tagBox(SharedPreferences p, CheckBox b, boolean on, boolean pill) {
        if (b.isChecked() != on) b.setChecked(on);
        if (pill && !on) p.edit().remove("overlay_tag").commit();
    }

    private interface Pick { void on(String value); }
    private interface Cur { String get(); }

    private static void choice(Context c, LinearLayout box, String title, String[] names, String[] values, Cur cur, Pick pick) {
        float dp = c.getResources().getDisplayMetrics().density;
        LinearLayout row = new LinearLayout(c);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        TypedValue bg = new TypedValue();
        c.getTheme().resolveAttribute(android.R.attr.selectableItemBackground, bg, true);
        row.setBackgroundResource(bg.resourceId);
        row.setClickable(true);
        row.setFocusable(true);
        int pv = Math.round(10 * dp);
        row.setPadding(0, pv, 0, pv);
        int textColor = 0xFFFFFFFF;
        float textPx = 14 * dp;
        for (int i = 0; i < box.getChildCount(); i++) {
            View v = box.getChildAt(i);
            if (v instanceof CheckBox && String.valueOf(((CheckBox) v).getText()).startsWith(MASTER)) {
                textColor = ((CheckBox) v).getCurrentTextColor();
                textPx = ((CheckBox) v).getTextSize();
                break;
            }
        }
        row.setEnabled(true);
        TextView name = new TextView(c);
        name.setTextColor(textColor);
        name.setTextSize(TypedValue.COMPLEX_UNIT_PX, textPx);
        name.setSingleLine(true);
        name.setText(title);
        row.addView(name, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        TextView val = new TextView(c);
        val.setTextSize(TypedValue.COMPLEX_UNIT_PX, textPx);
        val.setSingleLine(true);
        val.setGravity(Gravity.END);
        row.addView(val, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        Runnable show = () -> {
            int i = Math.max(0, Arrays.asList(values).indexOf(cur.get()));
            val.setTextColor(0xFFFFD54F);
            val.setText(names[i] + " \u203A");
        };
        show.run();
        row.setOnClickListener(v -> new AlertDialog.Builder(c).setTitle(title)
                .setSingleChoiceItems(names, Math.max(0, Arrays.asList(values).indexOf(cur.get())), (d, w) -> { pick.on(values[w]); show.run(); d.dismiss(); })
                .setNegativeButton("取消", null).show());
        box.addView(row, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private static void apply(SharedPreferences p, LinearLayout box, String preset, boolean pill) {
        Set<String> on = items(preset);
        if (on == null) return;
        for (int i = 0; i < box.getChildCount(); i++) {
            View v = box.getChildAt(i);
            if (!(v instanceof CheckBox)) continue;
            CheckBox b = (CheckBox) v;
            String text = String.valueOf(b.getText());
            if (text.startsWith(MASTER)) { b.setChecked(true); continue; }
            for (String[] l : LABELS) if (l[1].equals(text)) {
                boolean want = on.contains(l[0]) && !(pill && "tag".equals(l[0]) && !"full".equals(preset));
                if ("tag".equals(l[0])) tagBox(p, b, want, pill); else b.setChecked(want);
            }
        }
    }
}
