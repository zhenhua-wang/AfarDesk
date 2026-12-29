// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import android.app.Dialog;
import android.content.res.ColorStateList;
import android.content.res.Configuration;
import android.graphics.*;
import android.graphics.drawable.*;
import android.text.TextUtils;
import android.view.*;
import android.widget.*;
import static android.view.ViewGroup.LayoutParams.*;

/** Shared typography, touch targets and surfaces. All sizes are in dp or sp. */
final class Ui {
    final MainActivity app;
    int ink, muted, page, surface, primary, accent, soft, danger;
    boolean night;
    private final float density;
    private Bitmap artwork;
    Dialog dialog;

    Ui(MainActivity app) {
        this.app = app;
        density = app.getResources().getDisplayMetrics().density;
        updateColors();
    }

    String str(int id) { return app.getString(id); }

    void updateColors() {
        night = (app.getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK)
                == Configuration.UI_MODE_NIGHT_YES;
        ink = app.getColor(R.color.ink);
        muted = app.getColor(R.color.muted);
        page = app.getColor(R.color.page);
        surface = app.getColor(R.color.surface);
        primary = app.getColor(R.color.primary);
        accent = app.getColor(R.color.accent);
        soft = app.getColor(R.color.soft);
        danger = app.getColor(R.color.danger);
    }

    Bitmap artwork() {
        if (artwork == null) {
            BitmapFactory.Options options = new BitmapFactory.Options();
            options.inSampleSize = 2;
            artwork = BitmapFactory.decodeResource(app.getResources(), R.drawable.horizon, options);
        }
        return artwork;
    }

    int dp(float n) { return Math.round(n * density); }

    LinearLayout column() {
        LinearLayout v = new LinearLayout(app);
        v.setOrientation(LinearLayout.VERTICAL);
        return v;
    }

    LinearLayout row() {
        LinearLayout v = new LinearLayout(app);
        v.setGravity(Gravity.CENTER_VERTICAL);
        return v;
    }

    static LinearLayout.LayoutParams grow() {
        return new LinearLayout.LayoutParams(0, WRAP_CONTENT, 1);
    }

    void gap(LinearLayout parent, int size) {
        boolean vertical = parent.getOrientation() == LinearLayout.VERTICAL;
        parent.addView(new Space(app), vertical ? 1 : dp(size), vertical ? dp(size) : 1);
    }

    TextView text(String value, int size, int color, boolean bold) {
        TextView view = new TextView(app);
        view.setText(value);
        view.setTextSize(size);
        view.setTextColor(color);
        view.setIncludeFontPadding(false);
        view.setLineSpacing(dp(3), 1);
        if (bold) view.setTypeface(Typeface.DEFAULT_BOLD);
        view.setGravity(Gravity.CENTER_VERTICAL);
        return view;
    }

    TextView title(String value, int size, int color) {
        TextView view = text(value, size, color, true);
        view.setMaxLines(1);
        view.setEllipsize(TextUtils.TruncateAt.END);
        return view;
    }

    TextView fitTitle(String value, int min, int max, int color) {
        TextView view = title(value, max, color);
        view.setAutoSizeTextTypeUniformWithConfiguration(min, max, 1, android.util.TypedValue.COMPLEX_UNIT_SP);
        return view;
    }

    GradientDrawable round(int color, int radius) {
        GradientDrawable shape = new GradientDrawable();
        shape.setColor(color);
        shape.setCornerRadius(dp(radius));
        return shape;
    }

    Drawable glyph(int id, int color, int size) {
        Drawable d = app.getDrawable(id).mutate();
        if (id != R.drawable.plane) d.setTint(color);
        d.setBounds(0, 0, dp(size), dp(size));
        return d;
    }

    void withIcon(TextView text, int id, int size, int gap, boolean after) {
        Drawable d = glyph(id, text.getCurrentTextColor(), size);
        text.setCompoundDrawablePadding(dp(gap));
        text.setCompoundDrawablesRelative(after ? null : d, null, after ? d : null, null);
    }

    ImageView icon(int id, int tint, int padding) {
        ImageView view = new ImageView(app);
        view.setImageDrawable(glyph(id, tint, 24));
        view.setPadding(dp(padding), dp(padding), dp(padding), dp(padding));
        return view;
    }

    void click(View view, int radius, View.OnClickListener listener) {
        view.setForeground(new RippleDrawable(ColorStateList.valueOf(0x356591FF), null,
                round(Color.WHITE, radius)));
        view.setFocusable(true);
        view.setOnClickListener(listener);
    }

    ImageView iconButton(int id, String description, int tint, int bg, View.OnClickListener listener) {
        ImageView button = icon(id, tint, 0);
        button.setContentDescription(description);
        button.setBackground(new InsetDrawable(round(bg, 24), dp(4)));
        button.setScaleType(ImageView.ScaleType.CENTER_INSIDE);
        button.setMinimumWidth(dp(48));
        button.setMinimumHeight(dp(48));
        click(button, 24, listener);
        return button;
    }

    View action(int label, int id, int color, int bg, View.OnClickListener listener) {
        LinearLayout row = row();
        row.setGravity(Gravity.CENTER);
        row.setMinimumHeight(dp(56));
        row.setBackground(round(bg, 17));
        row.setPadding(dp(14), dp(12), dp(14), dp(12));
        TextView text = fitTitle(str(label), 12, 16, color);
        withIcon(text, id, 22, 10, false);
        row.addView(text);
        click(row, 17, listener);
        return row;
    }

    TextView button(String label, int color, int bg, View.OnClickListener listener) {
        TextView button = title(label, 16, color);
        button.setGravity(Gravity.CENTER);
        button.setMinHeight(dp(52));
        button.setPadding(dp(16), dp(12), dp(16), dp(12));
        button.setBackground(round(bg, 17));
        click(button, 17, listener);
        return button;
    }

    void dismiss() {
        if (dialog != null) dialog.dismiss();
        dialog = null;
    }

    LinearLayout sheet(String title) {
        dismiss();
        Dialog d = new Dialog(app);
        dialog = d;
        d.requestWindowFeature(Window.FEATURE_NO_TITLE);
        Window w = d.getWindow();
        w.addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        w.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
        w.setGravity(Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        w.setDimAmount(.42f);
        w.getAttributes().y = dp(12);
        LinearLayout body = column();
        body.setPadding(dp(20), dp(14), dp(20), dp(20));
        LinearLayout header = row();
        header.addView(title(title, 21, ink), grow());
        header.addView(iconButton(R.drawable.ic_close, str(R.string.close), muted, page, v -> dismiss()));
        body.addView(header);
        gap(body, 12);
        ScrollView scroll = new ScrollView(app);
        scroll.setBackground(round(surface, 26));
        scroll.setClipToOutline(true);
        scroll.addView(body);
        d.setContentView(scroll);
        d.setOnDismissListener(ignored -> { if (dialog == d) dialog = null; });
        d.show();
        int width = Math.min(dp(480), app.getWindow().getDecorView().getWidth() - dp(24));
        w.setLayout(width, WRAP_CONTENT);
        return body;
    }

    void tip(LinearLayout sheet, int id, int title, int detail) {
        LinearLayout item = row();
        ImageView image = icon(id, accent, 10);
        image.setBackground(round(soft, 13));
        item.addView(image, dp(42), dp(42));
        gap(item, 14);
        LinearLayout copy = column();
        copy.addView(text(str(title), 16, ink, true));
        gap(copy, 4);
        copy.addView(text(str(detail), 14, muted, false));
        item.addView(copy, grow());
        sheet.addView(item);
        gap(sheet, 20);
    }
}
