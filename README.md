# AfarDesk

**English** · [简体中文](README.zh-CN.md)

A fast, lightweight, open-source remote desktop application for Linux, with native support for Wayland and X11.

Scan a QR code once to save a Linux computer on your Android phone. Connect across networks over a direct P2P path without entering an IP address, configuring a VPN or forwarding a port. Linux users can also open a remote graphical desktop through SSH.

<p align="center">
  <img src="docs/images/linux.png" alt="AfarDesk on Linux with the background service running and a paired phone" width="71%">
  <img src="docs/images/android.png" alt="The same computer saved as Studio-Linux on Android" width="24%">
</p>

**Development preview** · Linux 0.4.0 · Android 0.7 · [GPL-2.0-or-later](LICENSE)

[Quick start](#quick-start) · [Direct connections](#direct-connections) · [Build](#build-from-source) · [Android controls](#android-controls) · [Background service](#background-service) · [SSH](#linux-to-linux-over-ssh) · [Troubleshooting](#troubleshooting)

## Quick start

Start with the [Linux build and Android APK](#build-from-source). The interface currently uses Simplified Chinese. The instructions below include the labels you will see on screen.

1. **On Linux**, run `./build/afardesk` from the project root. With **自动连接** (Automatic) selected, an unpaired computer displays a QR code. Keep it private. It refreshes every two minutes.
2. **Choose access before scanning.** Viewing is the default. Turn on **允许远程控制** to allow mouse and keyboard input. Enable **记住共享授权** if you want the desktop to remember the grant.
3. **On Android**, install `android/build/AfarDesk-debug.apk`. Tap **扫码添加电脑** (Add computer), allow camera access and scan the code. On Wayland, select a monitor and approve the system prompt. X11 shares the full X screen.
4. **For future connections**, click **开启服务** (Start service) or **授权并开启** (Authorize and start) on Linux. Enable **登录时自动启动** to start the service each time you sign in. On the phone, tap **连接** (Connect) under **我的电脑** to reconnect.

One phone can save several computers. Tap **…** on a computer's card to rename or remove it. Each computer accepts one paired phone and one viewer at a time. A saved pairing survives disconnects and restarts. The computer still needs an active graphical login and either a running service or a foreground sharing session.

## Direct connections

**仅 P2P 直连** (Direct only) is on by default, including for existing pairings. If either device requires it, AfarDesk waits for a direct IP path before sending credentials, desktop frames or input. If that path fails, the session ends. Some firewalls and NATs prevent a direct connection.

- **On Linux**, stop the service or temporary share before changing **仅 P2P 直连**, then start sharing again.
- **On Android**, tap the shield **仅直连** or **允许中继** on the home screen, change the switch and tap **保存**. This setting applies to every saved computer.
- **During a session**, the Linux dashboard and the Android toolbar show **P2P 直连** (direct) or **中继连接** (relayed). Tap with two fingers or use Back to reveal the toolbar. Turn off direct-only on both devices to allow encrypted relay fallback. A direct path can still be used.

**Upgrading** keeps your pairing. Install the new APK over the existing app with the same signing key. Reopen the Linux dashboard and restart any running host after the session ends. Direct-only requires both updated clients. Keep the saved computer and its data.

## Build from source

```sh
git clone https://github.com/zhenhua-wang/AfarDesk.git
cd AfarDesk
```

### Linux

Install a C11 compiler, Rust 1.91 or newer with Cargo, Meson, Ninja and pkg-config. Use [rustup](https://rustup.rs/) if you also plan to build the Android client.

On Arch Linux, install the following packages in addition to Rust.

```sh
sudo pacman -S --needed base-devel meson ninja pkgconf gtk3 gtk-vnc libvncserver \
  libportal libei libx11 libxtst libxkbcommon libxkbcommon-x11 qrencode openssl \
  libjpeg-turbo xxhash gstreamer gst-plugins-base gst-plugins-good \
  gst-plugin-pipewire pipewire xdg-desktop-portal openssh
```

<details>
<summary>Dependencies for other distributions</summary>

Install development files for GTK 3.24, GLib 2.68+, gtk-vnc 2.0 ≥ 1.3, LibVNCServer, libportal ≥ 0.7, libqrencode, GStreamer App and Video, xxHash ≥ 0.8, OpenSSL ≥ 3, libjpeg-turbo ≥ 3, Xlib, X11-XCB, XTest, libxkbcommon and libxkbcommon-x11. The build uses `glib-compile-resources`. GdkPixbuf needs WebP and SVG support.

Install libsystemd development files for live connection status and the button that ends just the current session. Install libei ≥ 1.4 before configuring Meson to use the compositor's input devices when available.

</details>

- **Wayland** needs PipeWire and a desktop-specific portal backend that supports [ScreenCast](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html) for viewing and [RemoteDesktop](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.RemoteDesktop.html) for control.
- **X11** needs GStreamer's `ximagesrc` plugin and XTest for control.

```sh
meson setup build --buildtype=release
meson compile -C build
./build/afardesk
```

For subsequent builds, run `meson compile -C build`. Optional installation with `meson install -C build` adds both executables, the desktop launcher and a systemd user unit.

### Android

The client runs on Android 8.0 or later. Build on Linux with JDK 21, curl, sha256sum, the Android SDK and an NDK. The [build script](android/build.sh) defaults to `~/Android/Sdk`, platform `android-36.1`, Build Tools `36.0.0` and the newest installed NDK. Override these with `ANDROID_HOME`, `PLATFORM`, `BUILD_TOOLS` and `ANDROID_NDK_HOME`.

```sh
rustup target add aarch64-linux-android armv7-linux-androideabi x86_64-linux-android i686-linux-android
./android/build.sh
```

For just a 64-bit ARM phone, install only the `aarch64-linux-android` target and run `ABIS=arm64-v8a ./android/build.sh`. The script downloads and verifies ZXing Core, then builds `android/build/AfarDesk-debug.apk`.

**Keep your signing key private.** Back up `android/build/debug.keystore` before cleaning the build directory. To [update the app](https://developer.android.com/studio/publish/app-signing) and retain saved computers, install an APK signed with the same key over the existing installation. Use a separate release key for distribution.

## Android controls

The session opens in fullscreen. **Tap with two fingers or press Back** to show the toolbar. Tap **全屏** to hide it again. The keyboard is hidden in view-only sessions.

| Action | Gesture or button |
| --- | --- |
| Click or right-click | Tap the desktop or hold for half a second. Remote control must be enabled. |
| Scroll a page | In **适应** (Fit), swipe up or down with one finger over the window. After zooming or filling the screen, slide two fingers together vertically. |
| Zoom and pan | Pinch to zoom, then drag with one finger to pan. |
| Fit, fill or rotate | **适应** shows the whole desktop. **铺满** fills the screen. **横屏** and **竖屏** change orientation. |
| Type | Tap the remote text field, open the toolbar and tap **键盘**. |
| Disconnect | Tap **断开** and confirm. Moving the app fully into the background also ends the session. |

**直输** sends text as the phone's input method commits it. **整段** lets you edit locally and send with the blue arrow. Pasted line breaks become spaces. Use **回车** to press Enter. Swipe the shortcut row for Esc, Tab, arrows, Backspace, Delete, Home and End. Closing the keyboard clears unsent text.

By default, the host uses native text input when available and leaves the clipboard alone. On other desktops it simulates keystrokes. An application that ignores Ctrl+Shift+U may show hex digits such as `4e2d` instead of 中.

**If you see hex digits**, stop sharing and the service on the paired Linux computer. Under **允许远程控制**, enable **中文兼容输入** (Chinese input compatibility), then restart the service and reconnect. This requires keyboard access and, on Wayland, a libportal build with Clipboard support and a desktop that grants it. The phone shows a clipboard hint when the mode is available.

This option replaces the computer's clipboard with the **entire text commit** if it contains any non-ASCII character, then presses Ctrl+V. Clipboard history may retain the text. Avoid sensitive content and turn it off for applications that use another paste shortcut. AfarDesk does not read the computer's clipboard.

## Background service

The Linux dashboard shows the state of `afardesk.service`. Switching from temporary sharing to the service ends the current session. Reconnect from the phone. You can now close the dashboard. The service waits for authentication before capturing the screen and releases capture when the phone disconnects.

| Linux control | Effect |
| --- | --- |
| **临时共享屏幕** | Share while the window is open. Useful when the desktop cannot save permission. |
| **结束本次共享** | Disconnect the viewer and wait for the next connection. |
| **停止服务** | Stop accepting connections. Keep the pairing. |
| **登录时自动启动** | Start the service on future graphical logins. This switch is independent of the current session. |
| **解除配对** | Revoke the phone's credential. Stop sharing and the service first. |

<details>
<summary>Manage the service from a terminal</summary>

After pairing and saving permission, close any foreground sharing session. To start now and at login from a source build, run the following in the project root. Keep the build directory in place.

```sh
systemctl --user enable --now "$PWD/build/afardesk.service"
systemctl --user status afardesk.service
```

For an installed unit, use `systemctl --user enable --now afardesk.service`. To stop the service and turn off login startup, run `systemctl --user disable --now afardesk.service`. To run without systemd, use `./build/afardesk-host --service` in a terminal and press Ctrl+C to stop.

</details>

## Linux to Linux over SSH

Desktop-to-desktop access requires an SSH connection to the sharing computer. QR pairing and automatic relay discovery are currently available for Android connections only.

1. Verify the host fingerprint through a trusted channel and configure SSH key or agent authentication. From the viewing computer, check that `ssh -o BatchMode=yes -o StrictHostKeyChecking=yes user@host true` succeeds. An SSH config alias works too.
2. On the sharing computer, stop the phone service if it is running. Choose **连接方式 → 通过 SSH 共享** and click **开始 SSH 共享**. Share the eight-character session code privately.
3. On the viewing computer, click **SSH 连接**, enter `user@host` or the alias and the session code, then click **连接**.

The SSH server must allow forwarding to `127.0.0.1:5908`. Keep this VNC port private. The local VNC stream relies on SSH for transport encryption. For a shell, run `ssh user@host` in your system terminal. AfarDesk has no embedded terminal.

## Network and privacy

- **Automatic** uses [iroh](https://docs.iroh.computer/concepts/endpoints) and encrypted QUIC. The phone verifies the computer's public key from the QR code. Even in direct-only mode, discovery, connection setup and [NAT traversal](https://docs.iroh.computer/concepts/nat-traversal) can use public infrastructure. Discovery publishes the endpoint ID and relay location. [Public relays](https://docs.iroh.computer/concepts/relays) can observe metadata and are intended for development and testing.
- **Self-hosted relay** uses the [included TCP relay](relay/relay.py) and end-to-end TLS. This transport requires relay permission on both devices. To keep using an existing custom relay, disable direct-only on both devices. For a new pairing, select **自建中继** and enter `host:port`. The [deployment guide in Chinese](relay/README.md#自建服务器部署) covers changing transports, which requires a new pairing.
- **SSH only** starts with `AFARDESK_RELAY='' ./build/afardesk`. This avoids automatic discovery on launch. To preselect a private relay, set `AFARDESK_RELAY` to its `host:port` instead.

The QR invitation expires independently of the saved credential. Android protects the latter with Android Keystore. Linux stores pairing secrets in `$XDG_CONFIG_HOME/afardesk/phone.ini` (normally `~/.config/afardesk/phone.ini`). Never publish this file or a pairing QR code. If a phone is lost, revoke it on Linux. Removing a computer on Android only deletes the phone's copy.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| The phone cannot reconnect | Make sure the graphical session is logged in and the service is running. Check `systemctl --user status afardesk.service`. A saved pairing alone does not start sharing. |
| Direct connection unavailable | Update both clients and restart the host. Try another network that allows UDP. If direct-only is required, leave it on and keep the pairing. |
| Wayland prompts again after a monitor change | Select the display again. Pairing and screen permission are separate. Restoring control needs a compatible RemoteDesktop v2 backend and libportal with `xdp_portal_create_remote_desktop_session_full`. |
| Wayland reports no usable sharing modes | Check the desktop portal and PipeWire. See the [portal diagnostics](relay/README.md#wayland-扫码后无法共享). |
| Mouse works but keyboard access is missing | Update both clients. For a saved mouse-only grant, stop the service, click **更新授权** next to **允许远程控制** and approve the new grant. |
| The host was rebuilt but the old version is running | End the current session, then run `systemctl --user try-restart afardesk.service` to reload an active service. |

AfarDesk currently shares one screen stream at a fixed resolution. Restart sharing after a resolution change. Audio, file transfer, remote mouse dragging on Android and login-screen access are outside the current preview.

## Development

[Linux client and host](src/) · [Android client](android/) · [Rust transport](network/) · [Optional relay](relay/) · [Tests](tests/)

Run the local checks after building. Reconfigure Meson after the first Android build so it can find the ZXing jar.

```sh
meson setup --reconfigure build
meson test -C build --print-errorlogs
CARGO_TARGET_DIR="$PWD/build-net/target" cargo test --manifest-path network/Cargo.toml --release --locked
```

The suite uses Python 3, synthetic frames and local connections. GTK checks need `broadwayd`, GStreamer's `videotestsrc` and a free loopback port 5908. Additional checks use `dbus-run-session`, dbus-python, PyGObject, a JDK and libeis when available.

The optional [relay-only smoke test](network/src/tests.rs) uses temporary identities. It checks that direct-only opens no application stream and that a mutually allowed relay carries synthetic messages.

```sh
CARGO_TARGET_DIR="$PWD/build-net/target" cargo test --manifest-path network/Cargo.toml --release --locked relay_only -- --ignored
```

## License

[GNU General Public License v2.0 or later](LICENSE).
