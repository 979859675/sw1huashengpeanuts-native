package dev.peanuts.mods.totk;

import android.app.Activity;
import android.content.Context;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.ImageView;

import java.io.File;

import dev.nxnative.android.TotkModBridge;
import dev.peanuts.ingame.Look;

/**
 * 《塞尔达传说：王国之泪》游戏内悬浮球与实时模组菜单控制器。
 * 悬浮在游戏画面与触摸控件之间，低于暂停蒙层与左右快捷菜单（SidePanel / GameMenu）。
 */
public final class TotkModOverlay {

    public interface HostControl {
        void onPauseRequested(boolean pause);
        void onReleaseGameInput();
    }

    private static TotkModOverlay current;

    private final Activity act;
    private final FrameLayout root;
    private final String titleId;
    private final HostControl hostCtl;
    private final ImageView bubble;
    private final TotkModPanel panel;

    private boolean hostPausedByMod = false;
    private boolean panelOpen = false;
    private float bubbleX = -1f, bubbleY = -1f;

    private TotkModOverlay(Activity act, FrameLayout root, View insertBefore, String titleId, HostControl hostCtl) {
        this.act = act;
        this.root = root;
        this.titleId = titleId;
        this.hostCtl = hostCtl;

        this.panel = new TotkModPanel(act, titleId, new TotkModPanel.Host() {
            @Override public void onCollapseRequested() { collapsePanel(); }
            @Override public void onDisableRequested() { setEnabled(false); }
            @Override public void onTogglePauseRequested() { setHostPaused(!hostPausedByMod, true); }
            @Override public boolean isHostPaused() { return hostPausedByMod; }
        });
        this.panel.setVisibility(View.GONE);

        this.bubble = buildBubble();
        this.bubble.setVisibility(View.GONE);

        int idx = insertBefore != null ? root.indexOfChild(insertBefore) : -1;
        if (idx < 0) idx = root.getChildCount();

        int bSize = Look.dp(act, 48);
        FrameLayout.LayoutParams blp = new FrameLayout.LayoutParams(bSize, bSize, Gravity.TOP | Gravity.START);
        root.addView(this.bubble, idx, blp);
        root.addView(this.panel, idx + 1, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        root.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            if ((r - l) != (or - ol) || (b - t) != (ob - ot) || bubbleX < 0f) {
                placeBubbleFromPrefs();
            }
        });

        boolean on = TotkModPrefs.enabled(act, titleId);
        if (on) {
            if (TotkModPrefs.autoOpen(act)) {
                openPanel(true);
            } else {
                this.bubble.setVisibility(View.VISIBLE);
            }
        }
    }

    private ImageView buildBubble() {
        ImageView iv = new ImageView(act);
        int pad = Look.dp(act, 10);
        iv.setPadding(pad, pad, pad, pad);
        iv.setScaleType(ImageView.ScaleType.FIT_CENTER);

        GradientDrawable bg = new GradientDrawable();
        bg.setShape(GradientDrawable.OVAL);
        bg.setColor(0xE61B1D24);
        bg.setStroke(Look.dp(act, 1.5f), Look.YELLOW);
        iv.setBackground(bg);
        iv.setElevation(Look.dp(act, 6));
        iv.setContentDescription("展开王国之泪实时模组菜单");

        try {
            int iconId = act.getResources().getIdentifier("pi_mods", "drawable", act.getPackageName());
            if (iconId == 0) iconId = android.R.drawable.ic_menu_manage;
            Drawable icon = act.getDrawable(iconId);
            if (icon != null) {
                Drawable m = icon.mutate();
                m.setTint(Look.YELLOW);
                iv.setImageDrawable(m);
            }
        } catch (RuntimeException ignored) {}

        final int slop = ViewConfiguration.get(act).getScaledTouchSlop();
        final float[] drag = new float[4]; // downRawX, downRawY, startX, startY
        final boolean[] moved = {false};

        iv.setOnTouchListener((v, ev) -> {
            switch (ev.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    drag[0] = ev.getRawX();
                    drag[1] = ev.getRawY();
                    drag[2] = v.getX();
                    drag[3] = v.getY();
                    moved[0] = false;
                    return true;
                case MotionEvent.ACTION_MOVE: {
                    float dx = ev.getRawX() - drag[0];
                    float dy = ev.getRawY() - drag[1];
                    if (!moved[0] && (Math.abs(dx) > slop || Math.abs(dy) > slop)) {
                        moved[0] = true;
                    }
                    if (moved[0]) {
                        int rw = root.getWidth(), rh = root.getHeight();
                        int vw = v.getWidth(), vh = v.getHeight();
                        float nx = Math.max(Look.dp(act, 6), Math.min(rw - vw - Look.dp(act, 6), drag[2] + dx));
                        float ny = Math.max(Look.dp(act, 16), Math.min(rh - vh - Look.dp(act, 16), drag[3] + dy));
                        v.setX(nx);
                        v.setY(ny);
                        bubbleX = nx;
                        bubbleY = ny;
                    }
                    return true;
                }
                case MotionEvent.ACTION_UP:
                    if (!moved[0]) {
                        openPanel(false);
                    } else {
                        snapBubble(v);
                    }
                    return true;
                case MotionEvent.ACTION_CANCEL:
                    if (moved[0]) snapBubble(v);
                    return true;
                default:
                    return false;
            }
        });
        return iv;
    }

    private void snapBubble(View v) {
        int rw = root.getWidth(), rh = root.getHeight();
        int vw = v.getWidth(), vh = v.getHeight();
        if (rw <= 0 || rh <= 0) return;
        int margin = Look.dp(act, 10);
        boolean right = (v.getX() + vw * 0.5f) >= (rw * 0.5f);
        float targetX = right ? Math.max(margin, rw - vw - margin) : margin;
        float targetY = Math.max(Look.dp(act, 16), Math.min(rh - vh - Look.dp(act, 16), v.getY()));
        bubbleX = targetX;
        bubbleY = targetY;
        v.animate().x(targetX).y(targetY).setDuration(140).start();
        TotkModPrefs.bubbleRight(act, right);
        TotkModPrefs.bubbleYFrac(act, targetY / Math.max(1f, rh - vh));
    }

    private void placeBubbleFromPrefs() {
        int rw = root.getWidth(), rh = root.getHeight();
        if (rw <= 0 || rh <= 0) return;
        int vw = bubble.getWidth() > 0 ? bubble.getWidth() : Look.dp(act, 48);
        int vh = bubble.getHeight() > 0 ? bubble.getHeight() : Look.dp(act, 48);
        int margin = Look.dp(act, 10);
        boolean right = TotkModPrefs.bubbleRight(act);
        float frac = TotkModPrefs.bubbleYFrac(act);
        bubbleX = right ? Math.max(margin, rw - vw - margin) : margin;
        bubbleY = Math.max(Look.dp(act, 16), Math.min(rh - vh - Look.dp(act, 16), (rh - vh) * frac));
        bubble.setX(bubbleX);
        bubble.setY(bubbleY);
    }

    private void openPanel(boolean isAutoLaunch) {
        if (!TotkModPrefs.enabled(act, titleId)) return;
        panelOpen = true;
        bubble.setVisibility(View.GONE);
        panel.setVisibility(View.VISIBLE);
        if (hostCtl != null) hostCtl.onReleaseGameInput();
        // 自动弹出只在不影响早期着色器/标题加载时生效；手动点击或游戏就绪后遵循“打开时暂停”设置
        if (!isAutoLaunch && TotkModPrefs.pauseOnOpen(act) && TotkModBridge.state().ready) {
            setHostPaused(true, false);
        }
        panel.startPolling();
    }

    private void collapsePanel() {
        panelOpen = false;
        panel.stopPolling();
        panel.setVisibility(View.GONE);
        if (hostPausedByMod) setHostPaused(false, false);
        bubble.setVisibility(TotkModPrefs.enabled(act, titleId) ? View.VISIBLE : View.GONE);
    }

    private void setEnabled(boolean on) {
        TotkModPrefs.enabled(act, titleId, on);
        if (!on) {
            panelOpen = false;
            panel.stopPolling();
            panel.setVisibility(View.GONE);
            bubble.setVisibility(View.GONE);
            if (hostPausedByMod) setHostPaused(false, false);
        } else {
            if (!panelOpen) bubble.setVisibility(View.VISIBLE);
        }
    }

    private void setHostPaused(boolean pause, boolean manual) {
        if (pause && !manual && !TotkModBridge.state().ready) return;
        if (hostPausedByMod == pause) return;
        hostPausedByMod = pause;
        if (hostCtl != null) {
            if (pause) hostCtl.onReleaseGameInput();
            hostCtl.onPauseRequested(pause);
        }
        panel.updatePauseLabel();
    }

    private void cleanup() {
        if (hostPausedByMod) setHostPaused(false, false);
        panel.release();
        root.removeView(panel);
        root.removeView(bubble);
    }

    // ===================== Static Integration API =====================

    public static void attach(Activity act, FrameLayout root, View insertBefore, String titleId, HostControl ctl) {
        if (act == null || root == null || !TotkModPrefs.isTotk(titleId)) return;
        if (dev.peanuts.build.ShaderCapture.active(act)) return;
        detach(act);
        current = new TotkModOverlay(act, root, insertBefore, titleId, ctl);
    }

    public static void onHostStarted(Activity act, File configDir, String titleId) {
        if (!TotkModPrefs.isTotk(titleId)) return;
        String dir = configDir != null ? configDir.getPath() : (act != null && act.getExternalFilesDir(null) != null ? act.getExternalFilesDir(null).getPath() : "");
        TotkModBridge.setConfig(dir, TotkModPrefs.TOTK_143_BUILD);
        if (current != null && current.act == act && current.panelOpen) {
            current.panel.startPolling();
        }
    }

    public static void detach(Activity act) {
        if (current != null && (act == null || current.act == act)) {
            current.cleanup();
            current = null;
        }
    }

    public static boolean isAttached(Context c) {
        return current != null && (c == null || current.act == c);
    }

    public static boolean isOpen(Context c) {
        return isAttached(c) && current.panelOpen;
    }

    public static void toggle(Context c) {
        if (!isAttached(c)) return;
        if (current.panelOpen) {
            current.collapsePanel();
        } else {
            if (!TotkModPrefs.enabled(current.act, current.titleId)) {
                TotkModPrefs.enabled(current.act, current.titleId, true);
            }
            current.openPanel(false);
        }
    }

    public static void setEnabledLive(Context c, String titleId, boolean on) {
        TotkModPrefs.enabled(c, titleId, on);
        if (isAttached(c)) {
            current.setEnabled(on);
        }
    }

    public static boolean onBackPressed(Activity a) {
        if (current != null && current.act == a && current.panelOpen) {
            current.collapsePanel();
            return true;
        }
        return false;
    }
}
