# AfarDesk

[English](README.md) · **简体中文**

AfarDesk 是一款轻量、开源的 Linux 远程桌面应用，原生支持 Wayland 和 X11。

用安卓手机扫码一次，就能保存一台 Linux 电脑。之后可以跨网络 P2P 直连，无需填写 IP 地址、配置 VPN 或设置端口转发。两台 Linux 电脑之间也可以通过 SSH 访问图形桌面。

<p align="center">
  <img src="docs/images/linux.png" alt="Linux 端已配对手机，后台服务正在运行" width="71%">
  <img src="docs/images/android.png" alt="安卓端已保存同一台名为 Studio-Linux 的电脑" width="24%">
</p>

**开发预览版** · Linux 0.4.0 · Android 0.7 · [GPL-2.0-or-later](LICENSE)

[快速开始](#快速开始) · [直连设置](#直连设置) · [从源码构建](#从源码构建) · [手机操作](#手机操作) · [后台服务](#后台服务) · [SSH 连接](#通过-ssh-连接两台-linux-电脑) · [常见问题](#常见问题)

## 快速开始

先准备好 [Linux 程序和 Android 安装包](#从源码构建)。当前界面使用简体中文。

1. **打开电脑端。** 在项目根目录运行 `./build/afardesk`。默认使用 **自动连接**，尚未配对的电脑会显示二维码。二维码每两分钟刷新一次，请勿截图转发。
2. **扫码前选择权限。** 默认仅查看。需要使用鼠标和键盘时，打开 **允许远程控制**。希望下次自动恢复权限时，打开 **记住共享授权**。
3. **用手机扫码。** 安装 `android/build/AfarDesk-debug.apk`，点 **扫码添加电脑**，允许使用相机并扫描二维码。Wayland 下按系统提示选择显示器并批准共享。X11 会共享整个 X 屏幕。
4. **开启后台服务。** 在电脑端点 **开启服务** 或 **授权并开启**。如果希望每次登录桌面时都启动服务，再打开 **登录时自动启动**。以后在手机的 **我的电脑** 中点 **连接** 即可。

一部手机可以保存多台电脑，点电脑卡片上的 **…** 可重命名或移除。每台电脑目前只能配对一部手机，同时只接受一个查看端。断开连接或重启不会删除配对。重连时，电脑需要已登录图形桌面，并且正在运行后台服务或临时共享。

## 直连设置

**仅 P2P 直连** 默认开启，已有配对也适用。只要任意一端开启，AfarDesk 就会等到建立直连后才传输配对凭据、画面和输入。直连失效时会断开。部分防火墙和 NAT 环境可能无法建立直连。

- **电脑端** 先停止后台服务或临时共享，调整 **仅 P2P 直连** 后重新开启服务或共享。
- **安卓端** 点首页顶部的盾牌 **仅直连** 或 **允许中继**，调整开关后点 **保存**。此设置适用于手机上的所有电脑。
- **连接中** 电脑面板和手机工具栏会显示 **P2P 直连** 或 **中继连接**。手机全屏时双指轻点或按返回键显示工具栏。两端都关闭仅直连后才允许中继转发加密数据，能直连时仍可直连。

**升级保留已有配对。** 用同签名 APK 覆盖安装，保留应用数据。结束当前连接后重新打开电脑端，并重启正在运行的后台服务。默认直连模式要求两端均已升级，无需删除电脑或重新扫码。

## 从源码构建

```sh
git clone https://github.com/zhenhua-wang/AfarDesk.git
cd AfarDesk
```

### Linux

需要 C11 编译器、Rust 1.91 或更高版本、Cargo、Meson、Ninja 和 pkg-config。如果还要构建安卓端，建议通过 [rustup](https://rustup.rs/) 安装 Rust。

在 Arch Linux 上，除了 Rust，还需要安装以下软件包。

```sh
sudo pacman -S --needed base-devel meson ninja pkgconf gtk3 gtk-vnc libvncserver \
  libportal libei libx11 libxtst libxkbcommon libxkbcommon-x11 qrencode openssl \
  libjpeg-turbo xxhash gstreamer gst-plugins-base gst-plugins-good \
  gst-plugin-pipewire pipewire xdg-desktop-portal openssh
```

<details>
<summary>其他发行版的依赖清单</summary>

安装 GTK 3.24、GLib 2.68+、gtk-vnc 2.0 ≥ 1.3、LibVNCServer、libportal ≥ 0.7、libqrencode、GStreamer App 和 Video、xxHash ≥ 0.8、OpenSSL ≥ 3、libjpeg-turbo ≥ 3、Xlib、X11-XCB、XTest、libxkbcommon 和 libxkbcommon-x11 的开发包。编译界面需要 `glib-compile-resources`，GdkPixbuf 需要支持 WebP 和 SVG。

如需实时查看手机连接状态和单独结束当前会话，请安装 libsystemd 开发包。在配置 Meson 前安装 libei ≥ 1.4，可以在受支持的 Wayland 桌面上使用合成器提供的输入设备。

</details>

- **Wayland** 需要 PipeWire 和与桌面环境匹配的系统门户后端。查看画面需要 [ScreenCast](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html)，远程控制还需要 [RemoteDesktop](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.RemoteDesktop.html)。
- **X11** 需要 GStreamer 的 `ximagesrc` 插件，远程控制还需要 XTest。

```sh
meson setup build --buildtype=release
meson compile -C build
./build/afardesk
```

后续更新只需运行 `meson compile -C build`。如需安装到系统，运行 `meson install -C build`，会安装两个可执行程序、桌面启动项和 systemd 用户服务文件。

### Android

支持 Android 8.0 及以上版本。在 Linux 上构建需要 JDK 21、curl、sha256sum、Android SDK 和 NDK。[构建脚本](android/build.sh) 默认使用 `~/Android/Sdk`、`android-36.1`、Build Tools `36.0.0` 和最新安装的 NDK。可通过 `ANDROID_HOME`、`PLATFORM`、`BUILD_TOOLS` 和 `ANDROID_NDK_HOME` 调整。

```sh
rustup target add aarch64-linux-android armv7-linux-androideabi x86_64-linux-android i686-linux-android
./android/build.sh
```

如果只为 64 位 ARM 手机构建，可以只安装 `aarch64-linux-android` 目标，再运行 `ABIS=arm64-v8a ./android/build.sh`。脚本会下载并校验 ZXing Core，生成 `android/build/AfarDesk-debug.apk`。

**请妥善保管签名密钥。** 清理构建目录前，先在仓库外备份 `android/build/debug.keystore`。[更新应用](https://developer.android.com/studio/publish/app-signing)时，用同一密钥签名的 APK 直接覆盖安装，保留已保存的电脑。正式发布请使用独立的发布密钥。

## 手机操作

连接后自动进入全屏。**双指轻点画面或按返回键** 显示工具栏，点 **全屏** 再次隐藏。仅查看模式下不显示键盘。

| 操作 | 手势或按钮 |
| --- | --- |
| 鼠标左键或右键 | 开启远程控制后，轻点发送左键，长按半秒发送右键。 |
| 上下滚动页面 | **适应** 模式下，在要滚动的窗口上单指上下滑动。放大或铺满后，双指同时上下滑动。 |
| 缩放与平移 | 双指捏合缩放，放大后单指拖动画面。 |
| 调整显示 | **适应** 显示完整桌面，**铺满** 填满屏幕。点 **横屏** 或 **竖屏** 切换方向。 |
| 输入文字 | 轻点远程输入框，打开工具栏，点 **键盘**。 |
| 断开连接 | 点 **断开** 并确认。应用完全退到后台时也会结束连接。 |

**直输** 会在手机输入法确认文字后发送。点 **直输** 切换到 **整段**，可以先在手机上编辑，再点蓝色箭头发送。粘贴的换行会变成空格，提交时单独点 **回车**。横向滑动快捷栏可找到 Esc、Tab、方向键、退格、Del、Home 和 End。收起键盘会清空未发送的内容。

默认优先使用系统原生文字输入，不改动剪贴板。系统不支持时，电脑会模拟按键。部分应用不识别 Ctrl+Shift+U，可能把“中”显示成 `4e2d`。

**如果中文显示为编码**，在已配对的 Linux 电脑上结束共享并停止服务。在 **允许远程控制** 下方打开 **中文兼容输入**，再开启服务并重新连接。此功能需要键盘权限，Wayland 还需要支持 Clipboard 的 libportal 和桌面门户授权。可用时，手机键盘会显示剪贴板提示。

开启后，只要一次提交的文字包含中文、表情等非 ASCII 字符，**这次提交的全部文字就会覆盖电脑剪贴板**，再由 Ctrl+V 粘贴。剪贴板历史可能保留文字，请避免输入敏感内容。使用其他粘贴快捷键的应用请关闭此选项。AfarDesk 不读取电脑剪贴板内容。

## 后台服务

Linux 窗口会显示 `afardesk.service` 的运行状态。从临时共享切换到后台服务时，当前连接会断开，在手机上重新连接即可。服务开启后可以关闭窗口，已配对的手机仍能连接。服务会在手机通过验证后才开始采集画面，断开后释放屏幕资源。

| 电脑端操作 | 效果 |
| --- | --- |
| **临时共享屏幕** | 仅在窗口打开时共享。系统无法保存授权时也可以使用。 |
| **结束本次共享** | 断开当前连接，继续等待已配对的手机重连。 |
| **停止服务** | 停止接收连接，保留配对记录。 |
| **登录时自动启动** | 控制以后登录图形桌面时是否启动服务，切换开关不影响当前会话。 |
| **解除配对** | 撤销手机的重连凭据。操作前先结束共享并停止服务。 |

<details>
<summary>通过终端管理服务</summary>

配对并保存授权后，先结束临时共享。使用源码构建版本时，在项目根目录执行以下命令即可立即启动服务并设置登录自启。请保留构建目录。

```sh
systemctl --user enable --now "$PWD/build/afardesk.service"
systemctl --user status afardesk.service
```

已安装到系统时，可用 `systemctl --user enable --now afardesk.service`。如需停止服务并取消自启，运行 `systemctl --user disable --now afardesk.service`。没有 systemd 时，可在终端运行 `./build/afardesk-host --service`，按 Ctrl+C 停止。

</details>

## 通过 SSH 连接两台 Linux 电脑

电脑之间访问图形桌面，需要控制端能通过 SSH 登录被控端。目前扫码保存设备和自动中继仅用于安卓手机连接电脑。

1. 通过可信渠道核对被控电脑的 SSH 主机指纹，配置密钥或 SSH 代理。在控制端确认 `ssh -o BatchMode=yes -o StrictHostKeyChecking=yes user@host true` 可以成功执行。也可使用 SSH 配置中的主机别名。
2. 在被控电脑上，若手机后台服务正在运行，先停止服务。选择 **连接方式 → 通过 SSH 共享**，点击 **开始 SSH 共享**，通过私密渠道把 8 位会话码交给控制端。
3. 在控制端点击 **SSH 连接**，填入 `user@host` 或 SSH 别名和会话码，点击 **连接**。

SSH 服务端需要允许转发到 `127.0.0.1:5908`。本地 VNC 数据依靠 SSH 隧道加密，请勿对外开放该端口。只需要命令行时，在系统终端运行 `ssh user@host` 即可。AfarDesk 当前没有内置终端。

## 网络与隐私

- **自动连接** 通过 [iroh](https://docs.iroh.computer/concepts/endpoints) 建立加密的 QUIC 连接。手机使用二维码中的公钥验证电脑。仅直连模式仍可使用公共服务完成设备发现、握手和 [NAT 打洞](https://docs.iroh.computer/concepts/nat-traversal)。发现服务会收到端点 ID 和中继位置，[公共中继](https://docs.iroh.computer/concepts/relays)可见连接元数据，面向开发与测试。
- **自建中继** 使用项目附带的 [TCP 中继](relay/relay.py) 和端到端 TLS。继续使用原有自建中继时，在两端关闭仅直连即可。新配对还需选择 **自建中继** 并填写 `主机:端口`。切换自动连接与自建中继需要重新配对，详见[部署指南](relay/README.md#可选的自建中继)。
- **仅使用 SSH** 时，运行 `AFARDESK_RELAY='' ./build/afardesk`，避免启动时连接公共发现服务。如需预选私有中继，将 `AFARDESK_RELAY` 设为对应的 `主机:端口`。

二维码过期不影响已保存的重连凭据。Android 使用 Android Keystore 保护凭据。Linux 将配对密钥保存在 `$XDG_CONFIG_HOME/afardesk/phone.ini`，默认路径为 `~/.config/afardesk/phone.ini`。请勿公开这个文件或配对二维码。手机丢失后，请在 Linux 端解除配对。手机端移除电脑只会删除本机记录。

## 常见问题

| 现象 | 处理方法 |
| --- | --- |
| 已配对的手机无法重连 | 确认电脑已登录图形桌面并开启服务。可用 `systemctl --user status afardesk.service` 查看状态。仅保存配对不会自动开启共享。 |
| 更换显示器后 Wayland 再次询问 | 重新选择屏幕即可。配对与屏幕授权相互独立。恢复远程控制需要兼容的 RemoteDesktop v2 后端，以及支持 `xdp_portal_create_remote_desktop_session_full` 的 libportal。 |
| 提示直连不可用 | 更新两端并重启电脑后台服务，尝试允许 UDP 的网络。需要仅直连时保持开关开启，保留配对即可。 |
| Wayland 提示没有可用的共享模式 | 检查桌面门户与 PipeWire，详见[门户诊断步骤](relay/README.md#wayland-扫码后无法共享)。 |
| 鼠标可用但没有键盘权限 | 先更新两端。如果旧授权只允许鼠标，停止服务后点击 **允许远程控制** 旁的 **更新授权**，按系统提示重新授权。 |
| 更新电脑程序后服务仍是旧版 | 结束当前共享，再用 `systemctl --user try-restart afardesk.service` 重启正在运行的服务。 |

目前一次只共享一个固定分辨率的画面，分辨率改变后需重新开始共享。当前预览版暂不支持音频、文件传输、手机端远程鼠标拖拽或登录界面访问。

## 开发与测试

[Linux 客户端和主机程序](src/) · [Android 客户端](android/) · [Rust 网络模块](network/) · [可选中继](relay/) · [测试](tests/)

构建完成后可以运行本地测试。首次构建安卓端后，请重新配置 Meson，让它找到 ZXing 的 jar 文件。

```sh
meson setup --reconfigure build
meson test -C build --print-errorlogs
CARGO_TARGET_DIR="$PWD/build-net/target" cargo test --manifest-path network/Cargo.toml --release --locked
```

测试使用 Python 3、合成画面和本机连接。GTK 测试需要 `broadwayd`、GStreamer 的 `videotestsrc` 和空闲的本机 5908 端口。其他测试会按需使用 `dbus-run-session`、dbus-python、PyGObject、JDK 和 libeis。

可选的[公网中继测试](network/src/tests.rs)使用临时身份，验证仅直连时不会打开应用数据流，双方允许中继时可传输测试消息。

```sh
CARGO_TARGET_DIR="$PWD/build-net/target" cargo test --manifest-path network/Cargo.toml --release --locked relay_only -- --ignored
```

## 许可证

[GNU 通用公共许可证第 2 版或更高版本](LICENSE)。
