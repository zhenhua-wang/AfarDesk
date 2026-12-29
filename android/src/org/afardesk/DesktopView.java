// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import android.content.pm.ActivityInfo;
import android.content.res.Configuration;
import android.graphics.*;
import android.view.*;
import android.widget.*;
import static android.view.ViewGroup.LayoutParams.*;
import static android.graphics.Color.WHITE;

/** Fullscreen uses the entire window. Controls never overlap a remote click target. */
final class DesktopView extends FrameLayout {
    private static final int BAR = 0xff111826;
    private static final int LABEL = 0xffd8e2f4;
    private final Ui ui;
    private final RemoteScreen screen;
    private final LinearLayout stage, header, toolbar;
    private final TextView fit, rotate, hint, status;
    private final Runnable fade = this::hideHint;
    private int currentRoute = -1;
    private final Rect safe = new Rect();
    private final boolean control;
    private final Connection link;
    private RemoteKeyboard keyboard;
    private int imeBottom;
    private boolean full = true;

    DesktopView(Ui ui, String name, Connection link, boolean paired, int route) {
        super(ui.app);
        this.ui = ui;
        this.link = link;
        control = link != null;
        setKeepScreenOn(true);
        setBackgroundColor(Color.BLACK);
        stage = ui.column();
        addView(stage);
        header = ui.row();
        header.setBackgroundColor(BAR);
        header.setPadding(ui.dp(16), ui.dp(8), ui.dp(12), ui.dp(8));
        ImageView monitor = ui.icon(R.drawable.ic_monitor, 0xffaac2ff, 9);
        monitor.setBackground(ui.round(0xff24365d, 13));
        header.addView(monitor, ui.dp(40), ui.dp(40));
        ui.gap(header, 12);
        LinearLayout title = ui.column();
        title.addView(ui.title(name, 16, WHITE));
        ui.gap(title, 3);
        status = ui.text("", 12, 0xffa9bbd3, false);
        status.setAccessibilityLiveRegion(ACCESSIBILITY_LIVE_REGION_POLITE);
        title.addView(status);
        header.addView(title, Ui.grow());
        TextView end = ui.button("断开", 0xffffb4b5, 0xff40252f, v -> disconnect());
        end.setTextSize(14);
        end.setMinHeight(ui.dp(46));
        ui.withIcon(end, R.drawable.ic_power, 17, 6, false);
        header.addView(end);
        stage.addView(header);

        screen = new RemoteScreen(ui.app, link, this::updateScale);
        screen.setOnClickListener(v -> toggle());
        stage.addView(screen, new LinearLayout.LayoutParams(MATCH_PARENT, 0, 1));
        toolbar = ui.row();
        toolbar.setBackgroundColor(BAR);
        toolbar.setPadding(ui.dp(6), ui.dp(2), ui.dp(6), ui.dp(2));
        fit = tool("铺满", R.drawable.ic_fill, v -> screen.toggleFit());
        rotate = tool("横屏", R.drawable.ic_rotate, v -> rotate());
        if (control) tool("键盘", R.drawable.ic_keyboard, v -> openKeyboard());
        tool("手势", R.drawable.ic_gesture, v -> gestures());
        tool("全屏", R.drawable.ic_fullscreen, v -> toggle());
        stage.addView(toolbar);

        hint = ui.button("", WHITE, 0xe6222c41, v -> toggle());
        hint.setTextSize(13);
        hint.setMinHeight(ui.dp(46));
        hint.setSingleLine(false);
        hint.setMaxLines(2);
        ui.withIcon(hint, R.drawable.ic_shrink, 18, 8, false);
        addView(hint, new LayoutParams(WRAP_CONTENT, WRAP_CONTENT, Gravity.CENTER_HORIZONTAL | Gravity.TOP));
        header.setVisibility(GONE);
        toolbar.setVisibility(GONE);
        route(route);
        hint.setText((paired ? "已保存电脑 · " : "") + routeName(route) + "  ·  双指轻点显示工具栏");
    }

    private static String routeName(int route) {
        if (route == Connection.DIRECT) return "P2P 直连";
        if (route == Connection.RELAY) return "中继连接";
        return "正在确认路径";
    }

    void route(int route) {
        if (currentRoute == route || route == Connection.NO_DIRECT) return;
        currentRoute = route;
        String name = routeName(route);
        status.setText(name + (control ? " · 可控制" : " · 仅查看"));
        status.setTextColor(route == Connection.DIRECT ? 0xff85edc8 :
                route == Connection.RELAY ? 0xffffd28a : 0xffa9bbd3);
        status.setContentDescription(status.getText() + "，端到端加密");
        ui.withIcon(status, R.drawable.ic_lock, 13, 4, false);
        if (full) {
            removeCallbacks(fade);
            hint.animate().cancel();
            hint.setText(name + "  ·  端到端加密");
            hint.setAlpha(1);
            hint.setVisibility(VISIBLE);
            postDelayed(fade, 3500);
        }
    }

    private void hideHint() {
        if (hint.getVisibility() == VISIBLE)
            hint.animate().alpha(0).setDuration(200).withEndAction(() -> hint.setVisibility(GONE));
    }

    private TextView tool(String name, int id, OnClickListener click) {
        TextView tool = ui.text(name, 12, LABEL, false);
        tool.setGravity(Gravity.CENTER);
        tool.setMinHeight(ui.dp(58));
        tool.setPadding(0, ui.dp(8), 0, ui.dp(8));
        tool.setCompoundDrawables(null, ui.glyph(id, LABEL, 21), null, null);
        tool.setCompoundDrawablePadding(ui.dp(4));
        ui.click(tool, 15, click);
        toolbar.addView(tool, Ui.grow());
        return tool;
    }

    void present(Bitmap frame) { screen.present(frame); }
    boolean fullscreen() { return full; }

    void insets(Rect insets, int ime) {
        boolean hidden = imeBottom > 0 && ime == 0;
        imeBottom = ime;
        safe.set(insets);
        if (hidden && keyboard != null) closeKeyboard();
        LayoutParams params = (LayoutParams) hint.getLayoutParams();
        params.setMargins(safe.left + ui.dp(12), safe.top + ui.dp(12), safe.right + ui.dp(12), 0);
        hint.setLayoutParams(params);
        if (full) stage.setPadding(0, 0, 0, 0);
        else stage.setPadding(safe.left, safe.top, safe.right, Math.max(imeBottom, safe.bottom));
        stage.setBackgroundColor(full ? Color.BLACK : BAR);
    }

    private void updateScale() {
        boolean fitted = screen.fitted();
        fit.setText(fitted ? "铺满" : "适应");
        fit.setCompoundDrawables(null, ui.glyph(fitted ? R.drawable.ic_fill : R.drawable.ic_fit,
                LABEL, 21), null, null);
    }

    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        rotate.setText(w > h ? "竖屏" : "横屏");
    }

    private void rotate() {
        boolean landscape = getResources().getConfiguration().orientation == Configuration.ORIENTATION_LANDSCAPE;
        ui.app.setRequestedOrientation(landscape ? ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT :
                ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }

    private void toggle() {
        if (keyboard != null) {
            closeKeyboard();
            return;
        }
        full = !full;
        hint.setVisibility(GONE);
        header.setVisibility(full ? GONE : VISIBLE);
        toolbar.setVisibility(full ? GONE : VISIBLE);
        insets(safe, imeBottom);
        ui.app.systemBars();
    }

    void back() {
        if (keyboard != null) closeKeyboard();
        else if (full) toggle();
        else disconnect();
    }

    private void openKeyboard() {
        if (!link.keyboardAvailable()) {
            LinearLayout sheet = ui.sheet(link.legacyHost() ? "需要更新电脑端" : "电脑尚未授权键盘");
            sheet.addView(ui.text(link.legacyHost() ? "请更新电脑端 AfarDesk 并重启服务，再重新连接。" :
                    "在电脑端停止服务，点「允许远程控制」旁的「更新授权」，允许使用键盘后重新连接。无需重新扫码。",
                    15, ui.muted, false));
            return;
        }
        header.setVisibility(GONE);
        toolbar.setVisibility(GONE);
        keyboard = new RemoteKeyboard(ui, link, this::closeKeyboard);
        stage.addView(keyboard, MATCH_PARENT, WRAP_CONTENT);
        keyboard.showIme();
    }

    private void closeKeyboard() {
        if (keyboard == null) return;
        RemoteKeyboard previous = keyboard;
        keyboard = null;
        previous.hideIme();
        stage.removeView(previous);
        header.setVisibility(VISIBLE);
        toolbar.setVisibility(VISIBLE);
    }

    @Override protected void onDetachedFromWindow() {
        removeCallbacks(fade);
        if (keyboard != null) keyboard.hideIme();
        super.onDetachedFromWindow();
    }

    private void gestures() {
        LinearLayout sheet = ui.sheet("操作手势");
        ui.tip(sheet, R.drawable.ic_fullscreen, "切换全屏", "双指轻点画面。全屏时按返回键也能打开工具栏。");
        ui.tip(sheet, R.drawable.ic_fill, "缩放与平移", "双指捏合缩放，放大后单指拖动。点「适应」可看完整桌面。");
        ui.tip(sheet, R.drawable.ic_gesture, control ? "控制电脑" : "当前仅查看",
                control ? "轻点是鼠标左键，长按半秒是右键。" : "轻点可切换工具栏。要控制电脑，请先在电脑端允许远程控制。");
        if (control) ui.tip(sheet, R.drawable.ic_shrink, "滚动页面", link.scrollAvailable() ?
                "适应模式下单指上下滑动。放大或铺满后，双指同时上下滑动。" :
                "当前连接不支持滚轮，请更新电脑端并重启服务。");
        if (control) ui.tip(sheet, R.drawable.ic_keyboard, "键盘输入",
                "先点电脑上的输入框，再打开「键盘」。直输会发送确认的文字，切到整段可先编辑再发送。");
    }

    private void disconnect() {
        LinearLayout sheet = ui.sheet("断开连接？");
        sheet.addView(ui.text("这台电脑会保留在列表里，之后可以再次连接。", 15, ui.muted, false));
        ui.gap(sheet, 22);
        sheet.addView(ui.button("断开连接", WHITE, 0xffc03846, v -> ui.app.home(null)));
    }
}
