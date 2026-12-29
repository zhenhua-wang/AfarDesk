// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.graphics.*;
import android.net.Uri;
import android.os.*;
import android.provider.Settings;
import android.view.*;
import android.widget.*;
import java.util.concurrent.CountDownLatch;

@SuppressWarnings("deprecation")
public class MainActivity extends Activity {
    private static final int CAMERA = 1;
    private final Rect safe = new Rect();
    private int imeBottom;
    private FrameLayout root;
    private View page;
    private Ui ui;
    private Hosts hosts;
    private Connection session;
    private boolean resumed, backRegistered;
    private android.window.OnBackInvokedCallback backCallback;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        Window w = getWindow();
        w.addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        if (Build.VERSION.SDK_INT >= 30) w.setDecorFitsSystemWindows(false);
        if (Build.VERSION.SDK_INT >= 29) w.setNavigationBarContrastEnforced(false);
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams p = w.getAttributes();
            p.layoutInDisplayCutoutMode = Build.VERSION.SDK_INT >= 30 ?
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS :
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            w.setAttributes(p);
        }
        if (Build.VERSION.SDK_INT >= 33) backCallback = this::back;
        ui = new Ui(this);
        hosts = new Hosts(this);
        root = new FrameLayout(this);
        root.setOnApplyWindowInsetsListener((v, insets) -> {
            if (Build.VERSION.SDK_INT >= 30) {
                Insets i = insets.getInsetsIgnoringVisibility(
                        WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                safe.set(i.left, i.top, i.right, i.bottom);
                imeBottom = insets.getInsets(WindowInsets.Type.ime()).bottom;
            } else {
                // Older decor views consume stable insets before dispatching to the content.
                WindowInsets bars = v.getRootWindowInsets();
                if (bars == null) bars = insets;
                safe.set(bars.getStableInsetLeft(), bars.getStableInsetTop(),
                        bars.getStableInsetRight(), bars.getStableInsetBottom());
                if (Build.VERSION.SDK_INT >= 28 && bars.getDisplayCutout() != null) {
                    DisplayCutout c = bars.getDisplayCutout();
                    safe.set(Math.max(safe.left, c.getSafeInsetLeft()), Math.max(safe.top, c.getSafeInsetTop()),
                            Math.max(safe.right, c.getSafeInsetRight()), Math.max(safe.bottom, c.getSafeInsetBottom()));
                }
            }
            applyInsets();
            return insets;
        });
        setContentView(root);
        home(null);
    }

    private void applyInsets() {
        if (page instanceof DesktopView) ((DesktopView) page).insets(safe, imeBottom);
        else if (page instanceof ScanView) ((ScanView) page).insets(safe);
        else if (page != null) page.setPadding(safe.left, safe.top, safe.right, safe.bottom);
    }

    void systemBars() {
        boolean full = page instanceof DesktopView && ((DesktopView) page).fullscreen();
        boolean light = !ui.night && !(page instanceof DesktopView || page instanceof ScanView);
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController c = getWindow().getInsetsController();
            if (c == null) return;
            int bars = WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars();
            int mask = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS |
                       WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
            c.setSystemBarsAppearance(light ? mask : 0, mask);
            c.setSystemBarsBehavior(full ? WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE :
                    WindowInsetsController.BEHAVIOR_DEFAULT);
            if (full) c.hide(bars);
            else c.show(bars);
        } else {
            int flags = View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN |
                        View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION;
            if (full) flags |= View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY |
                    View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION;
            if (light) flags |= View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
            getWindow().getDecorView().setSystemUiVisibility(flags);
        }
    }

    private void show(View next) {
        ui.dismiss();
        root.removeAllViews();
        page = next;
        root.addView(page);
        applyInsets();
        systemBars();
        boolean handleBack = !(page instanceof HomeView);
        if (Build.VERSION.SDK_INT >= 33 && backRegistered != handleBack) {
            backRegistered = handleBack;
            if (backRegistered) getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                    android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT, backCallback);
            else getOnBackInvokedDispatcher().unregisterOnBackInvokedCallback(backCallback);
        }
    }

    void home(String message) {
        if (session != null) session.close();
        session = null;
        if (getRequestedOrientation() != ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED)
            setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED);
        show(new HomeView(ui, hosts, message));
    }

    void scan() {
        if (checkSelfPermission(Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[]{Manifest.permission.CAMERA}, CAMERA);
            return;
        }
        ScanView scan = new ScanView(ui);
        show(scan);
        if (resumed) scan.resume();
    }

    @Override public void onRequestPermissionsResult(int code, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(code, permissions, results);
        if (code != CAMERA || !(page instanceof HomeView)) return;
        if (results.length > 0 && results[0] == PackageManager.PERMISSION_GRANTED) scan();
        else {
            LinearLayout sheet = ui.sheet("需要相机权限");
            sheet.addView(ui.text("相机仅用于扫描电脑上的二维码。连接已配对的电脑无需相机权限。", 15, ui.muted, false));
            ui.gap(sheet, 22);
            sheet.addView(ui.button("前往设置", Color.WHITE, ui.primary, v -> {
                ui.dismiss();
                startActivity(new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
                        Uri.parse("package:" + getPackageName())));
            }));
        }
    }

    void connect(String code) {
        if (session != null) return;
        boolean pairing = Connection.isInvitation(code);
        boolean allowRelay = hosts.allowRelay();
        session = new Connection(new AutoLink(this), allowRelay);
        Connection link = session;
        show(HomeView.progress(ui, pairing ? null : hosts.name(code), allowRelay));
        new Thread(() -> stream(link, code, allowRelay), "afardesk-stream").start();
    }

    private void stream(Connection link, String code, boolean allowRelay) {
        boolean pairing = Connection.isInvitation(code);
        String result = pairing ? "配对失败，请扫描电脑上最新的二维码" : "凭据不可用，请移除后重新配对";
        try (Connection c = link) {
            String credential = pairing ? code : hosts.load(code);
            if (!pairing) result = "无法连接，请检查电脑共享状态和两端网络";
            if (!allowRelay) result = "未能直连。请检查网络、电脑共享状态，并确保两端已更新。";
            boolean control = c.open(credential, hosts::save);
            String id = Hosts.idOf(credential);
            result = "连接已结束";
            BitmapFactory.Options opts = new BitmapFactory.Options();
            int previousRoute = -1;
            while (true) {
                int size = c.readFrame();
                int route = c.route();
                if (route != previousRoute) {
                    previousRoute = route;
                    runOnUiThread(() -> {
                        if (session == link && page instanceof DesktopView)
                            ((DesktopView) page).route(route);
                    });
                }
                if (size == 0) continue;
                Bitmap bmp = decodeFrame(c.jpeg(), size, opts);
                if (bmp == null) break;
                CountDownLatch shown = new CountDownLatch(1);
                runOnUiThread(() -> {
                    if (session == link) {
                        if (!(page instanceof DesktopView)) {
                            hosts.connected(id);
                            show(new DesktopView(ui, hosts.name(id), control ? link : null, pairing, route));
                        }
                        ((DesktopView) page).present(bmp);
                    }
                    shown.countDown();
                });
                shown.await();
            }
        } catch (Connection.RelayDisabled blocked) {
            result = "这台电脑使用自建中继。请在两端关闭「仅 P2P 直连」后重试。";
        } catch (Exception ignored) {
            // Keep scanned invitations and saved credentials out of logs.
        } finally {
            String message = link.route() == Connection.NO_DIRECT ?
                    "P2P 直连不可用，已停止连接。没有通过中继传输画面或操作。" : result;
            runOnUiThread(() -> {
                if (session == link) home(message);
                else if (pairing && page instanceof HomeView) ((HomeView) page).refresh();
            });
        }
    }

    private static Bitmap decodeFrame(byte[] jpeg, int size, BitmapFactory.Options opts) {
        opts.inJustDecodeBounds = true;
        opts.inSampleSize = 1;
        BitmapFactory.decodeByteArray(jpeg, 0, size, opts);
        long pixels = (long) opts.outWidth * opts.outHeight;
        if (opts.outWidth <= 0 || opts.outHeight <= 0 || pixels > 16777216) return null;
        opts.inJustDecodeBounds = false;
        while (pixels / (opts.inSampleSize * opts.inSampleSize) > 3000000) opts.inSampleSize *= 2;
        return BitmapFactory.decodeByteArray(jpeg, 0, size, opts);
    }

    private void back() {
        if (page instanceof DesktopView) ((DesktopView) page).back();
        else home(null);
    }

    @Override public void onBackPressed() {
        if (page instanceof HomeView) super.onBackPressed();
        else back();
    }

    @Override public boolean onKeyDown(int code, KeyEvent event) {
        if (code == KeyEvent.KEYCODE_ESCAPE && !(page instanceof HomeView)) {
            back();
            return true;
        }
        return super.onKeyDown(code, event);
    }

    @Override public void onConfigurationChanged(Configuration config) {
        super.onConfigurationChanged(config);
        ui.dismiss();
        ui.updateColors();
        if (page instanceof HomeView) ((HomeView) page).refresh();
        else if (page instanceof ScanView) ((ScanView) page).rotate();
        root.requestApplyInsets();
        systemBars();
    }

    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused && page != null) systemBars();
    }

    @Override protected void onResume() {
        super.onResume();
        resumed = true;
        if (page instanceof ScanView) ((ScanView) page).resume();
    }

    @Override protected void onPause() {
        resumed = false;
        if (page instanceof ScanView) ((ScanView) page).pause();
        super.onPause();
    }

    @Override protected void onStop() {
        if (!(page instanceof HomeView)) home(null);
        super.onStop();
    }

    @Override protected void onDestroy() {
        ui.dismiss();
        super.onDestroy();
    }
}
