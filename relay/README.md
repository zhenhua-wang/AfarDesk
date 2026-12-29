# AfarDesk 手机跨网连接

## 打开即扫码

推荐使用最新构建的 Linux 0.4.0 和 Android 0.7。自动模式无需填写地址、搭建服务器或接入同一局域网。升级手机端时用相同签名的 APK 直接覆盖安装，卸载会清除已保存的电脑。

1. 在 Linux 电脑的项目目录运行 `./build/afardesk`。未配对时窗口会自动显示二维码。此时不会采集屏幕。二维码每两分钟更新一次，切勿拍照转发，点击 **取消配对** 可立即取消。
2. 默认仅查看。若要用手机控制鼠标和键盘，扫码前打开 **允许远程控制**。打开 **记住共享授权** 可让系统保存选择的权限。
3. 安装 `android/build/AfarDesk-debug.apk`（Android 8.0 及以上）。打开 AfarDesk，点“扫码添加电脑”，允许使用相机，扫描电脑上的二维码。手机通过验证后，Wayland 可能要求在电脑上选择显示器并批准共享。X11 会直接共享整个桌面。
4. 配对成功后，手机将电脑按主机名保存到“我的电脑”。以后点“连接”即可，无需扫码或打开相机。电脑端可以选择 **开启服务** 或 **临时共享屏幕**。

手机可以保存多台电脑，最近连接的电脑排在最前。点卡片上的 **…** 可重命名或移除。

## 安卓全屏和手势

看到远程画面后会自动进入全屏。默认按原比例显示完整桌面，手机和电脑屏幕比例不同时边缘会留黑。

- 双指轻点画面或按系统返回键显示工具栏。仅查看时，单指轻点也可以。点 **全屏** 再次隐藏工具栏。
- 点 **横屏** 或 **竖屏** 旋转画面。点 **铺满** 填满屏幕，超出的边缘可通过拖动查看。点 **适应** 恢复完整画面。
- 双指捏合缩放，放大后单指拖动画面。电脑允许控制时，轻点发送鼠标左键，长按半秒发送右键。暂不支持远程鼠标拖拽。
- 在要滚动的窗口内上下滑动。适应模式可以用单指，放大或铺满后用双指同时滑动。需要电脑端和手机端都支持滚轮。
- 点 **断开** 或在工具栏可见时按返回键，再确认 **断开连接**。应用完全退到后台也会断开连接，配对记录会保留。

安卓端没有常驻服务。断开手机连接会保留配对，电脑端是否继续等待连接由后台服务和临时共享状态决定。

### 使用手机键盘

轻点远程画面上的输入框，双指轻点或按返回键显示工具栏，再点 **键盘**。默认 **直输** 在输入法确认文字后发送，拼音选词留在手机上。点 **直输** 切换到 **整段**，可以先编辑，再点蓝色箭头发送。收起键盘会清空未发送的内容。

发送文字不会自动按回车，粘贴的换行会转为空格。需要提交时点快捷栏的 **回车**。横向滑动快捷栏可以找到方向键、退格、Esc、Tab、Del、Home 和 End。默认不改动剪贴板。若中文显示为十六进制数字，可在电脑端开启[中文兼容输入](../README.zh-CN.md#手机操作)。此选项会覆盖电脑剪贴板，请避免输入敏感内容。

仅查看模式不显示键盘。升级后若提示电脑尚未授权键盘，在电脑端停止后台服务，点 **允许远程控制** 旁的 **更新授权**，按系统提示允许鼠标和键盘。授权成功后服务会重新开启，手机重连即可，无需重新扫码。临时共享没有保存授权时，停止并重新共享即可再次申请。

手机可以在接收或解码画面时发送点击和按键。Wayland 电脑建议在配置 Meson 前安装 libei 1.4 或更高版本。桌面支持 [EIS](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.RemoteDesktop.html#org-freedesktop-portal-remotedesktop-connecttoeis) 且能匹配所选显示器时，AfarDesk 会等桌面处理鼠标移动指令后再按键。旧版接口会为窗口切换焦点留出短暂间隔。更新电脑端后，正在运行的服务需要重启才能加载新版本。

### 两台 Linux 电脑互连

图形桌面连接使用 SSH 隧道。先确认控制端能通过 SSH 密钥登录被控端并已核对主机指纹。被控端选 **连接方式 → 通过 SSH 共享**，点 **开始 SSH 共享**。控制端点 **SSH 连接**，填入 `用户名@主机` 或 SSH 别名和被控端显示的 8 位会话码。只需要命令行时，在系统终端执行 `ssh 用户名@主机` 即可。电脑之间需要可达的 SSH 服务，手机自动连接的中继和保存配对功能目前仅用于安卓连接电脑。

### 仅 P2P 直连与连接状态

电脑端和手机端默认都开启 **仅 P2P 直连**，已有配对缺少该设置时也会默认开启。旧版需同时更新两端，手机使用同签名 APK 覆盖安装，电脑结束会话后运行 `systemctl --user try-restart afardesk.service` 加载新版。不用删除配对。

电脑上先停止服务或临时共享，调整 **仅 P2P 直连** 后重新开启。手机点首页的盾牌，调整开关后点 **保存**，设置对手机上的所有电脑生效。只有两端都关闭，才允许自动连接通过中继传输加密数据。命令行启动临时共享时，`--relay auto` 默认仅直连，`--relay auto --allow-relay` 允许备用中继。自建中继也需要明确添加 `--allow-relay`。`--service` 读取电脑端保存的设置。

电脑面板和手机工具栏显示当前实际路径 **P2P 直连** 或 **中继连接**。手机全屏时，路径变化会短暂显示提示。双指轻点或按返回键可查看当前状态。

### 自动连接如何工作

**连接方式 → 自动连接** 是默认设置。电脑和手机通过 [iroh](https://docs.iroh.computer/add-a-relay) 的公共测试网络建立端到端加密连接，默认允许公共服务参与发现、握手和打洞。仅直连时，双方都将应用数据流绑定到选中的 IP 路径。若无法直连或原路径不可用，连接会结束，配对凭据、画面和操作不会转由中继传输。手机使用扫码取得的电脑公钥验证对端。一次性邀请和长期重连凭据相互独立。

自动模式会向 iroh 的发现服务发布随机生成的电脑公钥及中继位置。公共服务可看到连接的 IP、时间等元数据。二维码中的邀请密钥和重连凭据不会发布到发现服务。公共中继面向开发测试，有速率限制和可用性限制。需要自行管理流量或服务时可选用自建中继。

### 电脑端管理后台服务

在项目目录运行 `./build/afardesk`。右上角的 **后台服务** 会查询当前用户的服务状态，旁边的刷新按钮可以重新检测。已停止的服务会保持关闭。首次使用先扫码配对。

- **开启服务** 让这台电脑在后台等待已配对的手机。关闭窗口后仍可连接。若按钮显示 **授权并开启**，先选择是否允许远程控制，再按提示保存一次共享授权。切换到后台服务会结束当前临时共享，在手机点 **连接** 即可重新进入。
- **登录时自动启动** 独立控制以后登录图形桌面时是否开启后台服务。改变这个开关不会中断当前连接。
- **结束本次共享** 只断开当前手机。也可在系统共享菜单中停止共享，或在手机点 **断开**。服务会释放画面，继续等待下一次连接。手机再次通过验证后才会恢复画面。
- **停止服务** 会断开手机并停止接收连接。如需下次登录也保持关闭，同时关闭 **登录时自动启动**。更改权限或解除配对前请先停止服务。
- **临时共享屏幕** 适合只在窗口打开时使用。点 **停止共享** 或关闭窗口即可结束。无 systemd 用户服务的环境仍可在打开窗口时恢复已保存的前台共享授权。

电脑需要已登录图形桌面。Wayland 下，系统若未返回恢复令牌，仍可临时共享。恢复控制权限需要支持 `xdp_portal_create_remote_desktop_session_full` 的 libportal 和 RemoteDesktop v2 后端。更换显示器或撤销系统权限后可能需要再次确认。详见 [ScreenCast](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html) 和 [RemoteDesktop](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.RemoteDesktop.html)。

### 可选的终端操作

已配对并保存权限后，在项目目录运行 `systemctl --user enable --now "$PWD/build/afardesk.service"` 即可立即启动服务并设置登录自启。请保留这个构建目录。如果已用 `meson install` 安装到系统目录，可用 `systemctl --user enable --now afardesk.service`。只想临时使用时也可直接运行 `./build/afardesk-host --service`，按 Ctrl+C 结束。

- 运行 `systemctl --user status afardesk.service` 查看状态和报错。
- 运行 `systemctl --user stop afardesk.service` 停止服务，保留自启设置。
- 运行 `systemctl --user disable --now afardesk.service` 立即停止服务并取消登录自启。已配对的手机会保留。

## 管理配对

每台电脑当前只配对一部手机。手机丢失、换机或需要切换连接方式时，先停止共享，再点击 **解除配对**，确认撤销。下次开始共享会生成新二维码。旧手机保存的凭据随即失效。手机端移除电脑只清除本机记录，不能代替电脑端撤销。

配对记录没有定时过期。Android 使用 Android Keystore 保护重连凭据。清除应用数据、卸载或密钥失效后需在电脑撤销原配对再扫码。电脑将密钥和中继配置保存在 `$XDG_CONFIG_HOME/afardesk/phone.ini`（默认 `~/.config/afardesk/phone.ini`），文件权限为 0600，请勿分享或提交到版本库。恢复旧配置备份会同时恢复对应的配对权限。

画面以 JPEG 传输，静止画面省略重复帧，动态画面可能消耗较多移动数据。当前最多支持 16777216 像素，分辨率变化时需重新开始共享。连接不上时请确认双方均可联网、AfarDesk 仍在运行，并检查系统的屏幕共享权限。

### Wayland 扫码后无法共享

如果电脑提示 **Wayland 没有可用的共享模式**，或终端出现 `Unavailable cursor mode 2`，系统的屏幕共享门户可能没有正确识别桌面后端。可在当前图形会话的终端检查支持的来源和鼠标模式。

```sh
for property in AvailableSourceTypes AvailableCursorModes; do
  busctl --user get-property org.freedesktop.portal.Desktop /org/freedesktop/portal/desktop org.freedesktop.portal.ScreenCast "$property"
done
```

如果两项都返回 `u 0`，先结束其他应用的屏幕共享并关闭文件选择对话框。在使用 systemd 的桌面上运行 `systemctl --user restart xdg-desktop-portal.service`，然后重新检查。若仍返回零，检查桌面对应的门户后端是否运行。详见 [ScreenCast 支持的模式](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html)。

恢复后，首次配对点 **显示二维码** 重新扫码。已配对的电脑点 **临时共享屏幕** 即可，不需要删除配对记录或更改中继地址。

## 可选的自建中继

旧版自建中继配对会保留。要继续使用原来的服务器，需在两端关闭 **仅 P2P 直连**。如需切换到自动模式，先停止共享、撤销旧配对，再选择 **连接方式 → 自动连接**，点击 **显示二维码**，用新版手机端重新扫码。

新建自建中继配对时，先在两端关闭 **仅 P2P 直连**，再选择 **连接方式 → 自建中继**，填写中继地址（如 `relay.example.org:8443`），点击 **显示二维码**，按提示授权并扫码。两端分别向同一台服务器建立出站 TCP 连接。此模式使用 AfarDesk 0.2 的 TLS 协议，旧中继无需升级。不能填写 Paseo 的服务器地址。

环境变量 `AFARDESK_RELAY` 可以覆盖启动时的选择。未设置时优先使用已有配对，新电脑默认自动连接。值为 `auto` 时使用自动模式，值为 `主机:端口` 时使用自建中继，空字符串表示仅使用 SSH。若想在启动时完全禁用公共网络连接，可运行 `AFARDESK_RELAY='' ./build/afardesk`。

### 自建服务器部署

准备一台两端都能访问的公网服务器，安装 Python 3.10 或更新版，无需 pip 依赖。以下命令在服务器的项目根目录执行。仅需为中继开放 TCP 8443，使用四层 TCP 透传，不能套用 HTTP 反向代理或在网关终止 TLS。

临时运行可用以下命令。

```sh
python3 relay/relay.py --bind 0.0.0.0 --port 8443
```

长期运行可改用 systemd，先结束临时进程。

```sh
sudo install -Dm644 relay/relay.py /opt/afardesk/relay.py
sudo install -Dm644 relay/afardesk-relay.service /etc/systemd/system/afardesk-relay.service
sudo systemctl daemon-reload
sudo systemctl enable --now afardesk-relay
sudo systemctl status afardesk-relay
```

这是供自用测试的中继。当前没有注册账号或带宽计费，能访问端口的人也能创建自己的房间并消耗流量。请在服务器侧限制来源、连接速率和带宽，不宜作为无配额的公共服务运营。双方的 IP、房间编号、传输时间和数据量对中继可见。中继无法凭房间号获取会话密钥，但可以阻断连接。

## 构建和测试

电脑端需要 Rust 和 Cargo，详见[主项目构建说明](../README.zh-CN.md#从源码构建)。安卓端另需 JDK 21、Android SDK 和 NDK、curl、sha256sum。脚本使用 `~/Android/Sdk` 下的 android-36.1、Build Tools 36.0.0 和最新的已安装 NDK，可用 `ANDROID_HOME`、`PLATFORM`、`BUILD_TOOLS`、`ANDROID_NDK_HOME` 覆盖。

```sh
rustup target add aarch64-linux-android armv7-linux-androideabi x86_64-linux-android i686-linux-android
./android/build.sh
meson setup --reconfigure build
meson test -C build --print-errorlogs
```

若只为现代 ARM 手机构建，安装 `aarch64-linux-android` 目标后运行 `ABIS=arm64-v8a ./android/build.sh` 即可。构建会校验 ZXing Core 3.5.3，生成本地调试签名。不要用调试密钥发布正式版本。

默认测试使用合成画面、临时回环中继和 Java 客户端，检查首次启动自动显示二维码、默认仅查看、凭据拒绝、保存失败、重连与撤销。可选的公网测试使用临时端点，禁用主机直连，先验证默认模式不会打开应用数据流，再验证双方允许中继后，中继提示有效、缺失和过期时都能传输测试消息。

```sh
CARGO_TARGET_DIR="$PWD/build-net/target" cargo test --manifest-path network/Cargo.toml --release --locked relay_only -- --ignored
```
