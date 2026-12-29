// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import android.content.res.Configuration;
import android.graphics.*;
import android.graphics.drawable.GradientDrawable;
import android.text.*;
import android.text.format.DateUtils;
import android.view.*;
import android.view.inputmethod.*;
import android.widget.*;
import java.util.List;
import static android.graphics.Color.WHITE;
import static android.view.ViewGroup.LayoutParams.*;

final class HomeView extends FrameLayout {
    private final Ui ui;
    private final Hosts hosts;
    private boolean wide, compactWidth;
    private String message;

    HomeView(Ui ui, Hosts hosts, String message) {
        super(ui.app);
        this.ui = ui;
        this.hosts = hosts;
        this.message = message;
        refresh();
    }

    void refresh() {
        removeAllViews();
        Configuration c = getResources().getConfiguration();
        wide = c.screenWidthDp >= 480 && c.orientation == Configuration.ORIENTATION_LANDSCAPE;
        compactWidth = wide && c.screenWidthDp < 660;
        setBackground(new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
                new int[]{ui.app.getColor(R.color.tint), ui.page, ui.page}));
        List<String> ids = hosts.ids();
        boolean empty = ids.isEmpty();
        int limit = wide ? 1040 : 560;
        int width = c.screenWidthDp > limit ? ui.dp(limit) : MATCH_PARENT;
        LinearLayout body = wide ? ui.row() : ui.column();
        addView(body, new LayoutParams(width, MATCH_PARENT, Gravity.CENTER_HORIZONTAL));
        int gutter = ui.dp(compactWidth ? 14 : 22);
        body.setPadding(gutter, ui.dp(8), gutter, ui.dp(8));
        LinearLayout main = body;
        if (wide) {
            main = ui.column();
            body.addView(main, new LinearLayout.LayoutParams(0, MATCH_PARENT, .85f));
            ui.gap(body, compactWidth ? 16 : 30);
        }
        main.addView(header());
        LinearLayout list = ui.column();
        list.setPadding(0, ui.dp(12), 0, ui.dp(14));
        LinearLayout.LayoutParams remaining = new LinearLayout.LayoutParams(MATCH_PARENT, 0, 1);
        if (wide) {
            body.addView(scroll(list), new LinearLayout.LayoutParams(0, MATCH_PARENT, 1));
            LinearLayout intro = ui.column();
            intro.setGravity(Gravity.CENTER_VERTICAL);
            main.addView(scroll(intro), remaining);
            if (message != null) intro.addView(notice());
            if (empty) welcome(intro);
            else heading(intro, ids.size());
        } else {
            if (message != null) main.addView(notice());
            main.addView(scroll(list), remaining);
        }

        if (empty) {
            list.setGravity(Gravity.CENTER);
            list.addView(new DeviceArt(ui, ui.artwork()), MATCH_PARENT, WRAP_CONTENT);
            if (!wide) welcome(list);
        } else {
            if (!wide) heading(list, ids.size());
            list.addView(featured(ids.get(0)));
            if (ids.size() == 1) {
                ui.gap(list, 16);
                TextView tip = ui.text("电脑端开启共享后即可连接", 13, ui.muted, false);
                tip.setGravity(Gravity.CENTER);
                list.addView(tip);
            } else {
                ui.gap(list, 24);
                list.addView(ui.text("其他电脑", 16, ui.ink, true));
                for (int i = 1; i < ids.size(); i++) {
                    ui.gap(list, 12);
                    list.addView(compact(ids.get(i)));
                }
            }
        }

        ui.gap(main, 8);
        main.addView(ui.action("扫码添加电脑", R.drawable.ic_scan, empty ? WHITE : ui.accent,
                empty ? ui.primary : ui.soft, v -> ui.app.scan()));
        if (c.screenHeightDp < 370) return;
        ui.gap(main, 15);
        TextView trust = ui.text("端到端加密", 12, ui.muted, false);
        trust.setGravity(Gravity.CENTER);
        ui.withIcon(trust, R.drawable.ic_lock, 14, 6, false);
        LinearLayout.LayoutParams centered = new LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT);
        centered.gravity = Gravity.CENTER_HORIZONTAL;
        main.addView(trust, centered);
        ui.gap(main, 6);
    }

    private ScrollView scroll(View content) {
        ScrollView scroll = new ScrollView(ui.app);
        scroll.setVerticalScrollBarEnabled(false);
        scroll.setFillViewport(true);
        scroll.addView(content);
        return scroll;
    }

    private LinearLayout header() {
        LinearLayout row = ui.row();
        ImageView brand = ui.icon(R.drawable.plane, WHITE, 3);
        brand.setBackground(ui.round(ui.app.getColor(R.color.logo), 11));
        row.addView(brand, ui.dp(34), ui.dp(34));
        ui.gap(row, 10);
        if (compactWidth) {
            row.addView(new Space(ui.app), Ui.grow());
        } else {
            TextView word = ui.title("AfarDesk", 22, ui.ink);
            word.setLetterSpacing(-.035f);
            word.setAutoSizeTextTypeUniformWithConfiguration(14, 22, 1, android.util.TypedValue.COMPLEX_UNIT_SP);
            row.addView(word, Ui.grow());
        }
        boolean relay = hosts.allowRelay();
        TextView policy = ui.button(relay ? "允许中继" : "仅直连", ui.accent, ui.soft, v -> policy());
        policy.setTextSize(13);
        policy.setMinHeight(ui.dp(40));
        policy.setPadding(ui.dp(10), ui.dp(8), ui.dp(10), ui.dp(8));
        policy.setContentDescription("连接设置，" + (relay ? "允许中继" : "仅 P2P 直连"));
        ui.withIcon(policy, R.drawable.ic_shield, 16, 4, false);
        row.addView(policy);
        ui.gap(row, 5);
        row.addView(ui.iconButton(R.drawable.ic_help, "使用帮助", ui.ink,
                ui.night ? 0x332f4984 : 0x99ffffff, v -> help()));
        return row;
    }

    private void policy() {
        LinearLayout sheet = ui.sheet("连接设置");
        Switch direct = new Switch(ui.app);
        direct.setText("仅 P2P 直连");
        direct.setTextSize(17);
        direct.setTextColor(ui.ink);
        direct.setTypeface(Typeface.DEFAULT_BOLD);
        direct.setChecked(!hosts.allowRelay());
        direct.setMinHeight(ui.dp(48));
        sheet.addView(direct, MATCH_PARENT, WRAP_CONTENT);
        sheet.addView(ui.text("适用于所有电脑。公共服务可以协助建立直连，画面和操作只在设备间传输。直连失效时会断开。", 14, ui.muted, false));
        ui.gap(sheet, 12);
        sheet.addView(ui.text("只有手机和电脑都关闭此选项，才允许中继转发加密数据。自建中继也需要关闭此选项。", 14, ui.muted, false));
        ui.gap(sheet, 22);
        sheet.addView(ui.button("保存", WHITE, ui.primary, v -> {
            hosts.setAllowRelay(!direct.isChecked());
            message = null;
            ui.dismiss();
            refresh();
        }));
    }

    private View notice() {
        LinearLayout row = ui.row();
        row.setBackground(ui.round(ui.surface, 14));
        row.setPadding(ui.dp(12), ui.dp(5), ui.dp(2), ui.dp(5));
        row.addView(ui.icon(R.drawable.ic_info, ui.accent, 0), ui.dp(19), ui.dp(19));
        ui.gap(row, 8);
        TextView text = ui.text(message, 14, ui.ink, false);
        text.setAccessibilityLiveRegion(ACCESSIBILITY_LIVE_REGION_POLITE);
        row.addView(text, Ui.grow());
        row.addView(ui.iconButton(R.drawable.ic_close, "关闭提示", ui.muted, 0, v -> {
            message = null;
            row.setVisibility(GONE);
        }));
        return row;
    }

    private void welcome(LinearLayout content) {
        ui.gap(content, wide ? 0 : 19);
        TextView heading = ui.text("连接你的电脑", compactWidth ? 23 : 28, ui.ink, true);
        TextView caption = ui.text("在电脑上打开 AfarDesk\n扫码一次，之后一键连接。", 15, ui.muted, false);
        if (!wide) {
            heading.setGravity(Gravity.CENTER);
            caption.setGravity(Gravity.CENTER);
        }
        caption.setLineSpacing(ui.dp(5), 1);
        content.addView(heading);
        ui.gap(content, 11);
        content.addView(caption);
    }

    private void heading(LinearLayout parent, int count) {
        ui.gap(parent, 12);
        LinearLayout row = ui.row();
        row.addView(ui.text("我的电脑", compactWidth ? 24 : 29, ui.ink, true), Ui.grow());
        row.addView(ui.text(count + " 台设备", 14, ui.muted, false));
        parent.addView(row);
        ui.gap(parent, 18);
    }

    private String recent(String id) {
        long time = hosts.lastConnected(id);
        if (time == 0) return "已配对";
        long now = System.currentTimeMillis();
        if (now - time < DateUtils.MINUTE_IN_MILLIS) return "刚刚连接";
        int flags = DateUtils.isToday(time) ? DateUtils.FORMAT_SHOW_TIME :
                DateUtils.FORMAT_SHOW_DATE | DateUtils.FORMAT_NUMERIC_DATE;
        return "上次连接  " + DateUtils.formatDateTime(ui.app, time, flags);
    }

    private View featured(String id) {
        LinearLayout card = ui.column();
        card.setBackground(ui.round(ui.surface, 24));
        card.setClipToOutline(true);
        ui.click(card, 24, v -> ui.app.connect(id));
        FrameLayout banner = new FrameLayout(ui.app) {
            @Override protected void onMeasure(int w, int h) {
                int height = Math.min(ui.dp(224), Math.round(MeasureSpec.getSize(w) * .43f));
                super.onMeasure(w, MeasureSpec.makeMeasureSpec(height, MeasureSpec.EXACTLY));
            }
        };
        ImageView art = new ImageView(ui.app);
        art.setScaleType(ImageView.ScaleType.CENTER_CROP);
        art.setImageBitmap(ui.artwork());
        banner.addView(art);
        TextView badge = ui.text(hosts.relay(id).equals("自动连接") ?
                (hosts.allowRelay() ? "自动连接" : "仅 P2P 直连") : "自建中继",
                12, WHITE, true);
        badge.setBackground(ui.round(0x820b1b41, 18));
        badge.setPadding(ui.dp(11), ui.dp(7), ui.dp(11), ui.dp(7));
        ui.withIcon(badge, R.drawable.ic_shield, 15, 5, false);
        LayoutParams placement = new LayoutParams(WRAP_CONTENT, WRAP_CONTENT, Gravity.TOP | Gravity.START);
        placement.setMargins(ui.dp(15), ui.dp(15), 0, 0);
        banner.addView(badge, placement);
        placement = new LayoutParams(ui.dp(48), ui.dp(48), Gravity.TOP | Gravity.END);
        placement.setMargins(0, ui.dp(7), ui.dp(8), 0);
        banner.addView(menu(id, true), placement);
        card.addView(banner, MATCH_PARENT, WRAP_CONTENT);

        LinearLayout row = ui.row();
        row.setPadding(ui.dp(18), ui.dp(18), ui.dp(16), ui.dp(18));
        LinearLayout title = ui.column();
        title.addView(ui.title(hosts.name(id), 21, ui.ink));
        ui.gap(title, 6);
        TextView detail = ui.text(recent(id), 13, ui.muted, false);
        ui.withIcon(detail, R.drawable.ic_clock, 15, 5, false);
        title.addView(detail);
        row.addView(title, Ui.grow());
        ui.gap(row, 10);
        TextView join = ui.button("连接", WHITE, ui.primary, v -> ui.app.connect(id));
        join.setMinHeight(ui.dp(48));
        ui.withIcon(join, R.drawable.ic_up_right, 18, 6, true);
        row.addView(join);
        card.addView(row);
        return card;
    }

    private View compact(String id) {
        LinearLayout row = ui.row();
        row.setBackground(ui.round(ui.surface, 19));
        row.setPadding(ui.dp(14), ui.dp(12), ui.dp(5), ui.dp(12));
        ui.click(row, 19, v -> ui.app.connect(id));
        ImageView icon = ui.icon(R.drawable.ic_monitor, ui.accent, 11);
        icon.setBackground(ui.round(ui.soft, 14));
        row.addView(icon, ui.dp(46), ui.dp(46));
        ui.gap(row, 13);
        LinearLayout title = ui.column();
        title.addView(ui.title(hosts.name(id), 16, ui.ink));
        ui.gap(title, 5);
        title.addView(ui.text(recent(id), 13, ui.muted, false));
        row.addView(title, Ui.grow());
        row.addView(ui.iconButton(R.drawable.ic_up_right, "连接 " + hosts.name(id),
                ui.accent, 0, v -> ui.app.connect(id)));
        row.addView(menu(id, false));
        return row;
    }

    private ImageView menu(String id, boolean overArt) {
        return ui.iconButton(R.drawable.ic_more, "管理 " + hosts.name(id),
                overArt ? WHITE : ui.muted, overArt ? 0x820b1b41 : 0, v -> manage(id));
    }

    private void help() {
        LinearLayout sheet = ui.sheet("如何连接电脑");
        ui.tip(sheet, R.drawable.ic_monitor, "打开电脑端", "启动 AfarDesk，未配对的电脑会显示二维码。");
        ui.tip(sheet, R.drawable.ic_scan, "用手机扫码", "点「扫码添加电脑」，对准二维码。若电脑弹出授权窗口，请选择要共享的屏幕。");
        ui.tip(sheet, R.drawable.ic_shield, "跨网直连", "默认仅允许 P2P 直连，无需连接同一 Wi-Fi。点首页顶部的盾牌可调整连接设置。");
        ui.tip(sheet, R.drawable.ic_fullscreen, "全屏与手势", "连接后双指轻点显示工具栏，双指捏合缩放，按返回键退出全屏。");
    }

    private void manage(String id) {
        LinearLayout sheet = ui.sheet(hosts.name(id));
        TextView route = ui.text(hosts.relay(id), 14, ui.muted, false);
        ui.withIcon(route, R.drawable.ic_shield, 17, 7, false);
        sheet.addView(route);
        ui.gap(sheet, 20);
        sheet.addView(ui.action("重命名", R.drawable.ic_edit, ui.ink, ui.page, v -> rename(id)));
        ui.gap(sheet, 8);
        sheet.addView(ui.action("移除电脑", R.drawable.ic_trash, ui.danger, ui.page, v -> {
            LinearLayout confirm = ui.sheet("移除这台电脑？");
            confirm.addView(ui.text("只会删除手机上的记录。下次配对前，请先在电脑端撤销手机授权。", 15, ui.muted, false));
            ui.gap(confirm, 22);
            confirm.addView(ui.button("确认移除", WHITE, 0xffc03846, click -> {
                hosts.remove(id);
                ui.dismiss();
                refresh();
            }));
        }));
    }

    private void rename(String id) {
        LinearLayout sheet = ui.sheet("重命名电脑");
        EditText edit = new EditText(ui.app);
        edit.setSingleLine();
        edit.setTextColor(ui.ink);
        edit.setBackground(ui.round(ui.page, 14));
        edit.setPadding(ui.dp(15), ui.dp(15), ui.dp(15), ui.dp(15));
        edit.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        edit.setText(hosts.name(id));
        edit.selectAll();
        sheet.addView(edit);
        ui.gap(sheet, 18);
        TextView save = ui.button("保存", WHITE, ui.primary, v -> {
            String value = edit.getText().toString().trim();
            if (value.isEmpty()) { edit.setError("请输入电脑名称"); return; }
            hosts.rename(id, value);
            ui.dismiss();
            refresh();
        });
        sheet.addView(save);
        edit.setOnEditorActionListener((v, action, event) -> save.performClick());
        edit.requestFocus();
        ui.dialog.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE |
                WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
    }

    static View progress(Ui ui, String name, boolean allowRelay) {
        LinearLayout body = ui.column();
        body.setBackgroundColor(ui.page);
        body.setGravity(Gravity.CENTER);
        body.setKeepScreenOn(true);
        ProgressBar ring = new ProgressBar(ui.app);
        body.addView(ring, ui.dp(52), ui.dp(52));
        ui.gap(body, 28);
        body.addView(ui.text(name == null ? "正在配对…" : allowRelay ? "正在连接…" : "正在建立 P2P 直连…",
                24, ui.ink, true), WRAP_CONTENT, WRAP_CONTENT);
        ui.gap(body, 10);
        TextView detail = ui.text(name == null ? "请留意电脑上的共享授权提示" : name, 15, ui.muted, false);
        detail.setGravity(Gravity.CENTER);
        detail.setPadding(ui.dp(20), 0, ui.dp(20), 0);
        detail.setMaxLines(2);
        detail.setEllipsize(TextUtils.TruncateAt.END);
        body.addView(detail);
        ui.gap(body, 36);
        body.addView(ui.button("取消连接", ui.accent, ui.soft, v -> ui.app.home(null)), ui.dp(164), WRAP_CONTENT);
        return body;
    }
}
