# AfarDesk

[English](README.md) · **简体中文**

AfarDesk 是一款轻量、开源的 Linux 远程桌面应用，原生支持 Wayland 和 X11。

安卓手机扫码、两台 Linux 电脑交换一次性邀请码，配对后就能保存电脑并跨网络 P2P 直连。Linux 端可直接打开远程桌面或调用本机系统终端，无需填写 IP 地址或输入 SSH 命令。

<p align="center">
  <img src="docs/images/linux-zh.png" alt="Linux 端按访问方向分组的设备列表与本机服务开关" width="71%">
  <img src="docs/images/android-zh.png" alt="安卓端已保存同一台名为 Studio-Linux 的电脑" width="24%">
</p>

**开发预览版** · Linux 0.4.0 · Android 0.8 · [GPL-2.0-or-later](LICENSE)

[快速开始](#快速开始) · [电脑配对](#两台-linux-电脑直连) · [直连设置](#直连设置) · [从源码构建](#从源码构建) · [手机操作](#手机操作) · [后台服务](#后台服务) · [SSH 连接](#通过-ssh-连接两台-linux-电脑) · [常见问题](#常见问题)

## 快速开始

**界面语言** · 两端默认跟随系统首选语言。中文环境显示简体中文，其他语言环境显示英文。点 Linux 标题栏的 **中文** 或 **EN**，或点安卓首页右上角的地球图标，可以手动选择语言。每台设备单独记住选择，选 **跟随系统** 即可恢复自动切换。界面语言不影响远程输入和配对。

电脑之间连接请直接看[两台 Linux 电脑直连](#两台-linux-电脑直连)。使用手机连接时，先准备好 [Linux 程序和 Android 安装包](#从源码构建)。

1. 在项目根目录运行 `./build/afardesk`。首次启动会显示二维码。如果已有电脑配对记录，点 **添加设备 → 用手机连接本机**。二维码每两分钟刷新一次，请勿截图转发。
2. 在二维码旁点 **共享设置**。配对后可在手机一行点 **⋯ → 共享设置**。默认仅查看。需要鼠标和键盘时，打开 **允许远程控制**。希望下次自动恢复授权时，打开 **记住共享授权**。
3. **用手机扫码。** 安装 `android/build/AfarDesk-debug.apk`，点 **扫码添加电脑**，允许使用相机并扫描二维码。Wayland 下按系统提示选择显示器并批准共享。X11 会共享整个 X 屏幕。
4. 在电脑端打开 **本机服务 → 远程桌面** 开关。如果出现 **授权手机访问**，点击并确认。希望每次登录桌面时启动服务，可打开 **启动设置 → 登录后启动桌面服务**。以后在手机的 **我的电脑** 中点 **连接** 即可。

一部手机可以保存多台电脑，点电脑卡片上的 **…** 可重命名或移除。每台电脑目前只能配对一部手机。断开连接或重启不会删除配对。手机重连时，电脑需要已登录图形桌面，并且正在运行远程桌面服务或临时共享。

## 两台 Linux 电脑直连

两台电脑都[构建 Linux 版](#linux)，以普通用户运行 `./build/afardesk`，进入 **我的设备**。

1. **被控端**开启需要的服务，点 **添加设备 → 邀请电脑访问本机**。按需授予 **查看桌面**、**鼠标和键盘** 和 **终端访问**。键鼠控制需要同时允许查看桌面，终端可以单独授权。
2. **控制端**点 **添加设备 → 连接其他电脑**，粘贴通过可信渠道收到的一次性邀请码。邀请码两分钟内有效。核对两端的六位数字和拟授权的权限，一致后在被控端点 **确认授权**。
3. **下次连接**，在 **本机访问对方** 组中找到目标电脑，点 **查看桌面**、**控制桌面** 或 **打开终端**。只显示已获授权的操作。桌面按 F11 切换全屏，终端输入 `exit` 退出。被控端可以关闭 AfarDesk 窗口，服务会继续运行。

<p align="center"><img src="docs/images/computers-zh.png" alt="深色主题下的设备权限摘要、桌面和终端连接入口" width="760"></p>

**终端权限允许对方用你的 Linux 账号执行命令、读写文件。** 只授权给可信电脑。两端均需 `ssh-keygen`。控制端需安装 `ssh` 和终端模拟器，被控端需安装支持普通用户公钥登录的 [OpenSSH sshd](https://man.openbsd.org/sshd.8)。AfarDesk 在配对时保存 SSH 主机公钥，连接时按需在直连通道上启动独立的 SSH 进程。无需开启系统 SSH 服务、开放 22 端口或修改 `~/.ssh`。想指定终端可用 `TERMINAL=kitty ./build/afardesk`，只填写可执行文件名或路径。

终端服务设置了 [`NoNewPrivileges=yes`](https://man7.org/linux/man-pages/man5/systemd.exec.5.html)。依赖 setuid 提升权限的程序（如常见配置下的 `sudo`）在此终端中无法提权。

**开机后、登录桌面前使用终端**，在被控端开启 **远程终端** 后点 **启动设置 → 终端开机可用 → 设置**。确认后将为**整个账号**开启 [systemd 驻留](https://www.freedesktop.org/software/systemd/man/latest/loginctl.html)，该账号的其他用户服务也可以在开机时启动并在注销后继续运行。停止远程终端会保留账号驻留设置。网络、程序文件和主目录必须已可用。加密主目录可能需要先解锁。远程桌面仍要求登录图形环境，Wayland 可能要求重新选择显示器，电脑配对会保留。

**我的设备** 按访问方向分组，设备名下方显示权限摘要。点 **⋯** 可逐项查看桌面、键鼠和终端权限。互相访问需要分别授权。如果有同名电脑，移除前请核对访问方向和配对编号。

- **本机访问对方** 显示上次配对时对方授予本机的权限。**⋯ → 移除记录** 只删除本机保存的连接凭据。
- **对方访问本机** 显示本机授予手机或电脑的权限。**断开连接** 保留配对，**⋯ → 撤销授权** 会断开并撤销这条电脑授权。手机的 **等待授权** 表示已配对、尚未获得可恢复的共享授权。

本机可同时接受一个电脑桌面连接和一个终端连接。停止任一服务都会保留配对，另一项服务继续运行。

可用 `systemctl --user status afardesk.service afardesk-terminal.service` 查看两个服务的状态。从源码目录开启服务后，需保留构建目录。没有 systemd 时，可分别在终端运行 `./build/afardesk-host --desktop-service` 或 `./build/afardesk-host --terminal-service`，按 Ctrl+C 停止对应服务。

## 直连设置

配对的电脑之间始终只允许 P2P 直连。手机共享的 **仅 P2P 直连** 默认开启，已有配对也适用。只要任意一端开启，AfarDesk 就会等到建立直连后才传输配对凭据、画面和输入。直连失效时会断开。部分防火墙和 NAT 环境可能无法建立直连。

- **电脑端** 先停止后台服务或临时共享，在 **共享设置** 调整 **仅 P2P 直连** 后重新开启服务或共享。
- **安卓端** 点首页顶部的盾牌 **仅直连** 或 **允许中继**，调整开关后点 **保存**。此设置适用于手机上的所有电脑。
- **连接中** 电脑面板和手机工具栏会显示 **P2P 直连** 或 **中继连接**。手机全屏时双指轻点或按返回键显示工具栏。两端都关闭仅直连后才允许中继转发加密数据，能直连时仍可直连。

**升级保留已有配对。** 用同签名 APK 覆盖安装，保留应用数据。结束当前连接后重新打开电脑端，并重启正在运行的后台服务。默认直连模式要求两端均已升级，无需删除电脑或重新扫码。

**画面更新会自动调节。** 支持增量更新的客户端只接收变化区域，单个窗口上下滚动时也能复用原有画面。桌面静止时，主机会降低采集或检查频率。大面积画面同时变化时，手机可能收到完整的 JPEG，快速运动仍会占用较多带宽。Android 0.8 兼容旧主机，旧手机也可继续连接新版主机。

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

后续更新只需运行 `meson compile -C build`。如需安装到系统，运行 `meson install -C build`，会安装两个可执行程序、桌面启动项，以及远程桌面和远程终端各自的 systemd 用户服务文件。

### Android

支持 Android 8.0 及以上版本。在 Linux 上构建需要 JDK 21、curl、sha256sum、Android SDK 和 NDK。[构建脚本](android/build.sh) 默认使用 `~/Android/Sdk`、`android-36.1`、Build Tools `36.0.0` 和最新安装的 NDK。可通过 `ANDROID_HOME`、`PLATFORM`、`BUILD_TOOLS` 和 `ANDROID_NDK_HOME` 调整。

```sh
rustup target add aarch64-linux-android armv7-linux-androideabi x86_64-linux-android i686-linux-android
./android/build.sh
```

如果只为 64 位 ARM 手机构建，可以只安装 `aarch64-linux-android` 目标，再运行 `ABIS=arm64-v8a ./android/build.sh`。脚本会下载并校验 ZXing Core，生成 `android/build/AfarDesk-debug.apk`。

**请妥善保管签名密钥。** 清理构建目录前，先在仓库外备份 `android/build/debug.keystore`。[更新应用](https://developer.android.com/studio/publish/app-signing)时，用同一密钥签名的 APK 直接覆盖安装，保留已保存的电脑。正式发布请使用独立的发布密钥。

## 手机操作

每次连接成功后自动横屏并进入全屏。**双指轻点画面或按返回键** 显示工具栏，点 **竖屏** 可在本次连接中切换方向，点 **全屏** 再次隐藏工具栏。断开后恢复手机原来的旋转设置。仅查看模式下不显示键盘。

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

**远程桌面**（`afardesk.service`）在登录图形桌面后为已授权的手机和电脑提供桌面访问。从临时共享切换到后台服务时，当前手机连接会断开，在手机上重新连接即可。服务在设备通过验证后才开始采集画面，断开后释放屏幕资源。

**远程终端**（`afardesk-terminal.service`）只接受已获终端权限的电脑连接。开启时一并设置登录自启，停止时取消终端服务自启。需要在图形登录前使用终端，请看[两台 Linux 电脑直连](#两台-linux-电脑直连)。

| 电脑端操作 | 效果 |
| --- | --- |
| **临时共享屏幕** | 仅在窗口打开时共享。系统无法保存授权时也可以使用。 |
| **断开连接** | 结束当前会话，保留配对，允许重新连接。 |
| **本机服务** | 关闭 **远程桌面** 或 **远程终端** 开关可停止对应服务，保留配对记录。 |
| **启动设置 → 登录后启动桌面服务** | 控制以后登录图形桌面时是否自动启动远程桌面，切换开关不影响当前会话。 |
| **⋯ → 解除配对** | 停止手机共享或远程桌面服务，再从手机一行的菜单撤销配对凭据。 |

<details>
<summary>通过终端管理服务</summary>

配对并保存授权后，先结束临时共享。使用源码构建版本时，在项目根目录执行以下命令即可立即启动服务并设置登录自启。请保留构建目录。

```sh
systemctl --user enable --now "$PWD/build/afardesk.service"
systemctl --user status afardesk.service
```

已安装到系统时，可用 `systemctl --user enable --now afardesk.service`。如需停止服务并取消自启，运行 `systemctl --user disable --now afardesk.service`。没有 systemd 时，可在终端运行 `./build/afardesk-host --desktop-service`，按 Ctrl+C 停止。

</details>

## 通过 SSH 连接两台 Linux 电脑

如果已有可用的 SSH 连接，也可以通过原有的 **SSH 连接** 菜单临时共享桌面。[已配对的电脑](#两台-linux-电脑直连)可跳过本节。

1. 通过可信渠道核对被控电脑的 SSH 主机指纹，配置密钥或 SSH 代理。在控制端确认 `ssh -o BatchMode=yes -o StrictHostKeyChecking=yes user@host true` 可以成功执行。也可使用 SSH 配置中的主机别名。
2. 在被控电脑上，若远程桌面服务正在运行，先停止服务。选择 **共享设置 → 连接方式 → 通过 SSH 共享**，点击 **开始 SSH 共享**，通过私密渠道把 8 位会话码交给控制端。
3. 在控制端点击 **SSH 连接**，填入 `user@host` 或 SSH 别名和会话码，点击 **连接**。

此模式需要 SSH 服务端允许转发到 `127.0.0.1:5908`。本地 VNC 数据依靠 SSH 隧道加密，请勿对外开放该端口。

## 网络与隐私

- **配对的电脑**使用独立的 iroh 身份，桌面和终端数据只走直连。公共服务可协助发现设备和 [NAT 打洞](https://docs.iroh.computer/concepts/nat-traversal)。手机的中继选项不会影响电脑直连。请妥善保管 `$XDG_CONFIG_HOME/afardesk/computers/`，默认路径为 `~/.config/afardesk/computers/`，泄露密钥可能导致授权被冒用。电脑本身仍可能记录 Shell 历史和操作日志。
- **自动连接** 通过 [iroh](https://docs.iroh.computer/concepts/endpoints) 建立加密的 QUIC 连接。手机使用二维码中的公钥验证电脑。仅直连模式仍可使用公共服务完成设备发现、握手和 [NAT 打洞](https://docs.iroh.computer/concepts/nat-traversal)。发现服务会收到端点 ID 和中继位置，[公共中继](https://docs.iroh.computer/concepts/relays)可见连接元数据，面向开发与测试。
- **自建中继** 使用项目附带的 [TCP 中继](relay/relay.py) 和端到端 TLS。继续使用原有自建中继时，在两端关闭仅直连即可。新配对还需选择 **自建中继** 并填写 `主机:端口`。切换自动连接与自建中继需要重新配对，详见[部署指南](relay/README.md#可选的自建中继)。
- **仅使用 SSH** 时，运行 `AFARDESK_RELAY='' ./build/afardesk`，避免启动时连接公共发现服务。如需预选私有中继，将 `AFARDESK_RELAY` 设为对应的 `主机:端口`。

二维码过期不影响已保存的重连凭据。Android 使用 Android Keystore 保护凭据。Linux 将配对密钥保存在 `$XDG_CONFIG_HOME/afardesk/phone.ini`，默认路径为 `~/.config/afardesk/phone.ini`。请勿公开这个文件或配对二维码。手机丢失后，请在 Linux 端解除配对。手机端移除电脑只会删除本机记录。

## 常见问题

| 现象 | 处理方法 |
| --- | --- |
| Linux 界面的中文显示为方框 | AfarDesk 使用系统字体，Inter 为可选字体。请安装支持简体中文的字体，如 Noto Sans CJK SC 或思源黑体 CN，然后重新打开应用。 |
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

可用普通用户运行 `python3 tests/computers.py build/afardesk-host` 测试电脑配对和重连。该测试使用临时身份访问 iroh 公共开发网络，并使用 Xvfb、`setpriv` 和仅能执行 `tty` 的测试 OpenSSH 服务。建议将构建目录放在自己的主目录下，以满足 OpenSSH 文件权限检查。

可选的[公网中继测试](network/src/tests.rs)使用临时身份，验证仅直连时不会打开应用数据流，双方允许中继时可传输测试消息。

```sh
CARGO_TARGET_DIR="$PWD/build-net/target" cargo test --manifest-path network/Cargo.toml --release --locked relay_only -- --ignored
```

## 许可证

[GNU 通用公共许可证第 2 版或更高版本](LICENSE)。
