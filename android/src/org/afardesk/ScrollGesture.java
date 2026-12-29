// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

/** A swipe stays over its original target, even across window boundaries. */
final class ScrollGesture {
    private final float step;
    private float anchor;
    float x, y;

    ScrollGesture(float density) { step = 36 * density; }

    boolean begin(Viewport view, float startX, float startY, float dx, float dy,
                  boolean twoFingers, float pinch, int slop) {
        if (!view.contains(startX, startY) || Math.abs(dy) <= Math.max(slop, Math.abs(dx))) return false;
        if (twoFingers ? Math.abs(pinch) > slop : !view.fitted()) return false;
        x = view.remoteX(startX);
        y = view.remoteY(startY);
        // Respond as soon as the swipe clears touch slop, then accumulate
        // sub-notch motion instead of tying speed to the screen refresh rate.
        anchor = startY + Math.signum(dy) * (slop - step);
        return true;
    }

    int steps(float currentY) {
        int n = (int) ((anchor - currentY) / step);
        anchor -= n * step;
        return n;
    }
}
