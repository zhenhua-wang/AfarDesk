// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import android.content.Context;
import android.graphics.*;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;

final class RemoteScreen extends View {
    private final Viewport viewport = new Viewport();
    private final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG);
    private final RectF destination = new RectF();
    private final Connection control;
    private final int slop;
    private final ScrollGesture wheel;
    private Bitmap frame;
    private float lastX, lastY, span;
    private boolean moved, multiple, scrolling;
    private final Runnable updateScale;

    RemoteScreen(Context context, Connection control, Runnable updateScale) {
        super(context);
        this.control = control;
        this.updateScale = updateScale;
        slop = ViewConfiguration.get(context).getScaledTouchSlop();
        wheel = new ScrollGesture(getResources().getDisplayMetrics().density);
        setContentDescription(context.getString(R.string.screen_description));
    }

    void present(Bitmap next) {
        frame = next;
        viewport.resize(getWidth(), getHeight(), frame.getWidth(), frame.getHeight());
        invalidate();
    }

    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        if (frame != null) viewport.resize(w, h, frame.getWidth(), frame.getHeight());
        updateScale.run();
    }

    @Override protected void onDraw(Canvas canvas) {
        if (frame == null) return;
        destination.set(viewport.left, viewport.top,
                viewport.left + viewport.width, viewport.top + viewport.height);
        canvas.drawBitmap(frame, null, destination, paint);
    }

    boolean fitted() { return viewport.fitted(); }

    void toggleFit() {
        viewport.toggleFit();
        updateScale.run();
        invalidate();
    }

    private static float span(MotionEvent e) {
        return (float) Math.hypot(e.getX(0) - e.getX(1), e.getY(0) - e.getY(1));
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        float x = e.getX(), y = e.getY();
        int fingers = e.getPointerCount();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                moved = multiple = scrolling = false;
                lastX = x;
                lastY = y;
                break;
            case MotionEvent.ACTION_POINTER_DOWN:
                if (multiple || fingers > 2) moved = true;
                scrolling = false;
                multiple = true;
                lastX = (x + e.getX(1)) / 2;
                lastY = (y + e.getY(1)) / 2;
                span = span(e);
                break;
            case MotionEvent.ACTION_UP:
                if (frame == null) break;
                if (multiple) {
                    if (!moved && e.getEventTime() - e.getDownTime() < 450) performClick();
                    break;
                }
                if (!moved && Math.hypot(x - lastX, y - lastY) <= slop) {
                    if (control == null || !viewport.contains(x, y)) performClick();
                    else control.tap(viewport.remoteX(x), viewport.remoteY(y),
                            e.getEventTime() - e.getDownTime() >= 500);
                    break;
                }
                // A quick flick can deliver the entire movement in ACTION_UP.
            case MotionEvent.ACTION_MOVE:
                if (multiple && fingers != 2) break;
                float distance = 0;
                if (fingers == 2) {
                    x = (x + e.getX(1)) / 2;
                    y = (y + e.getY(1)) / 2;
                    distance = span(e);
                }
                if (!moved && Math.hypot(x - lastX, y - lastY) <= slop &&
                        (!multiple || Math.abs(distance - span) <= slop)) break;
                if (!moved && control != null && control.scrollAvailable())
                    scrolling = wheel.begin(viewport, lastX, lastY, x - lastX, y - lastY,
                            multiple, distance - span, slop);
                moved = true;
                if (scrolling) {
                    int steps = wheel.steps(y);
                    for (int i = 0; i < Math.abs(steps); i++)
                        if (!control.scroll(wheel.x, wheel.y, steps > 0)) break;
                    break;
                }
                boolean fitted = fitted();
                viewport.transform(lastX, lastY, x, y, multiple && span > 0 ? distance / span : 1);
                if (fitted != fitted()) updateScale.run();
                lastX = x;
                lastY = y;
                span = distance;
                invalidate();
                break;
            case MotionEvent.ACTION_CANCEL:
                moved = true;
                scrolling = false;
                break;
        }
        return true;
    }
}
