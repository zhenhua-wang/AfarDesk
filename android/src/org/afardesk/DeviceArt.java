// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import android.graphics.*;
import android.view.View;

/** First-run illustration. Both screens use the same local artwork as the device card. */
final class DeviceArt extends View {
    private final Bitmap wallpaper;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final boolean night;
    private final Path path = new Path();

    DeviceArt(Ui ui, Bitmap wallpaper) {
        super(ui.app);
        this.wallpaper = wallpaper;
        night = ui.night;
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
    }

    @Override protected void onMeasure(int w, int h) {
        int width = MeasureSpec.getSize(w);
        setMeasuredDimension(width, resolveSize(width * 21 / 32, h));
    }

    private void box(Canvas c, float x, float y, float w, float h, float radius, int color) {
        paint.setColor(color);
        c.drawRoundRect(x, y, x + w, y + h, radius, radius, paint);
    }

    private void wallpaper(Canvas c, float x, float y, float w, float h, float r) {
        path.rewind();
        path.addRoundRect(x, y, x + w, y + h, r, r, Path.Direction.CW);
        c.save();
        c.clipPath(path);
        float width = h * wallpaper.getWidth() / wallpaper.getHeight();
        float left = x - (width - w) / 2;
        paint.setColor(Color.WHITE);
        c.drawBitmap(wallpaper, null, new RectF(left, y, left + width, y + h), paint);
        c.restore();
    }

    private void star(Canvas c, int x, int y, int r, int color) {
        path.rewind();
        path.moveTo(x, y - r);
        path.quadTo(x + 1, y - 1, x + r, y);
        path.quadTo(x + 1, y + 1, x, y + r);
        path.quadTo(x - 1, y + 1, x - r, y);
        path.quadTo(x - 1, y - 1, x, y - r);
        paint.setColor(color);
        c.drawPath(path, paint);
    }

    @Override protected void onDraw(Canvas c) {
        float scale = Math.min(getWidth() / 320f, getHeight() / 210f);
        c.translate((getWidth() - 320 * scale) / 2, (getHeight() - 210 * scale) / 2);
        c.scale(scale, scale);
        paint.setColor(night ? 0x234876dc : 0x134876dc);
        c.drawCircle(157, 103, 101, paint);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(.9f);
        paint.setColor(night ? 0x454986f6 : 0x375586ec);
        c.save();
        c.rotate(-14, 160, 105);
        c.drawOval(7, 52, 313, 163, paint);
        c.restore();
        paint.setStyle(Paint.Style.FILL);
        star(c, 33, 71, 8, 0xff648cff);
        star(c, 45, 57, 4, 0xffa3bdff);
        star(c, 274, 38, 8, 0xffffa88a);
        star(c, 294, 154, 5, 0xff799bff);

        paint.setShader(new RadialGradient(158, 0, 149, 0x44213a81, 0x00213a81, Shader.TileMode.CLAMP));
        c.save();
        c.translate(0, 172);
        c.scale(1, .12f);
        c.drawOval(9, -149, 307, 149, paint);
        c.restore();
        paint.setShader(null);

        box(c, 49, 39, 207, 128, 10, 0xff9faccc);
        box(c, 50.3f, 40.3f, 204.4f, 125.4f, 9, 0xff172039);
        wallpaper(c, 55, 45, 195, 114, 5);
        paint.setShader(new LinearGradient(0, 162, 0, 173, 0xffedf3ff, 0xff8995b8, Shader.TileMode.CLAMP));
        box(c, 30, 162, 245, 10, 5, Color.WHITE);
        box(c, 30, 162, 245, 5, 1, Color.WHITE);
        paint.setShader(null);
        box(c, 133, 162, 39, 4, 2, 0xff9facc7);

        box(c, 213, 81, 57, 105, 11, 0x30071539);
        box(c, 217, 78, 56, 106, 11, 0xffb2bfde);
        box(c, 218, 79, 54, 104, 10, 0xff101a30);
        wallpaper(c, 221, 82, 48, 98, 7);
        box(c, 238, 84, 14, 3.6f, 2, 0xff0e172e);
        box(c, 236, 176, 18, 1.7f, 1, Color.WHITE);
    }
}
