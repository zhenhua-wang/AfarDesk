// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import android.animation.ValueAnimator;
import android.graphics.*;
import android.hardware.Camera;
import android.view.*;
import android.widget.*;
import java.util.List;
import java.util.concurrent.*;
import static android.view.ViewGroup.LayoutParams.*;
import static android.graphics.Color.WHITE;

@SuppressWarnings("deprecation")
final class ScanView extends FrameLayout implements TextureView.SurfaceTextureListener {
    private final Ui ui;
    private final TextureView preview;
    private final LinearLayout header;
    private final ImageView torch;
    private final TextView caption;
    private final Finder finder;
    private final ExecutorService decoder = Executors.newSingleThreadExecutor();
    private Camera camera;
    private int imageWidth, imageHeight, side, rotation, bottomInset;
    private boolean resumed;

    ScanView(Ui ui) {
        super(ui.app);
        this.ui = ui;
        setBackgroundColor(0xff101723);
        setKeepScreenOn(true);
        preview = new TextureView(ui.app);
        preview.setSurfaceTextureListener(this);
        addView(preview);
        finder = new Finder(ui);
        addView(finder);
        header = ui.row();
        header.addView(ui.iconButton(R.drawable.ic_back, ui.str(R.string.cancel_scan), WHITE, 0x72000000,
                v -> ui.app.home(null)));
        TextView title = ui.fitTitle(ui.str(R.string.scan), 14, 18, WHITE);
        title.setGravity(Gravity.CENTER);
        header.addView(title, Ui.grow());
        torch = ui.iconButton(R.drawable.ic_flash, ui.str(R.string.torch_on), WHITE, 0x72000000, v -> toggleFlash());
        torch.setVisibility(INVISIBLE);
        header.addView(torch);
        addView(header, MATCH_PARENT, WRAP_CONTENT);
        caption = ui.text(ui.str(R.string.scan_hint), 14, WHITE, false);
        caption.setGravity(Gravity.CENTER);
        caption.setPadding(ui.dp(12), ui.dp(8), ui.dp(12), ui.dp(8));
        caption.setBackground(ui.round(0x90091024, 14));
        addView(caption, new LayoutParams(WRAP_CONTENT, WRAP_CONTENT, Gravity.TOP | Gravity.CENTER_HORIZONTAL));
    }

    void insets(Rect safe) {
        header.setPadding(safe.left + ui.dp(12), safe.top + ui.dp(8), safe.right + ui.dp(12), 0);
        bottomInset = safe.bottom;
        requestLayout();
    }

    @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
        super.onLayout(changed, l, t, r, b);
        int gap = ui.dp(getHeight() < getWidth() ? 6 : 20);
        int space = Math.max(header.getHeight() + ui.dp(12),
                bottomInset + caption.getHeight() + gap + ui.dp(8));
        finder.resize(getWidth(), getHeight(), space);
        caption.setTranslationY(finder.box.bottom + gap);
        scalePreview();
    }

    private void scalePreview() {
        int width = getWidth(), height = getHeight();
        if (camera == null || width == 0 || height == 0) return;
        boolean rotated = rotation % 180 != 0;
        float w = rotated ? imageHeight : imageWidth, h = rotated ? imageWidth : imageHeight;
        float scale = Math.max(width / w, height / h);
        Matrix m = new Matrix();
        m.setScale(scale * w / width, scale * h / height, width / 2f, height / 2f);
        preview.setTransform(m);
        side = Math.min(Math.min(imageWidth, imageHeight), Math.round(finder.box.width() * 1.1f / scale));
    }

    private Camera openCamera() {
        Camera.CameraInfo info = new Camera.CameraInfo();
        int display = ui.app.getWindowManager().getDefaultDisplay().getRotation() * 90;
        int count = Camera.getNumberOfCameras();
        for (int id = 0; id < count; id++) {
            Camera.getCameraInfo(id, info);
            if (info.facing != Camera.CameraInfo.CAMERA_FACING_BACK) continue;
            rotation = (info.orientation - display + 360) % 360;
            return Camera.open(id);
        }
        throw new IllegalStateException("No rear camera");
    }

    private void toggleFlash() {
        if (camera == null) return;
        try {
            Camera.Parameters params = camera.getParameters();
            boolean on = !Camera.Parameters.FLASH_MODE_TORCH.equals(params.getFlashMode());
            params.setFlashMode(on ? Camera.Parameters.FLASH_MODE_TORCH : Camera.Parameters.FLASH_MODE_OFF);
            camera.setParameters(params);
            torch.setColorFilter(on ? 0xffffda80 : WHITE);
            torch.setContentDescription(ui.str(on ? R.string.torch_off : R.string.torch_on));
        } catch (RuntimeException ignored) { torch.setVisibility(INVISIBLE); }
    }

    private void startCamera() {
        if (!resumed || !preview.isAvailable() || camera != null) return;
        try {
            camera = openCamera();
            camera.setErrorCallback((error, source) -> {
                if (camera == source) ui.app.home(ui.str(R.string.camera_lost));
            });
            Camera.Parameters p = camera.getParameters();
            Camera.Size best = p.getPreviewSize();
            for (Camera.Size size : p.getSupportedPreviewSizes())
                if (Math.abs(size.width - 1280) < Math.abs(best.width - 1280)) best = size;
            imageWidth = best.width;
            imageHeight = best.height;
            p.setPreviewSize(imageWidth, imageHeight);
            p.setPreviewFormat(ImageFormat.NV21);
            if (p.getSupportedFocusModes().contains(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE))
                p.setFocusMode(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE);
            List<String> flash = p.getSupportedFlashModes();
            torch.setVisibility(flash != null && flash.contains(Camera.Parameters.FLASH_MODE_TORCH) ? VISIBLE : INVISIBLE);
            torch.setColorFilter(WHITE);
            torch.setContentDescription(ui.str(R.string.torch_on));
            camera.setParameters(p);
            camera.setDisplayOrientation(rotation);
            camera.setPreviewTexture(preview.getSurfaceTexture());
            scalePreview();
            camera.addCallbackBuffer(new byte[imageWidth * imageHeight * 3 / 2]);
            camera.setPreviewCallbackWithBuffer(this::decode);
            camera.startPreview();
        } catch (Exception error) {
            stopCamera();
            // Surface availability may be reported while the view tree is being drawn.
            post(() -> {
                if (isAttachedToWindow() && camera == null)
                    ui.app.home(ui.str(R.string.camera_failed));
            });
        }
    }

    private void decode(byte[] data, Camera source) {
        if (source != camera || decoder.isShutdown()) return;
        if (data == null) { ui.app.home(ui.str(R.string.preview_failed)); return; }
        int w = imageWidth, h = imageHeight, crop = side;
        decoder.execute(() -> {
            String value = crop > 0 ? Scanner.decode(data, w, h, crop) : null;
            post(() -> {
                if (camera != source) return;
                if (value != null && Connection.isInvitation(value)) ui.app.connect(value);
                else postDelayed(() -> {
                    if (camera == source) source.addCallbackBuffer(data);
                }, 60);
            });
        });
    }

    private void stopCamera() {
        if (camera == null) return;
        camera.release();
        camera = null;
    }

    void resume() { resumed = true; startCamera(); }
    void pause() { resumed = false; stopCamera(); }
    void rotate() { stopCamera(); startCamera(); }

    @Override protected void onDetachedFromWindow() {
        pause();
        decoder.shutdownNow();
        super.onDetachedFromWindow();
    }

    public void onSurfaceTextureAvailable(SurfaceTexture s, int w, int h) { startCamera(); }
    public boolean onSurfaceTextureDestroyed(SurfaceTexture s) { stopCamera(); return true; }
    public void onSurfaceTextureSizeChanged(SurfaceTexture s, int w, int h) { scalePreview(); }
    public void onSurfaceTextureUpdated(SurfaceTexture s) {}

    private static final class Finder extends View {
        final RectF box = new RectF();
        final Ui ui;
        final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        final Path area = new Path();
        final ValueAnimator sweep = ValueAnimator.ofFloat(.1f, .9f);

        Finder(Ui ui) {
            super(ui.app);
            this.ui = ui;
            sweep.setDuration(2000);
            sweep.setRepeatCount(ValueAnimator.INFINITE);
            sweep.setRepeatMode(ValueAnimator.REVERSE);
            sweep.addUpdateListener(a -> invalidate());
        }

        void resize(int w, int h, int margin) {
            float edge = Math.min(ui.dp(342), Math.min(w * .73f, h - 2 * margin));
            float r = Math.max(ui.dp(48), edge / 2);
            box.set(w / 2f - r, h / 2f - r, w / 2f + r, h / 2f + r);
            area.reset();
            area.addRoundRect(box, ui.dp(22), ui.dp(22), Path.Direction.CW);
            invalidate();
        }

        @Override protected void onAttachedToWindow() {
            super.onAttachedToWindow();
            if (ValueAnimator.areAnimatorsEnabled()) sweep.start();
        }

        @Override protected void onDetachedFromWindow() {
            sweep.cancel();
            super.onDetachedFromWindow();
        }

        @Override protected void onDraw(Canvas canvas) {
            canvas.save();
            canvas.clipOutPath(area);
            canvas.drawColor(0x99050e24);
            canvas.restore();
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(ui.dp(4));
            paint.setColor(WHITE);
            canvas.save();
            for (int i = 0; i < 4; i++) {
                canvas.save();
                canvas.clipRect(box.left - ui.dp(4), box.top - ui.dp(4), box.left + ui.dp(42), box.top + ui.dp(42));
                canvas.drawPath(area, paint);
                canvas.restore();
                canvas.rotate(90, box.centerX(), box.centerY());
            }
            canvas.restore();
            if (!sweep.isStarted()) return;
            float y = box.top + (float) sweep.getAnimatedValue() * box.height();
            paint.setColor(0xff77e3ff);
            paint.setStrokeWidth(ui.dp(2));
            canvas.drawLine(box.left + ui.dp(12), y, box.right - ui.dp(12), y, paint);
        }
    }
}
