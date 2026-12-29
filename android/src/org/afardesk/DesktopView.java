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
        TextView end = ui.button(ui.str(R.string.disconnect_short), 0xffffb4b5, 0xff40252f, v -> disconnect());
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
        fit = tool(R.string.fill, R.drawable.ic_fill, v -> screen.toggleFit());
        rotate = tool(R.string.landscape, R.drawable.ic_rotate, v -> rotate());
        if (control) tool(R.string.keyboard, R.drawable.ic_keyboard, v -> openKeyboard());
        tool(R.string.gestures, R.drawable.ic_gesture, v -> gestures());
        tool(R.string.fullscreen, R.drawable.ic_fullscreen, v -> toggle());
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
        hint.setText(ui.app.getString(paired ? R.string.saved_hint : R.string.viewer_hint, routeName(route)));
    }

    private String routeName(int route) {
        if (route == Connection.DIRECT) return ui.str(R.string.direct);
        if (route == Connection.RELAY) return ui.str(R.string.relayed);
        return ui.str(R.string.checking_route);
    }

    void route(int route) {
        if (currentRoute == route || route == Connection.NO_DIRECT) return;
        currentRoute = route;
        String name = routeName(route);
        status.setText(ui.app.getString(control ? R.string.status_control : R.string.status_view, name));
        status.setTextColor(route == Connection.DIRECT ? 0xff85edc8 :
                route == Connection.RELAY ? 0xffffd28a : 0xffa9bbd3);
        status.setContentDescription(ui.app.getString(R.string.secure_description, status.getText()));
        ui.withIcon(status, R.drawable.ic_lock, 13, 4, false);
        if (full) {
            removeCallbacks(fade);
            hint.animate().cancel();
            hint.setText(ui.app.getString(R.string.secure_route, name));
            hint.setAlpha(1);
            hint.setVisibility(VISIBLE);
            postDelayed(fade, 3500);
        }
    }

    private void hideHint() {
        if (hint.getVisibility() == VISIBLE)
            hint.animate().alpha(0).setDuration(200).withEndAction(() -> hint.setVisibility(GONE));
    }

    private TextView tool(int name, int id, OnClickListener click) {
        TextView tool = ui.text(ui.str(name), 12, LABEL, false);
        tool.setMaxLines(1);
        tool.setAutoSizeTextTypeUniformWithConfiguration(10, 12, 1, android.util.TypedValue.COMPLEX_UNIT_SP);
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
        fit.setText(fitted ? R.string.fill : R.string.fit);
        fit.setCompoundDrawables(null, ui.glyph(fitted ? R.drawable.ic_fill : R.drawable.ic_fit,
                LABEL, 21), null, null);
    }

    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        rotate.setText(w > h ? R.string.portrait : R.string.landscape);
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
            boolean legacy = link.legacyHost();
            LinearLayout sheet = ui.sheet(ui.str(legacy ? R.string.update_needed : R.string.keyboard_denied));
            sheet.addView(ui.text(ui.str(legacy ? R.string.update_help : R.string.keyboard_help),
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
        LinearLayout sheet = ui.sheet(ui.str(R.string.gestures_title));
        ui.tip(sheet, R.drawable.ic_fullscreen, R.string.toggle_fullscreen, R.string.fullscreen_help);
        ui.tip(sheet, R.drawable.ic_fill, R.string.zoom_pan, R.string.zoom_help);
        ui.tip(sheet, R.drawable.ic_gesture, control ? R.string.control_computer : R.string.view_only,
                control ? R.string.control_help : R.string.view_help);
        if (control) {
            ui.tip(sheet, R.drawable.ic_shrink, R.string.scrolling,
                    link.scrollAvailable() ? R.string.scroll_help : R.string.scroll_unavailable);
            ui.tip(sheet, R.drawable.ic_keyboard, R.string.typing, R.string.typing_help);
        }
    }

    private void disconnect() {
        LinearLayout sheet = ui.sheet(ui.str(R.string.disconnect_title));
        sheet.addView(ui.text(ui.str(R.string.disconnect_info), 15, ui.muted, false));
        ui.gap(sheet, 22);
        sheet.addView(ui.button(ui.str(R.string.disconnect), WHITE, 0xffc03846, v -> ui.app.home(null)));
    }
}
