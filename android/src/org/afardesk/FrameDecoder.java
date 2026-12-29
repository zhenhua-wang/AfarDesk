// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Rect;
import java.nio.ByteBuffer;

/** Decode a whole update off the UI thread before touching the displayed desktop. */
final class FrameDecoder {
    private static final int MAX_PATCHES = 8;
    private final BitmapFactory.Options options = new BitmapFactory.Options();
    private final Bitmap[] images = new Bitmap[MAX_PATCHES];
    private final int[] x = new int[MAX_PATCHES], y = new int[MAX_PATCHES];
    private final Rect scroll = new Rect();
    private int width, height, sample, count, dy;
    private Bitmap desktop, spare;

    private boolean bounds(byte[] data, int offset, int length) {
        options.inJustDecodeBounds = true;
        options.inSampleSize = 1;
        BitmapFactory.decodeByteArray(data, offset, length, options);
        return "image/jpeg".equals(options.outMimeType) && options.outWidth > 0 && options.outHeight > 0 &&
                options.outWidth <= 16384 && options.outHeight <= 16384;
    }

    private Bitmap jpeg(byte[] data, int offset, int length, boolean mutable) {
        options.inJustDecodeBounds = false;
        options.inSampleSize = sample;
        options.inMutable = mutable;
        Bitmap image = BitmapFactory.decodeByteArray(data, offset, length, options);
        if (image != null) image.setDensity(Bitmap.DENSITY_NONE);
        return image;
    }

    boolean decode(Connection link, int size) {
        byte[] data = link.payload();
        if (!link.partial()) {
            if (!bounds(data, 0, size)) return false;
            width = options.outWidth;
            height = options.outHeight;
            if (width * height > 16777216) return false;
            sample = 1;
            while (width * height / (sample * sample) > 3000000) sample *= 2;
            images[0] = jpeg(data, 0, size, true);
            if (images[0] == null) return false;
            count = 0;
            link.enableRegions(sample);
            return true;
        }

        // The host sends coordinates in original desktop pixels. A small
        // patch must use exactly the same downsampling as the full frame.
        if (desktop == null || size < 4) return false;
        ByteBuffer buf = ByteBuffer.wrap(data, 0, size);
        dy = buf.getShort();
        count = buf.getShort() & 0xffff;
        if (count < 1 || count > MAX_PATCHES || Math.abs(dy) >= height || dy % sample != 0) return false;
        if (dy != 0) {
            if (buf.remaining() < 8) return false;
            int left = buf.getShort() & 0xffff, top = buf.getShort() & 0xffff;
            int w = buf.getShort() & 0xffff, h = buf.getShort() & 0xffff;
            if (w == 0 || h <= Math.abs(dy) || left + w > width || top + h > height ||
                    left % sample != 0 || top % sample != 0) return false;
            scroll.set(left / sample, top / sample,
                    (left + w + sample - 1) / sample, (top + h + sample - 1) / sample);
        }
        int remaining = width * height;
        for (int i = 0; i < count; i++) {
            if (buf.remaining() < 8) return false;
            x[i] = buf.getShort() & 0xffff;
            y[i] = buf.getShort() & 0xffff;
            int n = buf.getInt();
            if (n < 1 || n > buf.remaining() || !bounds(data, buf.position(), n)) return false;
            remaining -= options.outWidth * options.outHeight;
            if (remaining < 0 || x[i] + options.outWidth > width || y[i] + options.outHeight > height ||
                    x[i] % sample != 0 || y[i] % sample != 0) return false;
            images[i] = jpeg(data, buf.position(), n, false);
            if (images[i] == null) return false;
            buf.position(buf.position() + n);
        }
        return !buf.hasRemaining();
    }

    // The reader waits for this UI callback. Never draw a bitmap onto itself
    // during scrolling, and allocate a second desktop only when it is needed.
    Bitmap compose() {
        if (count == 0) {
            desktop = images[0];
            images[0] = spare = null;
            return desktop;
        }
        if (dy != 0) {
            if (spare == null) {
                spare = Bitmap.createBitmap(desktop.getWidth(), desktop.getHeight(), Bitmap.Config.ARGB_8888);
                spare.setDensity(Bitmap.DENSITY_NONE);
            }
            Bitmap old = desktop;
            desktop = spare;
            spare = old;
        }
        Canvas canvas = new Canvas(desktop);
        if (dy != 0) {
            // Preserve the rest of the screen when a single window scrolls.
            if (!scroll.contains(0, 0, desktop.getWidth(), desktop.getHeight()))
                canvas.drawBitmap(spare, 0, 0, null);
            canvas.save();
            canvas.clipRect(scroll);
            canvas.drawBitmap(spare, 0, dy / sample, null);
            canvas.restore();
        }
        for (int i = 0; i < count; i++) {
            canvas.drawBitmap(images[i], x[i] / sample, y[i] / sample, null);
            images[i] = null;
        }
        return desktop;
    }
}
