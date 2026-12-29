// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

public final class ViewportTest {
    private static void near(float actual, float expected) {
        if (Math.abs(actual - expected) > .001f || !Float.isFinite(actual))
            throw new AssertionError(actual + " differs from " + expected);
    }

    public static void main(String[] args) {
        Viewport v = new Viewport();
        v.resize(360, 800, 1920, 1080);
        near(v.width, 360);
        near(v.height, 202.5f);
        near(v.remoteX(90), .25f);
        near(v.remoteY(400), .5f);
        if (v.contains(90, 100) || v.contains(360, 400) || !v.contains(0, 400))
            throw new AssertionError("Letterbox sent a tap");
        ScrollGesture wheel = new ScrollGesture(1);
        if (wheel.begin(v, 90, 100, 0, -30, false, 0, 8) ||
            wheel.begin(v, 90, 400, 0, 8, false, 0, 8) ||
            wheel.begin(v, 90, 400, 15, 10, false, 0, 8) ||
            !wheel.begin(v, 90, 400, 0, -9, false, 0, 8))
            throw new AssertionError("Swipe detection");
        near(wheel.x, .25f);
        near(wheel.y, .5f);
        if (wheel.steps(391) != 1 || wheel.steps(357) != 0 || wheel.steps(356) != 1 ||
            wheel.steps(284) != 2 || wheel.steps(320) != -1)
            throw new AssertionError("Wheel direction or sub-notch accumulation");
        v.toggleFit();
        near(v.height, 800);
        near(v.remoteX(180), .5f);
        if (wheel.begin(v, 180, 400, 0, 48, false, 0, 8) ||
            wheel.begin(v, 180, 400, 0, 48, true, 20, 8) ||
            !wheel.begin(v, 180, 400, 0, 48, true, 1, 8) || wheel.steps(448) != -2)
            throw new AssertionError("Fill pan, pinch or two-finger scroll");
        v.transform(0, 0, 5000, 0, 1);
        near(v.left, 0);
        v.transform(0, 0, -5000, 0, 1);
        near(v.left + v.width, 360);
        v.resize(800, 360, 1920, 1080);
        near(v.width, 800);
        near(v.height, 450);
        v.toggleFit();
        near(v.width, 640);
        near(v.left, 80);
        float x = v.remoteX(300), y = v.remoteY(150);
        v.transform(300, 150, 320, 160, 2);
        near(v.remoteX(320), x);
        near(v.remoteY(160), y);
        v.resize(800, 360, 1920, 1080);
        near(v.remoteX(320), x);
        v.transform(400, 180, 400, 180, 0.01f);
        near(v.width, 640);
        if (!v.fitted()) throw new AssertionError("Zoom limit");

        // The two modes may look identical until the toolbar or orientation changes.
        v.resize(1280, 720, 1920, 1080);
        v.toggleFit();
        if (v.fitted()) throw new AssertionError("Fill mode lost at matching aspect ratio");
        v.resize(1280, 580, 1920, 1080);
        near(v.width, 1280);
        near(v.height, 720);
        near(v.top, -70);
        v.toggleFit();
        near(v.height, 580);
        if (v.contains(1, 100)) throw new AssertionError("Pillarbox sent a tap");

        v.resize(320, 640, 1080, 1920);
        near(v.width, 320);
        near(v.remoteY(320), .5f);
        v.transform(160, 320, 160, 320, 1.0002f);
        if (v.fitted()) throw new AssertionError("Small zoom incorrectly reported as fitted");
        v.toggleFit();
        near(v.width, 320);
        v.transform(160, 320, 160, 320, 20);
        near(v.width, 320 * 6);
        near(v.remoteX(160), .5f);
        v.transform(0, 0, 0, 5000, 1);
        near(v.top, 0);
        v.transform(0, 0, 0, -5000, 1);
        near(v.top + v.height, 640);
        v.resize(0, 0, 0, 0);
        v.transform(0, 0, 0, 0, Float.NaN);
        near(v.top + v.height, 640);
    }
}
