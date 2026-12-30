# AfarDesk

**English** · [简体中文](README.zh-CN.md)

A fast, lightweight, open-source remote desktop application for Linux, with native support for Wayland and X11.

Scan a QR code on Android or exchange a one-time invitation between two Linux computers. Save the computer once and reconnect across networks over a direct P2P path. On Linux, open the remote desktop or launch your system terminal without entering an IP address or an SSH command.

<p align="center">
  <img src="docs/images/linux-en.png" alt="AfarDesk on Linux with separate groups for outgoing and incoming access" width="71%">
  <img src="docs/images/android-en.png" alt="The same computer saved as Studio-Linux on Android" width="24%">
</p>

**Development preview** · Linux 0.4.0 · Android 0.8 · [GPL-2.0-or-later](LICENSE)

[Quick start](#quick-start) · [Computer pairing](#pair-two-linux-computers) · [Direct connections](#direct-connections) · [Build](#build-from-source) · [Android controls](#android-controls) · [Background service](#background-service) · [SSH](#linux-to-linux-over-ssh) · [Troubleshooting](#troubleshooting)

## Quick start

For two Linux computers, go to [computer pairing](#pair-two-linux-computers). For a phone, start with the [Linux build and Android APK](#build-from-source).

**Language** · Both apps follow the system’s primary language by default. Chinese locales use Simplified Chinese. All other locales use English. To override this, click **EN** or **中文** in the Linux title bar or tap the globe on the Android home screen. Each device remembers its choice. Select **Follow system** to switch back. This setting only changes the interface.

1. **On Linux**, run `./build/afardesk` from the project root. The first launch displays a QR code. If you already have paired computers, choose **Add device → Connect a phone to this computer**. Keep the code private. It refreshes every two minutes.
2. **Choose access before scanning.** Open **Sharing settings** beside the QR code. After pairing, use **⋯ → Sharing settings** on the phone row. Viewing is the default. Turn on **Allow remote control** for mouse and keyboard input. Enable **Remember permission** to ask the desktop to remember the grant.
3. **On Android**, install `android/build/AfarDesk-debug.apk`. Tap **Scan to add a computer**, allow camera access and scan the code. On Wayland, select a monitor and approve the system prompt. X11 shares the full X screen.
4. **For future connections**, turn on **Local services → Remote desktop** on Linux and click **Grant phone access** if shown. Enable **Startup settings → Start desktop on login** to start it on future graphical logins. On the phone, tap **Connect** under **My computers**.

One phone can save several computers. Tap **…** on a computer's card to rename or remove it. Each computer accepts one paired phone. A saved pairing survives disconnects and restarts. The phone needs the computer to have an active graphical login and either the remote desktop service or a foreground sharing session.

## Pair two Linux computers

Use the [Linux build](#linux) on both computers. Run `./build/afardesk` as your regular user and open **My devices**.

1. **On the host**, start the services you need and choose **Add device → Invite a computer to access this one**. Select desktop viewing, mouse and keyboard control, or terminal access. Control requires desktop viewing. You can grant terminal access independently.
2. **On the controller**, choose **Add device → Connect to another computer** and paste the invitation shared through a trusted channel. It works once and expires after two minutes. Verify that both screens show the same six digits and proposed permissions, then click **Grant access** on the host.
3. **Reconnect** under **Computers I can access**. Each row shows the actions granted during pairing. Choose **View**, **Control** or **Terminal**. Press F11 to toggle fullscreen or type `exit` to leave the shell. Closing the dashboard leaves the host service running.

<p align="center"><img src="docs/images/computers-en.png" alt="Dark theme with permission summaries and desktop and terminal actions" width="760"></p>

**Terminal access grants command execution and file access as your Linux user.** Grant it only to a trusted computer. Both computers need `ssh-keygen`. The controller needs `ssh` and a terminal emulator. The host needs [OpenSSH sshd](https://man.openbsd.org/sshd.8) with support for public-key login as an ordinary user. AfarDesk launches a per-connection server over the direct stream, pins the SSH host key during pairing and keeps keys separate from `~/.ssh`. Leave the system SSH service and TCP port 22 closed if you don't otherwise use them. To choose a terminal, run `TERMINAL=kitty ./build/afardesk` with a single executable name or path.

The terminal unit uses [`NoNewPrivileges=yes`](https://man7.org/linux/man-pages/man5/systemd.exec.5.html). Commands that rely on setuid to elevate privileges, including typical `sudo` installations, will not work in this shell.

**For access before graphical login**, enable **Remote terminal** and choose **Startup settings → Terminal at boot → Set up** on the host. This enables [systemd lingering](https://www.freedesktop.org/software/systemd/man/latest/loginctl.html) for the **whole user account**. Other user services can start at boot and continue after logout. Stopping the terminal service leaves account lingering unchanged. The network, executable and home directory must be available. An encrypted home may require unlocking first. The desktop still requires a graphical login. Wayland may ask you to select a monitor again without changing the computer pairing.

**My devices** groups pairings by direction. Each name has a short access summary. Click **⋯** to inspect desktop viewing, keyboard and mouse control, and terminal access separately. Two-way access requires separate grants. When names match, check the direction and pairing ID before removing a record.

- **Computers I can access** shows the access the other computer granted you at pairing time. **⋯ → Remove connection** removes the saved credentials from this computer only.
- **Access to this computer** shows what a phone or computer can do here. **Disconnect** ends a session and keeps the pairing. **⋯ → Revoke access** ends access and revokes that computer grant. A phone marked **Awaiting permission** is paired but still needs a restorable sharing grant.

The host accepts one computer desktop and one terminal at a time. Stopping either service preserves pairings and leaves the other service running.

Use `systemctl --user status afardesk.service afardesk-terminal.service` to check both units. Keep a source build in place while enabled. Without systemd, run `./build/afardesk-host --desktop-service` and/or `./build/afardesk-host --terminal-service` in separate terminals. Press Ctrl+C to stop either process.

## Direct connections

Paired computers always require a direct IP path. **Direct P2P only** is on by default for phones, including existing pairings. If either device requires it, AfarDesk waits for a direct path before sending credentials, desktop frames or input. If that path fails, the session ends. Some firewalls and NATs prevent a direct connection.

- **On Linux**, stop remote desktop or temporary sharing before changing **Sharing settings → Direct P2P only**, then start sharing again.
- **On Android**, tap the shield labeled **Direct only** or **Relay allowed** on the home screen, change the switch and tap **Save**. This setting applies to every saved computer.
- **During a session**, the Linux dashboard and the Android toolbar show **Direct P2P** or **Relayed**. Tap with two fingers or use Back to reveal the toolbar. Turn off direct-only on both devices to allow encrypted relay fallback. A direct path can still be used.

**Upgrading** keeps your pairing. Install the new APK over the existing app with the same signing key. Reopen the Linux dashboard and restart any running host after the session ends. Direct-only requires both updated clients. Keep the saved computer and its data.

**Screen updates** adjust automatically. Compatible viewers reuse the previous image during vertical scrolling, even inside a single window. A still desktop needs fewer capture checks. When much of the screen changes at once, the phone may receive a full JPEG, so fast motion can still use substantial bandwidth. Android 0.8 works with older hosts, and older phones can still connect to an updated host.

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

For subsequent builds, run `meson compile -C build`. Optional installation with `meson install -C build` adds both executables, the desktop launcher and separate systemd user units for remote desktop and remote terminal.

### Android

The client runs on Android 8.0 or later. Build on Linux with JDK 21, curl, sha256sum, the Android SDK and an NDK. The [build script](android/build.sh) defaults to `~/Android/Sdk`, platform `android-36.1`, Build Tools `36.0.0` and the newest installed NDK. Override these with `ANDROID_HOME`, `PLATFORM`, `BUILD_TOOLS` and `ANDROID_NDK_HOME`.

```sh
rustup target add aarch64-linux-android armv7-linux-androideabi x86_64-linux-android i686-linux-android
./android/build.sh
```

For just a 64-bit ARM phone, install only the `aarch64-linux-android` target and run `ABIS=arm64-v8a ./android/build.sh`. The script downloads and verifies ZXing Core, then builds `android/build/AfarDesk-debug.apk`.

**Keep your signing key private.** Back up `android/build/debug.keystore` before cleaning the build directory. To [update the app](https://developer.android.com/studio/publish/app-signing) and retain saved computers, install an APK signed with the same key over the existing installation. Use a separate release key for distribution.

## Android controls

Each connection opens the desktop in landscape and full screen. **Tap with two fingers or press Back** to show the toolbar. You can switch to **Portrait** for the current session. Tap **Full screen** to hide the toolbar again. Disconnecting restores the phone’s usual rotation settings. The keyboard is hidden in view-only sessions.

| Action | Gesture or button |
| --- | --- |
| Click or right-click | Tap the desktop or hold for half a second. Remote control must be enabled. |
| Scroll a page | In **Fit**, swipe up or down with one finger over the window. After zooming or filling the screen, slide two fingers together vertically. |
| Zoom and pan | Pinch to zoom, then drag with one finger to pan. |
| Fit, fill or rotate | **Fit** shows the whole desktop. **Fill** fills the screen. **Landscape** and **Portrait** change orientation. |
| Type | Tap the remote text field, open the toolbar and tap **Keyboard**. |
| Disconnect | Tap **End** and confirm. Moving the app fully into the background also ends the session. |

**Live** sends text as the phone's input method commits it. **Draft** lets you edit locally and send with the blue arrow. Pasted line breaks become spaces. Use **Enter** to press Enter. Swipe the shortcut row for Esc, Tab, arrows, Backspace, Delete, Home and End. Closing the keyboard clears unsent text.

By default, the host uses native text input when available and leaves the clipboard alone. On other desktops it simulates keystrokes. An application that ignores Ctrl+Shift+U may show hex digits such as `4e2d` instead of 中.

**If you see hex digits**, stop sharing and the service on the paired Linux computer. Under **Allow remote control**, enable **Chinese input via paste**, then restart the service and reconnect. This requires keyboard access and, on Wayland, a libportal build with Clipboard support and a desktop that grants it. The phone shows a clipboard hint when the mode is available.

This option replaces the computer's clipboard with the **entire text commit** if it contains any non-ASCII character, then presses Ctrl+V. Clipboard history may retain the text. Avoid sensitive content and turn it off for applications that use another paste shortcut. AfarDesk does not read the computer's clipboard.

## Background service

**Remote desktop** (`afardesk.service`) serves the graphical desktop to authorized phones and computers after graphical login. Switching from temporary phone sharing to the service ends the current phone session. Reconnect from the phone. The service only captures the screen after authentication and releases capture on disconnect.

**Remote terminal** (`afardesk-terminal.service`) only accepts shell connections from authorized computers. Enabling it also starts it on future user logins. Stopping it disables this automatic startup. For access before graphical login, see [computer pairing](#pair-two-linux-computers).

| Linux control | Effect |
| --- | --- |
| **Share temporarily** | Share while the window is open. Useful when the desktop cannot save permission. |
| **Disconnect** | End the current session and keep the pairing available for reconnection. |
| **Local services** | Switch off **Remote desktop** or **Remote terminal** to stop that service and keep the pairings. |
| **Startup settings → Start desktop on login** | Start the desktop service on future graphical logins. This switch is independent of the current session. |
| **⋯ → Unpair** | Stop phone sharing or the desktop service, then use this action on the phone row to revoke its credential. |

<details>
<summary>Manage the service from a terminal</summary>

After pairing and saving permission, close any foreground sharing session. To start now and at login from a source build, run the following in the project root. Keep the build directory in place.

```sh
systemctl --user enable --now "$PWD/build/afardesk.service"
systemctl --user status afardesk.service
```

For an installed unit, use `systemctl --user enable --now afardesk.service`. To stop the service and turn off login startup, run `systemctl --user disable --now afardesk.service`. To run without systemd, use `./build/afardesk-host --desktop-service` in a terminal and press Ctrl+C to stop.

</details>

## Linux to Linux over SSH

If you already have a working SSH connection, you can share a temporary desktop using the **SSH** menu. [Paired computers](#pair-two-linux-computers) can skip these steps.

1. Verify the host fingerprint through a trusted channel and configure SSH key or agent authentication. From the viewing computer, check that `ssh -o BatchMode=yes -o StrictHostKeyChecking=yes user@host true` succeeds. An SSH config alias works too.
2. On the sharing computer, stop the desktop service if it is running. Choose **Sharing settings → Connection → Share over SSH** and click **Start SSH sharing**. Share the eight-character session code privately.
3. On the viewing computer, click **SSH**, enter `user@host` or the alias and the session code, then click **Connect**.

The SSH server for this mode must allow forwarding to `127.0.0.1:5908`. Keep this VNC port private. The local VNC stream relies on SSH for transport encryption.

## Network and privacy

- **Paired computers** use separate iroh identities and a direct-only stream for the desktop and terminal. Public infrastructure can assist with discovery and [NAT traversal](https://docs.iroh.computer/concepts/nat-traversal). The phone relay setting has no effect on these streams. Keep `$XDG_CONFIG_HOME/afardesk/computers/` (normally `~/.config/afardesk/computers/`) private. Anyone with its secrets may be able to reuse your grants. Shell history and activity on either endpoint may be recorded locally.

- **Automatic** uses [iroh](https://docs.iroh.computer/concepts/endpoints) and encrypted QUIC. The phone verifies the computer's public key from the QR code. Even in direct-only mode, discovery, connection setup and [NAT traversal](https://docs.iroh.computer/concepts/nat-traversal) can use public infrastructure. Discovery publishes the endpoint ID and relay location. [Public relays](https://docs.iroh.computer/concepts/relays) can observe metadata and are intended for development and testing.
- **Self-hosted relay** uses the [included TCP relay](relay/relay.py) and end-to-end TLS. This transport requires relay permission on both devices. To keep using an existing custom relay, disable direct-only on both devices. For a new pairing, select **Custom relay** and enter `host:port`. The [deployment guide in Chinese](relay/README.md#自建服务器部署) covers changing transports, which requires a new pairing.
- **SSH only** starts with `AFARDESK_RELAY='' ./build/afardesk`. This avoids automatic discovery on launch. To preselect a private relay, set `AFARDESK_RELAY` to its `host:port` instead.

The QR invitation expires independently of the saved credential. Android protects the latter with Android Keystore. Linux stores pairing secrets in `$XDG_CONFIG_HOME/afardesk/phone.ini` (normally `~/.config/afardesk/phone.ini`). Never publish this file or a pairing QR code. If a phone is lost, revoke it on Linux. Removing a computer on Android only deletes the phone's copy.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| Chinese characters appear as boxes on Linux | AfarDesk uses system fonts. Inter is optional. Install a font with Simplified Chinese coverage, such as Noto Sans CJK SC or Source Han Sans CN, and reopen the app. |
| The phone cannot reconnect | Make sure the graphical session is logged in and the service is running. Check `systemctl --user status afardesk.service`. A saved pairing alone does not start sharing. |
| Direct connection unavailable | Update both clients and restart the host. Try another network that allows UDP. If direct-only is required, leave it on and keep the pairing. |
| Wayland prompts again after a monitor change | Select the display again. Pairing and screen permission are separate. Restoring control needs a compatible RemoteDesktop v2 backend and libportal with `xdp_portal_create_remote_desktop_session_full`. |
| Wayland reports no usable sharing modes | Check the desktop portal and PipeWire. See the [portal diagnostics](relay/README.md#wayland-扫码后无法共享). |
| Mouse works but keyboard access is missing | Update both clients. For a saved mouse-only grant, stop the service, click **Renew** next to **Allow remote control** and approve the new grant. |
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

Run `python3 tests/computers.py build/afardesk-host` as a regular user for an optional end-to-end test. It uses temporary identities on the public iroh development network, Xvfb, `setpriv` and a test OpenSSH server restricted to `tty`. Use a user-owned build directory under your home for OpenSSH file permission checks.

The optional [relay-only smoke test](network/src/tests.rs) uses temporary identities. It checks that direct-only opens no application stream and that a mutually allowed relay carries synthetic messages.

```sh
CARGO_TARGET_DIR="$PWD/build-net/target" cargo test --manifest-path network/Cargo.toml --release --locked relay_only -- --ignored
```

## License

[GNU General Public License v2.0 or later](LICENSE).
