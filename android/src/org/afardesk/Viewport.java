// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

/** One transform for drawing the remote desktop and mapping gestures back to it. */
final class Viewport {
    private int viewWidth, viewHeight, frameWidth, frameHeight;
    private float base, zoom = 1;
    private boolean cover;
    float left, top, width, height;

    void resize(int w, int h, int fw, int fh) {
        if (w <= 0 || h <= 0 || fw <= 0 || fh <= 0) return;
        if (viewWidth == w && viewHeight == h && frameWidth == fw && frameHeight == fh) return;
        float x = width == 0 ? .5f : (viewWidth * .5f - left) / width;
        float y = height == 0 ? .5f : (viewHeight * .5f - top) / height;
        viewWidth = w;
        viewHeight = h;
        frameWidth = fw;
        frameHeight = fh;
        base = Math.min((float) w / fw, (float) h / fh);
        if (cover) zoom = fillZoom();
        place(x, y, w * .5f, h * .5f);
    }

    boolean fitted() { return !cover && zoom == 1; }

    void toggleFit() {
        if (width == 0) return;
        cover = fitted();
        zoom = cover ? fillZoom() : 1;
        place(.5f, .5f, viewWidth * .5f, viewHeight * .5f);
    }

    private float fillZoom() {
        return Math.max((float) viewWidth / frameWidth, (float) viewHeight / frameHeight) / base;
    }

    // Keep the same desktop point under the moving pinch midpoint.
    void transform(float fromX, float fromY, float toX, float toY, float factor) {
        if (width == 0 || factor <= 0 || !Float.isFinite(factor)) return;
        if (factor != 1) cover = false;
        zoom = Math.min(Math.max(6, fillZoom()), Math.max(1, zoom * factor));
        place((fromX - left) / width, (fromY - top) / height, toX, toY);
    }

    private void place(float u, float v, float x, float y) {
        width = frameWidth * base * zoom;
        height = frameHeight * base * zoom;
        left = constrain(x - u * width, viewWidth - width);
        top = constrain(y - v * height, viewHeight - height);
    }

    private static float constrain(float offset, float spare) {
        return spare >= 0 ? spare / 2 : Math.max(spare, Math.min(0, offset));
    }

    boolean contains(float x, float y) {
        return x >= left && y >= top && x < left + width && y < top + height;
    }

    float remoteX(float x) { return (x - left) / width; }
    float remoteY(float y) { return (y - top) / height; }
}
