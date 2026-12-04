package dev.peanuts.mods.totk;

import android.app.Activity;
import android.app.AlertDialog;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.text.Editable;
import android.text.TextUtils;
import android.text.TextWatcher;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

import dev.nxnative.android.TotkModBridge;
import dev.peanuts.ingame.Look;
import dev.peanuts.saveedit.totk.TotkCatalog;
import dev.peanuts.saveedit.totk.TotkIcons;
import dev.peanuts.saveedit.totk.TotkSave;

/**
 * 《塞尔达传说：王国之泪》1.4.3 游戏内实时模组面板（纯代码构建，无外部依赖）。
 * 请勿在本包字面量中使用中点（\u00b7）或长破折号，以符合 Peanuts 文案分隔符规范。
 */
public final class TotkModPanel extends FrameLayout {

    interface Host {
        void onCollapseRequested();
        void onDisableRequested();
        void onTogglePauseRequested();
        boolean isHostPaused();
    }

    private static final int BG_CARD = 0xEE181A1F;
    private static final int BG_ROW = 0xFF23262E;
    private static final int BG_CHIP = 0xFF2D313B;
    private static final int BG_ACTIVE = 0xFF4A3920;
    private static final int COL_GOLD = Look.YELLOW;
    private static final int COL_BORDER = 0xFF3E424E;
    private static final int COL_TEXT = 0xFFF1F3F5;
    private static final int COL_MUTED = 0xFFA5ABB6;
    private static final int COL_OK = 0xFF7CE38B;
    private static final int COL_WARN = 0xFFFFB86C;

    private static final String[] TAB_NAMES = {"基础", "武器", "背包", "料理", "时间重力", "世界设置"};
    private static final int TAB_BASE = 0, TAB_COMBAT = 1, TAB_POUCH = 2, TAB_BUFF = 3, TAB_TIME = 4, TAB_WORLD = 5;

    private static final class PerkDef {
        final int bit;
        final String name;
        final String hint;
        PerkDef(int bit, String name, String hint) { this.bit = bit; this.name = name; this.hint = hint; }
    }

    private static final PerkDef[] WEAPON_PERKS = {
            new PerkDef(53, "蓄力加速", "士兵武器"),
            new PerkDef(49, "蓄力省精力", "士兵双手剑"),
            new PerkDef(55, "残血爆发", "骑士武器"),
            new PerkDef(56, "突击强攻", "王族武器"),
            new PerkDef(46, "偷袭倍增", "戒心小刀"),
            new PerkDef(67, "临破高伤", "近卫武器"),
            new PerkDef(59, "余料倍攻", "格鲁德武器"),
            new PerkDef(60, "湿润倍攻", "卓拉武器"),
            new PerkDef(73, "左纳乌增伤", "左纳尼乌姆"),
            new PerkDef(48, "左纳乌省能", "左纳尼乌姆"),
            new PerkDef(74, "挥砍强风", "羽毛之枪"),
            new PerkDef(64, "爆裂物复用", "森民武器"),
            new PerkDef(47, "碎石强化", "碎岩巨剑"),
            new PerkDef(76, "超高耐久", "木棒系列")
    };

    private static final class BuffOpt {
        final String id, label;
        final int maxLv;
        BuffOpt(String id, String label, int maxLv) { this.id = id; this.label = label; this.maxLv = maxLv; }
    }

    private static final BuffOpt[] BUFF_OPTS = {
            new BuffOpt("AttackUp", "攻击力提升", 3),
            new BuffOpt("DefenseUp", "防御力提升", 3),
            new BuffOpt("AllSpeed", "移动速度提升", 3),
            new BuffOpt("QuietnessUp", "潜行静音", 3),
            new BuffOpt("MiasmaGuard", "瘴气防护", 3),
            new BuffOpt("NotSlippy", "雨天防滑", 3),
            new BuffOpt("SwimSpeedUp", "游泳加速", 3),
            new BuffOpt("ResistHot", "耐暑防护", 2),
            new BuffOpt("ResistCold", "耐寒防护", 2),
            new BuffOpt("ResistBurn", "防火焰", 2),
            new BuffOpt("ResistElectric", "防电击", 3),
            new BuffOpt("LightEmission", "自身发光", 3),
            new BuffOpt("LifeMaxUp", "极限黄心", 1),
            new BuffOpt("ExStaminaMaxUp", "额外黄精", 1),
            new BuffOpt("LifeRepair", "治愈瘴气", 1)
    };

    private static final String[][] POUCH_CATS = {
            {"Weapon", "weapons", "武器"},
            {"Bow", "bows", "弓箭"},
            {"Shield", "shields", "盾牌"},
            {"Armor", "armors", "防具"},
            {"Material", "materials", "材料"},
            {"Food", "food", "料理"},
            {"SpecialParts", "devices", "左纳乌"},
            {"Arrow", "arrows", "箭矢"},
            {"KeyItem", "key", "重要物"}
    };

    private final Activity act;
    private final Host host;
    private final String titleId;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final ExecutorService bg = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "totk-mod-ui");
        t.setDaemon(true);
        return t;
    });

    private final LinearLayout rootSheet;
    private final TextView statusLine;
    private final TextView hudStrip;
    private final Button pauseBtn;
    private final LinearLayout tabStrip;
    private final LinearLayout bodyBox;
    private final ScrollView scroll;

    private TotkModBridge.State curState = new TotkModBridge.State();
    private List<TotkModBridge.PouchEntry> curPouch = new ArrayList<>();
    private boolean[] curTowers = new boolean[15];

    private int curTab = TAB_BASE;
    private int pouchCatIdx = 0;
    private String selectedBuffId = "AttackUp";
    private int selectedBuffLv = 3;
    private int selectedBuffMin = 30;
    private boolean refreshing = false;
    private boolean polling = false;
    private String lastResultMsg = "";

    private final Runnable pollTask = new Runnable() {
        @Override public void run() {
            if (!polling || getVisibility() != View.VISIBLE) return;
            refreshAsync(false);
            ui.postDelayed(this, 1100);
        }
    };

    public TotkModPanel(Activity act, String titleId, Host host) {
        super(act);
        this.act = act;
        this.titleId = titleId;
        this.host = host;

        setClickable(true);
        setFocusable(true);
        setBackgroundColor(0x66000000);
        setOnClickListener(v -> host.onCollapseRequested());

        int maxW = Math.min(dp(560), (int) (act.getResources().getDisplayMetrics().widthPixels * 0.90f));
        int maxH = Math.min(dp(640), (int) (act.getResources().getDisplayMetrics().heightPixels * 0.88f));

        rootSheet = new LinearLayout(act);
        rootSheet.setOrientation(LinearLayout.VERTICAL);
        rootSheet.setClickable(true);
        GradientDrawable sheetBg = round(BG_CARD, dp(18), COL_BORDER, dp(1));
        rootSheet.setBackground(sheetBg);
        rootSheet.setPadding(dp(14), dp(12), dp(14), dp(12));

        LayoutParams lp = new LayoutParams(maxW, maxH, Gravity.CENTER);
        addView(rootSheet, lp);

        // ---- Header ----
        LinearLayout header = new LinearLayout(act);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);

        LinearLayout titleCol = new LinearLayout(act);
        titleCol.setOrientation(LinearLayout.VERTICAL);
        TextView title = label("王国之泪 1.4.3 实时模组菜单", 15, COL_GOLD, true);
        statusLine = label("正在初始化原生接口...", 11, COL_MUTED, false);
        statusLine.setMaxLines(1);
        statusLine.setEllipsize(TextUtils.TruncateAt.END);
        titleCol.addView(title);
        titleCol.addView(statusLine);
        header.addView(titleCol, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        pauseBtn = headerBtn(host.isHostPaused() ? "▶ 继续" : "⏸ 暂停", false, v -> {
            host.onTogglePauseRequested();
            updatePauseLabel();
        });
        header.addView(pauseBtn, marginLp(dp(6), 0, 0, 0));

        Button refreshBtn = headerBtn("↺", false, v -> refreshAsync(true));
        header.addView(refreshBtn, marginLp(dp(6), 0, 0, 0));

        Button collapseBtn = headerBtn("收起悬浮球", true, v -> host.onCollapseRequested());
        header.addView(collapseBtn, marginLp(dp(6), 0, 0, 0));

        rootSheet.addView(header, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        // ---- Live HUD strip ----
        hudStrip = new TextView(act);
        hudStrip.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        hudStrip.setTextColor(COL_TEXT);
        hudStrip.setBackground(round(BG_ROW, dp(10), 0, 0));
        hudStrip.setPadding(dp(10), dp(6), dp(10), dp(6));
        hudStrip.setText("♥ --   ⚡ --   🔋 --   ◆ --");
        LinearLayout.LayoutParams hlp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        hlp.topMargin = dp(8);
        rootSheet.addView(hudStrip, hlp);

        // ---- Tab strip ----
        HorizontalScrollView tabScroll = new HorizontalScrollView(act);
        tabScroll.setHorizontalScrollBarEnabled(false);
        tabStrip = new LinearLayout(act);
        tabStrip.setOrientation(LinearLayout.HORIZONTAL);
        tabScroll.addView(tabStrip);
        LinearLayout.LayoutParams tlp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        tlp.topMargin = dp(8);
        rootSheet.addView(tabScroll, tlp);

        // ---- Scrollable Body ----
        scroll = new ScrollView(act);
        scroll.setFillViewport(true);
        bodyBox = new LinearLayout(act);
        bodyBox.setOrientation(LinearLayout.VERTICAL);
        bodyBox.setPadding(0, dp(4), 0, dp(12));
        scroll.addView(bodyBox);
        LinearLayout.LayoutParams slp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f);
        slp.topMargin = dp(6);
        rootSheet.addView(scroll, slp);

        rebuildTabs();
        rebuildBody();
    }

    public void startPolling() {
        polling = true;
        updatePauseLabel();
        refreshAsync(true);
        ui.removeCallbacks(pollTask);
        ui.postDelayed(pollTask, 1100);
    }

    public void stopPolling() {
        polling = false;
        ui.removeCallbacks(pollTask);
    }

    public void release() {
        stopPolling();
        bg.shutdownNow();
    }

    public void updatePauseLabel() {
        boolean p = host.isHostPaused();
        pauseBtn.setText(p ? "▶ 继续" : "⏸ 暂停");
        pauseBtn.setBackground(round(p ? BG_ACTIVE : BG_CHIP, dp(10), p ? COL_GOLD : COL_BORDER, dp(1)));
        pauseBtn.setTextColor(p ? COL_GOLD : COL_TEXT);
    }

    private void refreshAsync(boolean includeList) {
        if (refreshing && !includeList) return;
        refreshing = true;
        final int tab = curTab;
        final int cat = pouchCatIdx;
        bg.execute(() -> {
            TotkModBridge.State st = TotkModBridge.state();
            List<TotkModBridge.PouchEntry> pouch = null;
            boolean[] towers = null;
            if (tab == TAB_POUCH) {
                pouch = TotkModBridge.listPouch(POUCH_CATS[cat][0]);
            } else if (tab == TAB_WORLD) {
                towers = TotkModBridge.listTowers();
            }
            List<TotkModBridge.PouchEntry> fPouch = pouch;
            boolean[] fTowers = towers;
            ui.post(() -> {
                refreshing = false;
                curState = st;
                if (fPouch != null) curPouch = fPouch;
                if (fTowers != null) curTowers = fTowers;
                renderHeaderStats();
                if (includeList || tab != TAB_POUCH) {
                    rebuildBody();
                }
            });
        });
    }

    private void runAction(String cmd, String arg1, String arg2, int i1, int i2, int i3, boolean reloadList) {
        bg.execute(() -> {
            TotkModBridge.ActionResult res = TotkModBridge.action(cmd, arg1, arg2, i1, i2, i3);
            TotkModBridge.State st = TotkModBridge.state();
            List<TotkModBridge.PouchEntry> pouch = (curTab == TAB_POUCH && reloadList) ? TotkModBridge.listPouch(POUCH_CATS[pouchCatIdx][0]) : null;
            boolean[] towers = (curTab == TAB_WORLD && reloadList) ? TotkModBridge.listTowers() : null;
            ui.post(() -> {
                curState = st;
                if (pouch != null) curPouch = pouch;
                if (towers != null) curTowers = towers;
                lastResultMsg = res.message;
                if (!res.message.isEmpty()) toast(res.message);
                renderHeaderStats();
                rebuildBody();
            });
        });
    }

    private void setFlagAndRefresh(String key, String value) {
        bg.execute(() -> {
            TotkModBridge.setFlag(key, value);
            TotkModBridge.State st = TotkModBridge.state();
            ui.post(() -> {
                curState = st;
                renderHeaderStats();
                rebuildBody();
            });
        });
    }

    private void renderHeaderStats() {
        TotkModBridge.State s = curState;
        String stateTxt;
        if (!s.ready) stateTxt = s.status.isEmpty() ? "等待游戏加载" : s.status;
        else if (s.inWorld) stateTxt = "已就绪 (游戏世界内)";
        else stateTxt = "已就绪 (菜单界面)";
        if (!s.version.isEmpty()) stateTxt = "v" + s.version + "  |  " + stateTxt;
        if (!lastResultMsg.isEmpty()) stateTxt = lastResultMsg + "  |  " + stateTxt;
        statusLine.setText(stateTxt);
        statusLine.setTextColor(s.inWorld ? COL_OK : (s.ready ? COL_GOLD : COL_WARN));

        String hp = s.hasHp ? (TotkModBridge.formatHearts(s.heartsLife) + "/" + TotkModBridge.formatHearts(s.heartsMax)
                + (s.heartsExtra > 0 ? " (+" + TotkModBridge.formatHearts(s.heartsExtra) + "黄)" : "")) : "--";
        String st = s.hasStamina ? String.format(Locale.ROOT, "%.0f%%", Math.max(0f, s.stamina) * 100f / Math.max(200f, s.maxStamina)) : "--";
        String bat = s.hasBattery ? String.format(Locale.ROOT, "%.0f/%.0f格", s.battery / 1000f, s.maxEnergy / 1000f) : "--";
        String rup = s.hasRupees ? String.format(Locale.ROOT, "%,d", s.rupees) : "--";
        hudStrip.setText("♥ " + hp + "   ⚡ " + st + "   🔋 " + bat + "   ◆ " + rup);
    }

    private void rebuildTabs() {
        tabStrip.removeAllViews();
        for (int i = 0; i < TAB_NAMES.length; i++) {
            int idx = i;
            boolean sel = i == curTab;
            TextView t = new TextView(act);
            t.setText(TAB_NAMES[i]);
            t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
            t.setTypeface(sel ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
            t.setTextColor(sel ? Look.ON_YELLOW : COL_TEXT);
            t.setBackground(round(sel ? COL_GOLD : BG_CHIP, dp(10), sel ? COL_GOLD : COL_BORDER, dp(1)));
            t.setPadding(dp(12), dp(7), dp(12), dp(7));
            t.setOnClickListener(v -> {
                if (curTab == idx) return;
                curTab = idx;
                rebuildTabs();
                refreshAsync(true);
            });
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            if (i > 0) lp.leftMargin = dp(6);
            tabStrip.addView(t, lp);
        }
    }

    private void rebuildBody() {
        bodyBox.removeAllViews();
        switch (curTab) {
            case TAB_BASE: buildBaseTab(); break;
            case TAB_COMBAT: buildCombatTab(); break;
            case TAB_POUCH: buildPouchTab(); break;
            case TAB_BUFF: buildBuffTab(); break;
            case TAB_TIME: buildTimeTab(); break;
            case TAB_WORLD: buildWorldTab(); break;
            default: break;
        }
    }

    // ===================== TAB 0: 基础 =====================
    private void buildBaseTab() {
        TotkModBridge.State s = curState;
        if (!s.ready) {
            bodyBox.addView(banner("等待进入《王国之泪》世界内存映射完成后，所有实时开关将自动激活。点击右上角 ↺ 可立即重扫。"));
        }

        addSwitchRow("remember_cheats", "记住常驻修改开关", "开启后将当前开关保存至本游戏目录，下次启动自动应用", s.fRemember);

        section("生命与心之容器");
        addSwitchRow("infinite_health", "无限生命", "实时保持当前红心为满（受致命攻击仍建议避免秒杀）", s.fInfHp);
        LinearLayout hpBtns = pillRow(bodyBox);
        hpBtns.addView(actionChip("回满红心", v -> runAction("refill_hearts", null, null, 0, 0, 0, false)));
        hpBtns.addView(actionChip("30颗心", v -> runAction("set_max_hearts", null, null, 30, 0, 0, false)));
        hpBtns.addView(actionChip("38颗心", v -> runAction("set_max_hearts", null, null, 38, 0, 0, false)));
        hpBtns.addView(actionChip("+10黄心", v -> runAction("set_yellow_hearts", null, null, 10, 0, 0, false)));
        hpBtns.addView(actionChip("清除黄心", v -> runAction("set_yellow_hearts", null, null, 0, 0, 0, false)));

        section("精力环");
        addSwitchRow("infinite_stamina", "无限精力", "奔跑、攀爬、滑翔、蓄力期间即时补满精力", s.fInfStam);
        addSwitchRow("hold_max_stamina", "锁定最高精力上限", "持续保持当前设定的最大精力圈数不被覆写", s.fHoldStam);
        LinearLayout stamBtns = pillRow(bodyBox);
        stamBtns.addView(actionChip("回满精力", v -> runAction("refill_stamina", null, null, 0, 0, 0, false)));
        stamBtns.addView(actionChip("1环 (1000)", v -> runAction("set_max_stamina", null, null, 1000, 0, 0, false)));
        stamBtns.addView(actionChip("2环 (2000)", v -> runAction("set_max_stamina", null, null, 2000, 0, 0, false)));
        stamBtns.addView(actionChip("3环满精力 (3000)", v -> runAction("set_max_stamina", null, null, 3000, 0, 0, false)));

        section("左纳乌能源电池");
        addSwitchRow("infinite_battery", "无限左纳乌电池", "驱动左纳乌装置期间保持能源永远满格", s.fInfBat);
        LinearLayout batBtns = pillRow(bodyBox);
        batBtns.addView(actionChip("立即充满", v -> runAction("refill_battery", null, null, 0, 0, 0, false)));
        batBtns.addView(actionChip("24格 (1组半)", v -> runAction("set_battery_cells", null, null, 24, 0, 0, false)));
        batBtns.addView(actionChip("48格 (满双层)", v -> runAction("set_battery_cells", null, null, 48, 0, 0, false)));

        section("卢比");
        addSwitchRow("lock_rupees", "锁定当前目标卢比 (" + s.fLockedRup + ")", "商店购买或消费后自动保持该金额", s.fLockRup);
        LinearLayout rupBtns = pillRow(bodyBox);
        rupBtns.addView(actionChip("+1,000", v -> runAction("add_rupees", null, null, 1000, 0, 0, false)));
        rupBtns.addView(actionChip("+50,000", v -> runAction("add_rupees", null, null, 50000, 0, 0, false)));
        rupBtns.addView(actionChip("设为 999,999", v -> {
            setFlagAndRefresh("locked_rupees", "999999");
            runAction("set_rupees", null, null, 999999, 0, 0, false);
        }));
    }

    // ===================== TAB 1: 武器 =====================
    private void buildCombatTab() {
        TotkModBridge.State s = curState;
        TotkCatalog cat = safeCatalog();

        // Held weapon live banner
        LinearLayout heldCard = card();
        String heldName = s.heldWeapon.isEmpty() ? "当前未手持近战武器" : (cat != null ? cat.nameOf(s.heldWeapon) + " (" + s.heldWeapon + ")" : s.heldWeapon);
        LinearLayout topRow = new LinearLayout(act);
        topRow.setOrientation(LinearLayout.HORIZONTAL);
        topRow.setGravity(Gravity.CENTER_VERTICAL);
        if (!s.heldWeapon.isEmpty() && cat != null) {
            ImageView iv = new ImageView(act);
            int sz = dp(36);
            topRow.addView(iv, new LinearLayout.LayoutParams(sz, sz));
            TotkIcons.loadInto(act, iv, "weapons/" + s.heldWeapon);
        }
        LinearLayout txtCol = new LinearLayout(act);
        txtCol.setOrientation(LinearLayout.VERTICAL);
        txtCol.addView(label("当前手持武器", 11, COL_MUTED, false));
        txtCol.addView(label(heldName, 13.5f, s.heldWeapon.isEmpty() ? COL_MUTED : COL_GOLD, true));
        LinearLayout.LayoutParams tlp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        tlp.leftMargin = s.heldWeapon.isEmpty() ? 0 : dp(10);
        topRow.addView(txtCol, tlp);
        heldCard.addView(topRow);
        bodyBox.addView(heldCard);

        section("耐久与究极手");
        addSwitchRow("unbreakable", "武器与装备永不损坏", "自动修复手持与背包中已加载的武器、弓、盾耐久及余料耐久", s.fUnbrk);
        addSwitchRow("uh_infinite", "究极手无限距离不脱落", "扩大抓取与保持范围至全视野，物品不易中途断开", s.fUhInf);
        LinearLayout gearBtns = pillRow(bodyBox);
        gearBtns.addView(actionChip("立即修满当前装备耐久", v -> runAction("repair_loaded_gear", null, null, 0, 0, 0, false)));
        gearBtns.addView(actionChip("清除所有武器附加特性", v -> {
            bg.execute(() -> {
                TotkModBridge.setFlag("perk_lo", "0");
                TotkModBridge.setFlag("perk_hi", "0");
                TotkModBridge.State ns = TotkModBridge.state();
                ui.post(() -> { curState = ns; toast("已还原手持武器原特性"); rebuildBody(); });
            });
        }));

        section("手持武器 14 项原生特性注入 (实时生效)");
        bodyBox.addView(note("为当前手持剑、双手剑、长枪实时叠加特定系列隐藏特性，取消勾选后自动恢复武器原本特性。"));
        for (int i = 0; i < WEAPON_PERKS.length; i += 2) {
            LinearLayout pair = new LinearLayout(act);
            pair.setOrientation(LinearLayout.HORIZONTAL);
            for (int j = 0; j < 2 && i + j < WEAPON_PERKS.length; j++) {
                PerkDef p = WEAPON_PERKS[i + j];
                boolean on = s.isPerkOn(p.bit);
                LinearLayout chip = new LinearLayout(act);
                chip.setOrientation(LinearLayout.VERTICAL);
                chip.setPadding(dp(10), dp(8), dp(10), dp(8));
                chip.setBackground(round(on ? BG_ACTIVE : BG_ROW, dp(10), on ? COL_GOLD : COL_BORDER, dp(1)));
                chip.addView(label((on ? "✓ " : "") + p.name, 12.5f, on ? COL_GOLD : COL_TEXT, true));
                chip.addView(label(p.hint, 10.5f, COL_MUTED, false));
                chip.setOnClickListener(v -> setFlagAndRefresh("perk_bit_set", p.bit + ":" + (on ? "0" : "1")));
                LinearLayout.LayoutParams clp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
                if (j == 0) clp.rightMargin = dp(4);
                else clp.leftMargin = dp(4);
                pair.addView(chip, clp);
            }
            LinearLayout.LayoutParams plp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            plp.topMargin = dp(6);
            bodyBox.addView(pair, plp);
        }
    }

    // ===================== TAB 2: 背包 =====================
    private void buildPouchTab() {
        TotkModBridge.State s = curState;
        TotkCatalog cat = safeCatalog();

        // Pickup multiplier bar
        addSwitchRow("item_mult_on", "拾取物品倍增 (" + s.fMult + "x)", "捡起材料、箭矢、左纳乌装置时自动按倍率增加（商店购买同样生效）", s.fMultOn);
        LinearLayout multRow = pillRow(bodyBox);
        for (int m : new int[]{2, 3, 5, 10}) {
            boolean sel = s.fMult == m;
            TextView pill = chipText(m + "x", sel);
            pill.setOnClickListener(v -> {
                bg.execute(() -> {
                    TotkModBridge.setFlag("item_mult", String.valueOf(m));
                    TotkModBridge.setFlag("item_mult_on", "1");
                    TotkModBridge.State ns = TotkModBridge.state();
                    ui.post(() -> { curState = ns; toast("拾取倍率已设为 " + m + "x"); rebuildBody(); });
                });
            });
            multRow.addView(pill, marginLp(dp(6), 0, 0, 0));
        }

        // Category pills
        HorizontalScrollView catScroll = new HorizontalScrollView(act);
        catScroll.setHorizontalScrollBarEnabled(false);
        LinearLayout catBar = new LinearLayout(act);
        catBar.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < POUCH_CATS.length; i++) {
            int idx = i;
            boolean sel = i == pouchCatIdx;
            TextView tv = chipText(POUCH_CATS[i][2], sel);
            tv.setOnClickListener(v -> {
                if (pouchCatIdx == idx) return;
                pouchCatIdx = idx;
                refreshAsync(true);
            });
            catBar.addView(tv, marginLp(i == 0 ? 0 : dp(6), 0, 0, 0));
        }
        catScroll.addView(catBar);
        LinearLayout.LayoutParams clp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        clp.topMargin = dp(8);
        bodyBox.addView(catScroll, clp);

        String pouchKey = POUCH_CATS[pouchCatIdx][0];
        String catKey = POUCH_CATS[pouchCatIdx][1];
        boolean isGear = "Weapon".equals(pouchKey) || "Bow".equals(pouchKey) || "Shield".equals(pouchKey);
        boolean isArmor = "Armor".equals(pouchKey);
        boolean isFood = "Food".equals(pouchKey);
        boolean isStack = !isGear && !isArmor && !isFood;

        // Top actions row for this pouch category
        LinearLayout topAct = pillRow(bodyBox);
        topAct.addView(actionChip("+ 添加" + POUCH_CATS[pouchCatIdx][2] + "到实时背包", v -> openAddItemDialog(pouchKey, catKey)));
        if (isGear) {
            int maxSlots = "Bow".equals(pouchKey) ? 14 : 20;
            topAct.addView(actionChip("扩充格数至 " + maxSlots, v -> runAction("set_pouch_slots", pouchKey, null, maxSlots, 0, 0, true)));
        }

        if (curPouch.isEmpty()) {
            bodyBox.addView(banner("当前分类暂无可读取条目。若刚进入游戏或正在加载中，请稍候点击右上角 ↺ 刷新。"));
            return;
        }

        for (TotkModBridge.PouchEntry e : curPouch) {
            LinearLayout row = card();
            LinearLayout top = new LinearLayout(act);
            top.setOrientation(LinearLayout.HORIZONTAL);
            top.setGravity(Gravity.CENTER_VERTICAL);

            ImageView iv = new ImageView(act);
            int sz = dp(38);
            top.addView(iv, new LinearLayout.LayoutParams(sz, sz));
            String iconKey = cat != null ? cat.iconKey(catKey, e.id, 0, e.extraB, 0) : catKey + "/" + e.id;
            TotkIcons.loadInto(act, iv, iconKey);

            LinearLayout info = new LinearLayout(act);
            info.setOrientation(LinearLayout.VERTICAL);
            String title = cat != null ? cat.nameOf(e.id) : e.id;
            info.addView(label(title, 13.5f, COL_TEXT, true));
            String sub;
            if (isGear) {
                sub = "格 " + (e.slot + 1) + "   耐久 " + e.value + (e.extraC > 0 ? " (+" + e.extraC + "余料)" : "") + (e.extraB > 0 ? "   词条+" + e.extraB : "");
            } else if (isArmor) {
                sub = "格 " + (e.slot + 1) + "   " + e.id;
            } else if (isFood) {
                sub = "格 " + (e.slot + 1) + "   数量 " + e.value + (e.extraC > 0 ? "   Lv." + e.extraC : "");
            } else {
                sub = "格 " + (e.slot + 1) + "   数量 x" + e.value;
            }
            info.addView(label(sub, 11, COL_MUTED, false));
            LinearLayout.LayoutParams ilp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            ilp.leftMargin = dp(10);
            top.addView(info, ilp);
            row.addView(top);

            LinearLayout btns = pillRow(row);
            if (isGear) {
                int defDur = cat != null ? Math.max(20, cat.defaultDurabilityOf(catKey, e.id)) : 50;
                btns.addView(smallBtn("满耐久 (" + defDur + ")", v -> runAction("repair_pouch_slot", pouchKey, null, e.slot, defDur, 0, true)));
                btns.addView(smallBtn("高耐久 (999)", v -> runAction("set_pouch_life", pouchKey, null, e.slot, 999, 0, true)));
                btns.addView(smallBtn("改词条", v -> openGearBonusDialog(pouchKey, catKey, e.slot, title)));
            } else if (isFood) {
                btns.addView(smallBtn("+1", v -> runAction("set_stack_qty", pouchKey, null, e.slot, Math.min(999, e.value + 1), 0, true)));
                btns.addView(smallBtn("+10", v -> runAction("set_stack_qty", pouchKey, null, e.slot, Math.min(999, e.value + 10), 0, true)));
            } else if (isStack) {
                btns.addView(smallBtn("+10", v -> runAction("set_stack_qty", pouchKey, null, e.slot, Math.min(999, e.value + 10), 0, true)));
                btns.addView(smallBtn("+99", v -> runAction("set_stack_qty", pouchKey, null, e.slot, Math.min(999, e.value + 99), 0, true)));
                btns.addView(smallBtn("999", v -> runAction("set_stack_qty", pouchKey, null, e.slot, 999, 0, true)));
                if ("Material".equals(pouchKey) || "SpecialParts".equals(pouchKey)) {
                    btns.addView(smallBtn("移除", v -> runAction("remove_pouch_item", pouchKey, e.id, 0, 0, 0, true)));
                }
            }
            if (btns.getChildCount() == 0) row.removeViewAt(row.getChildCount() - 1);
            bodyBox.addView(row);
        }
    }

    // ===================== TAB 3: 料理 =====================
    private void buildBuffTab() {
        TotkModBridge.State s = curState;
        LinearLayout cur = card();
        String curName = "None".equals(s.buffName) || s.buffName.isEmpty() ? "当前无生效料理效果" : (buffLabel(s.buffName) + " Lv." + s.buffLevel + " (剩余 " + Math.round(s.buffFrames / 30f) + " 秒)");
        cur.addView(label("实时料理状态", 11, COL_MUTED, false));
        cur.addView(label(s.hasBuff ? curName : "等待进入游戏世界读取 CookBuff...", 13.5f, s.hasBuff ? COL_GOLD : COL_MUTED, true));
        bodyBox.addView(cur);

        addSwitchRow("buff_hold", "持续锁定制定的料理增益", "实时保持所选效果与剩余时间，不会随时间消逝", s.fBuffHold);

        section("选择料理增益类型");
        for (int i = 0; i < BUFF_OPTS.length; i += 3) {
            LinearLayout row = new LinearLayout(act);
            row.setOrientation(LinearLayout.HORIZONTAL);
            for (int j = 0; j < 3 && i + j < BUFF_OPTS.length; j++) {
                BuffOpt o = BUFF_OPTS[i + j];
                boolean sel = o.id.equals(selectedBuffId);
                TextView pill = chipText(o.label, sel);
                pill.setGravity(Gravity.CENTER);
                pill.setOnClickListener(v -> {
                    selectedBuffId = o.id;
                    if (selectedBuffLv > o.maxLv) selectedBuffLv = o.maxLv;
                    rebuildBody();
                });
                LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
                if (j > 0) lp.leftMargin = dp(6);
                row.addView(pill, lp);
            }
            LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            rlp.topMargin = dp(6);
            bodyBox.addView(row, rlp);
        }

        section("等级与持续时间");
        LinearLayout lvRow = pillRow(bodyBox);
        for (int lv = 1; lv <= 3; lv++) {
            int fLv = lv;
            TextView p = chipText("Lv." + lv, selectedBuffLv == lv);
            p.setOnClickListener(v -> { selectedBuffLv = fLv; rebuildBody(); });
            lvRow.addView(p, marginLp(lv == 1 ? 0 : dp(6), 0, 0, 0));
        }
        for (int m : new int[]{5, 15, 30}) {
            TextView p = chipText(m + " 分钟", selectedBuffMin == m);
            p.setOnClickListener(v -> { selectedBuffMin = m; rebuildBody(); });
            lvRow.addView(p, marginLp(dp(6), 0, 0, 0));
        }

        LinearLayout acts = pillRow(bodyBox);
        acts.addView(actionChip("立即施加增益", v -> {
            int frames = selectedBuffMin * 60 * 30;
            bg.execute(() -> {
                TotkModBridge.setFlag("buff_type", selectedBuffId);
                TotkModBridge.setFlag("buff_level", String.valueOf(selectedBuffLv));
                TotkModBridge.setFlag("buff_frames", String.valueOf(frames));
                TotkModBridge.ActionResult res = TotkModBridge.action("apply_buff", selectedBuffId, null, selectedBuffLv, frames, 0);
                TotkModBridge.State ns = TotkModBridge.state();
                ui.post(() -> { curState = ns; toast(res.message); renderHeaderStats(); rebuildBody(); });
            });
        }));
        acts.addView(actionChip("制作料理加入背包", v -> {
            String meta = selectedBuffId + "|" + selectedBuffLv + "|" + (selectedBuffMin * 60) + "|1";
            runAction("create_meal", "Item_Cook_A_01", meta, 40, 0, 0, false);
        }));
        acts.addView(actionChip("清除当前 Buff", v -> runAction("clear_buff", null, null, 0, 0, 0, false)));
    }

    // ===================== TAB 4: 时间重力 =====================
    private void buildTimeTab() {
        TotkModBridge.State s = curState;
        section("世界时间流速");
        addSwitchRow("time_on", "自定义世界时间流速 (" + String.format(Locale.ROOT, "%.2fx", s.fTimeScale) + ")",
                "控制物理与敌人的运行速度，支持极慢子弹时间或加速跑图", s.fTimeOn);
        LinearLayout tsRow = pillRow(bodyBox);
        float[] tVals = {0.02f, 0.25f, 0.50f, 1.00f, 1.50f, 2.00f, 3.00f};
        String[] tNames = {"冻结", "0.25x", "0.5x", "正常 1x", "1.5x", "2.0x", "3.0x"};
        for (int i = 0; i < tVals.length; i++) {
            float val = tVals[i];
            boolean sel = s.fTimeOn && Math.abs(s.fTimeScale - val) < 0.02f;
            TextView p = chipText(tNames[i], sel);
            p.setOnClickListener(v -> {
                boolean turnOn = Math.abs(val - 1.0f) > 0.01f;
                bg.execute(() -> {
                    TotkModBridge.setFlag("time_scale", String.format(Locale.ROOT, "%.3f", val));
                    TotkModBridge.setFlag("time_on", turnOn ? "1" : "0");
                    TotkModBridge.State ns = TotkModBridge.state();
                    ui.post(() -> { curState = ns; renderHeaderStats(); rebuildBody(); });
                });
            });
            tsRow.addView(p, marginLp(i == 0 ? 0 : dp(6), 0, 0, 0));
        }

        section("重力控制 (LowGravityMgr 接管)");
        addSwitchRow("gravity_on", "自定义物理重力 (" + String.format(Locale.ROOT, "%.2fx", s.fGravScale) + ")",
                "开启后接管游戏重力管理器，可实现月球低重力大跳、零重力或超重", s.fGravOn);
        LinearLayout grRow = pillRow(bodyBox);
        float[] gVals = {0.0f, 0.15f, 0.25f, 0.50f, 1.00f, 2.00f};
        String[] gNames = {"零重力", "极轻 0.15x", "月球 0.25x", "轻盈 0.5x", "正常 1x", "超重 2x"};
        for (int i = 0; i < gVals.length; i++) {
            float val = gVals[i];
            boolean sel = s.fGravOn && Math.abs(s.fGravScale - val) < 0.02f;
            TextView p = chipText(gNames[i], sel);
            p.setOnClickListener(v -> {
                boolean turnOn = Math.abs(val - 1.0f) > 0.01f;
                bg.execute(() -> {
                    TotkModBridge.setFlag("gravity_scale", String.format(Locale.ROOT, "%.3f", val));
                    TotkModBridge.setFlag("gravity_on", turnOn ? "1" : "0");
                    TotkModBridge.State ns = TotkModBridge.state();
                    ui.post(() -> { curState = ns; renderHeaderStats(); rebuildBody(); });
                });
            });
            grRow.addView(p, marginLp(i == 0 ? 0 : dp(6), 0, 0, 0));
        }
    }

    // ===================== TAB 5: 世界设置 =====================
    private void buildWorldTab() {
        TotkModBridge.State s = curState;

        section("地图探索一键解锁 (即时写入游戏内存)");
        LinearLayout mapBtns = pillRow(bodyBox);
        mapBtns.addView(actionChip("解锁全部 15 座鸟望台", v -> runAction("unlock_all_towers", null, null, 0, 0, 0, true)));
        mapBtns.addView(actionChip("标记全部 152 座神庙", v -> runAction("mark_all_shrines", null, null, 0, 0, 0, true)));
        mapBtns.addView(actionChip("解锁全部 120 个破魔根", v -> runAction("unlock_all_lightroots", null, null, 0, 0, 0, true)));

        section("鸟望台解锁明细 (" + s.towersOn + " / 15)");
        for (int i = 0; i < 15; i += 3) {
            LinearLayout row = new LinearLayout(act);
            row.setOrientation(LinearLayout.HORIZONTAL);
            for (int j = 0; j < 3 && i + j < 15; j++) {
                int idx = i + j;
                boolean on = curTowers[idx];
                String name = idx < TotkSave.TOWER_NAMES_ZH.length ? TotkSave.TOWER_NAMES_ZH[idx] : ("鸟望台 " + (idx + 1));
                TextView p = chipText((on ? "✓ " : "") + name.replace("鸟望台", ""), on);
                p.setGravity(Gravity.CENTER);
                p.setOnClickListener(v -> runAction("set_tower", null, null, idx + 1, on ? 0 : 1, 0, true));
                LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
                if (j > 0) lp.leftMargin = dp(6);
                row.addView(p, lp);
            }
            LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            rlp.topMargin = dp(6);
            bodyBox.addView(row, rlp);
        }

        section("悬浮菜单与状态管理");
        LinearLayout autoRow = card();
        Switch swAuto = makeSwitch("启动《王国之泪》时自动弹出菜单", TotkModPrefs.autoOpen(act));
        swAuto.setOnCheckedChangeListener((b, on) -> TotkModPrefs.autoOpen(act, on));
        autoRow.addView(swAuto);

        Switch swPause = makeSwitch("打开实时菜单时暂停游戏画面", TotkModPrefs.pauseOnOpen(act));
        swPause.setOnCheckedChangeListener((b, on) -> TotkModPrefs.pauseOnOpen(act, on));
        autoRow.addView(swPause);
        bodyBox.addView(autoRow);

        LinearLayout dangerBtns = pillRow(bodyBox);
        dangerBtns.addView(actionChip("一键关闭全部常驻作弊", v -> runAction("turn_off_all", null, null, 0, 0, 0, false)));
        dangerBtns.addView(actionChip("重置菜单内存扫描", v -> runAction("warm_scan", null, null, 0, 0, 0, false)));
        dangerBtns.addView(actionChip("隐藏悬浮球与模组菜单", v -> host.onDisableRequested()));

        if (!s.diag.isEmpty()) {
            bodyBox.addView(note("诊断：" + s.diag));
        }
    }

    // ===================== Modals: Add Item & Gear Bonus =====================
    private void openAddItemDialog(String pouchKey, String catKey) {
        TotkCatalog cat = safeCatalog();
        if (cat == null) { toast("物品目录未就绪"); return; }
        List<String> allIds = cat.availableIds(catKey);
        if (allIds.isEmpty()) { toast("此分类暂无可添加物品"); return; }

        LinearLayout box = new LinearLayout(act);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(16), dp(12), dp(16), dp(8));

        EditText search = new EditText(act);
        search.setHint("搜索中文 / 英文 / ID 关键字");
        search.setTextColor(COL_TEXT);
        search.setHintTextColor(COL_MUTED);
        search.setSingleLine(true);
        box.addView(search);

        final int[] qty = { ("Weapon".equals(pouchKey) || "Bow".equals(pouchKey) || "Shield".equals(pouchKey) || "Armor".equals(pouchKey)) ? 1 : 99 };
        if (!"Weapon".equals(pouchKey) && !"Bow".equals(pouchKey) && !"Shield".equals(pouchKey) && !"Armor".equals(pouchKey)) {
            LinearLayout qRow = pillRow(box);
            int[] qs = {1, 10, 50, 99, 500};
            TextView[] qViews = new TextView[qs.length];
            for (int i = 0; i < qs.length; i++) {
                int qv = qs[i];
                TextView tv = chipText("x" + qv, qv == qty[0]);
                qViews[i] = tv;
                tv.setOnClickListener(v -> {
                    qty[0] = qv;
                    for (int k = 0; k < qs.length; k++) styleChip(qViews[k], qs[k] == qv);
                });
                qRow.addView(tv, marginLp(i == 0 ? 0 : dp(6), 0, 0, 0));
            }
        }

        ScrollView listScroll = new ScrollView(act);
        LinearLayout listBox = new LinearLayout(act);
        listBox.setOrientation(LinearLayout.VERTICAL);
        listScroll.addView(listBox);
        LinearLayout.LayoutParams slp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(320));
        slp.topMargin = dp(8);
        box.addView(listScroll, slp);

        AlertDialog dlg = new AlertDialog.Builder(act, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                .setTitle("添加" + POUCH_CATS[pouchCatIdx][2] + "到实时背包")
                .setView(box)
                .setNegativeButton("取消", null)
                .create();

        Runnable populate = () -> {
            listBox.removeAllViews();
            String q = search.getText().toString().trim().toLowerCase(Locale.ROOT);
            int shown = 0;
            for (String id : allIds) {
                String zh = cat.nameOf(id);
                String en = cat.enNames.getOrDefault(id, "");
                if (!q.isEmpty() && !zh.toLowerCase(Locale.ROOT).contains(q) && !en.toLowerCase(Locale.ROOT).contains(q) && !id.toLowerCase(Locale.ROOT).contains(q)) continue;
                LinearLayout itemRow = new LinearLayout(act);
                itemRow.setOrientation(LinearLayout.HORIZONTAL);
                itemRow.setGravity(Gravity.CENTER_VERTICAL);
                itemRow.setPadding(dp(8), dp(6), dp(8), dp(6));
                itemRow.setBackground(round(BG_ROW, dp(8), 0, 0));

                ImageView iv = new ImageView(act);
                int sz = dp(32);
                itemRow.addView(iv, new LinearLayout.LayoutParams(sz, sz));
                TotkIcons.loadInto(act, iv, cat.iconKey(catKey, id, 0, 0, 0));

                LinearLayout col = new LinearLayout(act);
                col.setOrientation(LinearLayout.VERTICAL);
                col.addView(label(zh, 13, COL_TEXT, true));
                col.addView(label(id, 10.5f, COL_MUTED, false));
                LinearLayout.LayoutParams ilp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
                ilp.leftMargin = dp(8);
                itemRow.addView(col, ilp);

                itemRow.setOnClickListener(v -> {
                    dlg.dismiss();
                    if ("Weapon".equals(pouchKey) || "Bow".equals(pouchKey) || "Shield".equals(pouchKey) || "Armor".equals(pouchKey)) {
                        int dur = cat.defaultDurabilityOf(catKey, id);
                        runAction("add_gear", pouchKey, id, dur, 0, 0, true);
                    } else if ("Food".equals(pouchKey)) {
                        String meta = selectedBuffId + "|" + selectedBuffLv + "|" + (selectedBuffMin * 60) + "|" + Math.min(99, qty[0]);
                        runAction("create_meal", id, meta, 40, 0, 0, true);
                    } else {
                        runAction("add_stack_item", pouchKey, id, qty[0], 0, 0, true);
                    }
                });
                LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
                rlp.topMargin = dp(4);
                listBox.addView(itemRow, rlp);
                if (++shown >= 80) break;
            }
            if (shown == 0) listBox.addView(note("无匹配物品"));
        };
        populate.run();
        search.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override public void afterTextChanged(Editable s) { populate.run(); }
        });
        dlg.show();
    }

    private void openGearBonusDialog(String pouchKey, String catKey, int slot, String title) {
        TotkCatalog cat = safeCatalog();
        List<TotkCatalog.Option> opts = cat != null ? cat.modifiersFor(catKey) : null;
        if (opts == null || opts.isEmpty()) {
            toast("此分类暂无可用词条");
            return;
        }
        String[] labels = new String[opts.size() + 1];
        String[] enums = new String[opts.size() + 1];
        labels[0] = "无词条";
        enums[0] = "None";
        for (int i = 0; i < opts.size(); i++) {
            labels[i + 1] = opts.get(i).label;
            enums[i + 1] = opts.get(i).enumName;
        }
        new AlertDialog.Builder(act, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                .setTitle("设置词条: " + title)
                .setItems(labels, (d, which) -> {
                    int bonusVal = "None".equals(enums[which]) ? 0 : 10;
                    runAction("set_pouch_bonus", pouchKey, enums[which], slot, bonusVal, 0, true);
                })
                .setNegativeButton("取消", null)
                .show();
    }

    // ===================== UI Helpers =====================
    private TotkCatalog safeCatalog() {
        try { return TotkIcons.catalog(act); }
        catch (RuntimeException e) { return null; }
    }

    private static String buffLabel(String id) {
        for (BuffOpt o : BUFF_OPTS) if (o.id.equals(id)) return o.label;
        return id;
    }

    private void section(String title) {
        TextView t = label(title, 12.5f, COL_GOLD, true);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(12);
        lp.bottomMargin = dp(4);
        bodyBox.addView(t, lp);
    }

    private View banner(String msg) {
        TextView t = new TextView(act);
        t.setText(msg);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        t.setTextColor(COL_WARN);
        t.setBackground(round(0xFF2B241A, dp(10), 0xFF6B5326, dp(1)));
        t.setPadding(dp(10), dp(8), dp(10), dp(8));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(6);
        t.setLayoutParams(lp);
        return t;
    }

    private TextView note(String msg) {
        TextView t = label(msg, 11, COL_MUTED, false);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(4);
        t.setLayoutParams(lp);
        return t;
    }

    private LinearLayout card() {
        LinearLayout c = new LinearLayout(act);
        c.setOrientation(LinearLayout.VERTICAL);
        c.setBackground(round(BG_ROW, dp(12), COL_BORDER, dp(1)));
        c.setPadding(dp(10), dp(9), dp(10), dp(9));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(6);
        c.setLayoutParams(lp);
        return c;
    }

    private void addSwitchRow(String flagKey, String title, String sub, boolean checked) {
        LinearLayout c = card();
        Switch sw = makeSwitch(title, checked);
        sw.setOnCheckedChangeListener((b, on) -> setFlagAndRefresh(flagKey, on ? "1" : "0"));
        c.addView(sw);
        if (sub != null && !sub.isEmpty()) {
            TextView s = label(sub, 11, COL_MUTED, false);
            s.setPadding(0, dp(2), 0, 0);
            c.addView(s);
        }
        bodyBox.addView(c);
    }

    private Switch makeSwitch(String text, boolean checked) {
        Switch sw = new Switch(act);
        sw.setText(text);
        sw.setTextColor(COL_TEXT);
        sw.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f);
        sw.setChecked(checked);
        return sw;
    }

    private LinearLayout pillRow(LinearLayout parent) {
        HorizontalScrollView hsv = new HorizontalScrollView(act);
        hsv.setHorizontalScrollBarEnabled(false);
        LinearLayout r = new LinearLayout(act);
        r.setOrientation(LinearLayout.HORIZONTAL);
        r.setGravity(Gravity.CENTER_VERTICAL);
        hsv.addView(r);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(6);
        parent.addView(hsv, lp);
        return r;
    }

    private TextView actionChip(String txt, OnClickListener onClick) {
        TextView t = chipText(txt, false);
        t.setTextColor(COL_GOLD);
        t.setBackground(round(BG_CHIP, dp(10), COL_GOLD, dp(1)));
        t.setOnClickListener(onClick);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.rightMargin = dp(6);
        t.setLayoutParams(lp);
        return t;
    }

    private TextView smallBtn(String txt, OnClickListener onClick) {
        TextView t = new TextView(act);
        t.setText(txt);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
        t.setTextColor(COL_TEXT);
        t.setBackground(round(BG_CHIP, dp(8), COL_BORDER, dp(1)));
        t.setPadding(dp(9), dp(5), dp(9), dp(5));
        t.setOnClickListener(onClick);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.rightMargin = dp(6);
        t.setLayoutParams(lp);
        return t;
    }

    private TextView chipText(String txt, boolean sel) {
        TextView t = new TextView(act);
        t.setText(txt);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        t.setPadding(dp(10), dp(6), dp(10), dp(6));
        styleChip(t, sel);
        return t;
    }

    private void styleChip(TextView t, boolean sel) {
        t.setTypeface(sel ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        t.setTextColor(sel ? Look.ON_YELLOW : COL_TEXT);
        t.setBackground(round(sel ? COL_GOLD : BG_CHIP, dp(9), sel ? COL_GOLD : COL_BORDER, dp(1)));
    }

    private Button headerBtn(String text, boolean gold, OnClickListener l) {
        Button b = new Button(act);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
        b.setMinHeight(0);
        b.setMinimumHeight(0);
        b.setMinWidth(0);
        b.setMinimumWidth(0);
        b.setPadding(dp(10), dp(5), dp(10), dp(5));
        b.setTextColor(gold ? Look.ON_YELLOW : COL_TEXT);
        b.setBackground(round(gold ? COL_GOLD : BG_CHIP, dp(10), gold ? COL_GOLD : COL_BORDER, dp(1)));
        b.setOnClickListener(l);
        return b;
    }

    private TextView label(String text, float sp, int color, boolean bold) {
        TextView t = new TextView(act);
        t.setText(text);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        t.setTextColor(color);
        t.setTypeface(bold ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        return t;
    }

    private LinearLayout.LayoutParams marginLp(int l, int t, int r, int b) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.setMargins(l, t, r, b);
        return lp;
    }

    private GradientDrawable round(int fill, float radiusPx, int stroke, int strokePx) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fill);
        d.setCornerRadius(radiusPx);
        if (strokePx > 0) d.setStroke(strokePx, stroke);
        return d;
    }

    private int dp(float v) {
        return Math.round(v * act.getResources().getDisplayMetrics().density);
    }

    private void toast(String msg) {
        Toast.makeText(act, msg, Toast.LENGTH_SHORT).show();
    }
}
