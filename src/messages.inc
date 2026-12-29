// SPDX-License-Identifier: GPL-2.0-or-later
// Key, English, Simplified Chinese. Included by i18n.h and i18n.c.

MESSAGE(ssh_connect, "SSH", "SSH 连接")
MESSAGE(connect_title, "Connect over SSH", "连接到其他电脑")
MESSAGE(ssh_host, "user@host or SSH alias", "用户名@主机 或 SSH 别名")
MESSAGE(session_code, "8-character session code", "8 位会话码")
MESSAGE(connect, "Connect", "连接")
MESSAGE(terminal_only, "Terminal only", "仅限终端")
MESSAGE(awaiting_access, "Awaiting permission", "等待授权")
MESSAGE(control_terminal, "Control + terminal", "桌面可控 · 终端可用")
MESSAGE(view_terminal, "View only + terminal", "桌面只读 · 终端可用")
MESSAGE(desktop_control, "View and control", "可查看和控制桌面")
MESSAGE(desktop_view, "View only", "仅可查看桌面")
MESSAGE(proposed, "Proposed", "拟授权")
MESSAGE(excluded, "Not included", "不授予")
MESSAGE(denied, "Not granted", "未授权")
MESSAGE(temporary, "This session", "仅本次")
MESSAGE(granted, "Granted", "已授权")
MESSAGE(view_desktop, "View desktop", "查看桌面")
MESSAGE(input_control, "Mouse and keyboard", "键鼠控制")
MESSAGE(terminal_access, "Terminal access", "终端访问")
MESSAGE(temporary_prefix, "This session · ", "仅本次 · ")
MESSAGE(proposed_prefix, "Proposed · ", "拟授权 · ")
MESSAGE(manage_hint, "%s · %s · Manage access", "%s · %s · 权限与管理")
MESSAGE(phone_scan,
        "On your phone, open AfarDesk and tap “Scan to add a computer”.",
        "用手机打开 AfarDesk\n点「扫码添加电脑」")
MESSAGE(sharing_settings, "Sharing settings", "共享设置")
MESSAGE(show_qr, "Show QR code", "显示二维码")
MESSAGE(sharing_access, "Sharing permissions", "共享权限")
MESSAGE(incoming, "Access to this computer", "对方访问本机")
MESSAGE(unsupported, "Not supported", "不支持")
MESSAGE(unpair, "Unpair", "解除配对")
MESSAGE(unpair_hint, "Stop sharing with your phone before unpairing", "请先停止手机共享，再解除配对")
MESSAGE(add_device, "Add device", "添加设备")
MESSAGE(add_computer, "Connect to another computer", "连接其他电脑")
MESSAGE(invite_computer, "Invite a computer to access this one", "邀请电脑访问本机")
MESSAGE(add_phone, "Connect a phone to this computer", "用手机连接本机")
MESSAGE(devices, "My devices", "我的设备")
MESSAGE(count_hint,
        "Pairings are counted separately for each direction, even when names match.",
        "按访问方向统计配对记录。同名设备不会自动合并。")
MESSAGE(outgoing, "Computers I can access", "本机访问对方")
MESSAGE(startup, "Startup settings", "启动设置")
MESSAGE(desktop_login, "Start desktop on login", "登录后启动桌面服务")
MESSAGE(terminal_boot, "Terminal at boot", "终端开机可用")
MESSAGE(before_login, "Connect before login", "登录桌面前可连接")
MESSAGE(configure, "Set up", "设置")
MESSAGE(wayland, "This computer  ·  Linux / Wayland", "本机  ·  Linux / Wayland")
MESSAGE(x11, "This computer  ·  Linux / X11", "本机  ·  Linux / X11")
MESSAGE(local_services, "Local services", "本机服务")
MESSAGE(desktop, "Remote desktop", "远程桌面")
MESSAGE(desktop_hint,
        "Allow authorized phones and computers to access the desktop",
        "允许已授权的手机和电脑连接桌面")
MESSAGE(terminal, "Remote terminal", "远程终端")
MESSAGE(terminal_hint,
        "Allow authorized computers to connect to the system terminal over P2P",
        "允许已授权的电脑通过 P2P 连接系统终端")
MESSAGE(done, "Done", "完成")
MESSAGE(refresh_service, "Refresh remote desktop status", "刷新远程桌面服务状态")
MESSAGE(allow_control, "Allow remote control", "允许远程控制")
MESSAGE(control_hint, "Allow mouse and keyboard input", "允许使用鼠标和键盘")
MESSAGE(renew, "Renew", "更新授权")
MESSAGE(renew_hint,
        "Request mouse and keyboard access again and keep the phone pairing",
        "重新申请鼠标和键盘权限，保留手机配对")
MESSAGE(paste_input, "Chinese input via paste", "中文兼容输入")
MESSAGE(paste_hint, "Replaces the computer’s clipboard contents", "通过粘贴输入，会覆盖电脑剪贴板")
MESSAGE(remember, "Remember permission", "记住共享授权")
MESSAGE(remember_hint, "Let your paired phone reconnect", "允许已配对的手机再次连接")
MESSAGE(direct_only, "Direct P2P only", "仅 P2P 直连")
MESSAGE(direct_hint, "Keep screen and input data off relays", "不通过中继传输画面和操作")
MESSAGE(connection, "Connection", "连接方式")
MESSAGE(automatic, "Automatic", "自动连接")
MESSAGE(custom_relay, "Custom relay", "自建中继")
MESSAGE(share_ssh, "Share over SSH", "通过 SSH 共享")
MESSAGE(automatic_hint,
        "Automatic connections use the public iroh network. No relay address is needed.",
        "自动连接使用 iroh 公共网络，无须填写中继地址")
MESSAGE(relay_address, "Relay address, e.g. relay.example.org:8443", "中继地址，例如 relay.example.org:8443")
MESSAGE(direct, "Direct P2P", "P2P 直连")
MESSAGE(relayed, "Relayed", "中继连接")
MESSAGE(unknown_route, "Checking route", "路径待确认")
MESSAGE(waiting, "Waiting", "等待连接")
MESSAGE(p2p_only, "Computer connections use direct P2P only.", "电脑之间仅使用 P2P 直连。")

MESSAGE(checking, "Checking", "检测中")

MESSAGE(sharing_ended, "Sharing ended.", "共享已结束")
MESSAGE(host_busy,
        "Another window or service is using this phone. Stop sharing there first.",
        "另一窗口或后台服务正在使用这部手机。请先停止另一处共享。")
MESSAGE(host_config,
        "Could not load the pairing or restore access. Check the settings or grant access again.",
        "无法读取配对或恢复授权。请检查配置文件，或重新授权。")
MESSAGE(host_portal,
        "Could not open the Wayland sharing portal. Check the desktop’s screen sharing service.",
        "无法打开 Wayland 共享门户，请检查桌面的屏幕共享服务。")
MESSAGE(host_modes,
        "No Wayland sharing mode is available. Check your desktop portal and try again.",
        "Wayland 没有可用的共享模式，请检查桌面门户后重试。")
MESSAGE(host_permission,
        "Screen sharing was not allowed. Try again and select the display to share.",
        "未授权屏幕共享。请重试并选择要共享的显示器。")
MESSAGE(host_control,
        "Mouse control is unavailable. Check system permissions or turn off “Allow remote control”.",
        "无法控制鼠标，请检查系统授权或关闭「允许远程控制」。")
MESSAGE(host_keyboard,
        "Keyboard access was denied. Your previous permission still works.",
        "系统未授予键盘权限。可继续使用原有的共享授权。")
MESSAGE(host_direct_only,
        "A custom relay requires both devices to turn off “Direct P2P only”.",
        "自建中继无法直连。要使用中继，请在两端关闭「仅 P2P 直连」。")
MESSAGE(host_capture,
        "Could not capture the screen. Check PipeWire and GStreamer.",
        "无法获取画面，请检查 PipeWire 和 GStreamer。")
MESSAGE(host_resolution,
        "The display resolution changed or is too high. Restart sharing.",
        "屏幕分辨率已更改或过高，请重新开启共享。")
MESSAGE(host_port,
        "Another application is using local port 5908. Close it and try again.",
        "本地端口 5908 正被占用，请先关闭其他共享程序。")
MESSAGE(host_network, "Unable to connect. Check your network and try again.", "暂时无法建立连接，请检查网络后重试。")
MESSAGE(host_pairing,
        "Pairing did not finish. Keep the phone connected and scan the new QR code.",
        "配对未完成，请让手机保持连接并扫描新二维码。")
MESSAGE(host_no_restore,
        "The system did not save the permission. You can still share temporarily.",
        "系统未保存共享授权，仍可使用临时共享。")
MESSAGE(host_failed, "Sharing stopped unexpectedly. Please try again.", "共享进程意外退出，请重试。")
MESSAGE(ssh_temporary, "Temporary SSH access", "SSH 临时共享权限")
MESSAGE(connected, "Connected", "已连接")
MESSAGE(scan_request, "Requested after scanning", "扫码后申请以下权限")
MESSAGE(requesting, "Requesting access", "正在申请以下权限")
MESSAGE(paired_temporary, "Paired · This session only", "已配对 · 本次共享权限")
MESSAGE(paired_saved, "Paired · Permission saved", "已配对 · 已保存授权")
MESSAGE(paired_pending, "Paired · Permission needed", "已配对 · 待授权")
MESSAGE(manage_phone, "Manage phone access", "管理手机访问权限")
MESSAGE(ssh_sharing, "SSH sharing", "SSH 共享")
MESSAGE(android_phone, "Android phone", "Android 手机")
MESSAGE(phone, "Add phone", "添加手机")
MESSAGE(unavailable, "Unavailable", "不可用")
MESSAGE(working, "Working", "处理中")
MESSAGE(running, "Running", "运行中")
MESSAGE(failed, "Failed", "启动失败")
MESSAGE(stopped, "Off", "未启动")
MESSAGE(checking_service, "Checking service status…", "正在查询服务状态…")
MESSAGE(no_service,
        "No systemd user service found. You can still share temporarily.",
        "未检测到 systemd 用户服务，可使用临时共享。")
MESSAGE(phone_sharing, "Sharing your desktop with your paired phone.", "正在向已配对的手机共享桌面。")
MESSAGE(relay_retry, "Reconnecting to the relay. Check your network.", "正在重新连接中继，请检查网络。")
MESSAGE(stop_for_permissions,
        "Stop Remote desktop before changing phone permissions.",
        "远程桌面正在运行，请先停止服务再更改手机权限。")
MESSAGE(relay_blocked,
        "Turn off “Direct P2P only” on both devices to use a custom relay.",
        "自建中继需要在两端关闭「仅 P2P 直连」。")
MESSAGE(pair_for_background,
        "Pair a phone to accept connections in the background.",
        "完成手机配对后，即可在后台等待连接。")
MESSAGE(select_phone_route,
        "Select a phone connection method to enable the background service.",
        "选择手机连接方式后可开启后台服务。")
MESSAGE(grant_after_start,
        "Start Remote desktop, then grant phone access separately.",
        "启用远程桌面后，可单独授权手机访问。")
MESSAGE(ready_to_start,
        "Turn on Remote desktop to let your phone connect automatically.",
        "开启后，手机可直接连接，无须手动共享。")
MESSAGE(desktop_login_hint,
        "Start Remote desktop each time you sign in to the graphical desktop",
        "每次登录图形桌面时启动远程桌面服务")
MESSAGE(ending, "Ending…", "正在结束…")
MESSAGE(disconnect, "Disconnect", "断开连接")
MESSAGE(cancel_access, "Cancel request", "取消授权")
MESSAGE(cancel_pairing, "Cancel", "取消配对")
MESSAGE(stop_sharing, "Stop sharing", "停止共享")
MESSAGE(start_ssh, "Start SSH sharing", "开始 SSH 共享")
MESSAGE(retry_phone, "Retry connection", "重试手机连接")
MESSAGE(authorize_phone, "Grant phone access", "授权手机访问")
MESSAGE(share_once, "Share temporarily", "临时共享屏幕")
MESSAGE(no_clipboard,
        "Rebuild with a version of libportal that supports the clipboard.",
        "当前版本需要使用支持剪贴板的 libportal 重新构建。")
MESSAGE(direct_details,
        "Public services can help establish a direct connection. Relaying requires both devices to opt in.",
        "公共服务仍可协助建立直连。只有两端都关闭该选项，才允许中继转发。")
MESSAGE(stop_for_direct,
        "Stop the background service or temporary sharing before changing this setting.",
        "请先停止后台服务或临时共享，再更改直连设置。")
MESSAGE(stop_for_remember,
        "Stop the background service and sharing in any other windows first.",
        "请先停止后台服务和其他窗口的共享。")
MESSAGE(save_failed,
        "Could not save settings. Stop sharing and the background service first.",
        "无法保存设置，请先停止共享和后台服务。")
MESSAGE(paste_enabled,
        "Chinese input will replace this computer’s clipboard. Avoid passwords and sensitive text.",
        "手机可通过电脑剪贴板输入中文。请勿用于密码等敏感内容。")
MESSAGE(paste_disabled, "Chinese input via paste is off.", "已关闭中文兼容输入。")
MESSAGE(route_save_failed,
        "Could not save connection settings. Stop the background service and any other sharing.",
        "无法保存连接设置，请先停止后台服务和其他共享。")
MESSAGE(direct_enabled,
        "Only direct connections are allowed. Screen data will not use a relay if a direct connection fails.",
        "仅允许直连。直连失败时不会转发桌面数据。")
MESSAGE(direct_disabled,
        "Encrypted screen and input data may use a relay if the phone also turns off “Direct P2P only”.",
        "若手机也关闭「仅 P2P 直连」，可通过中继传输加密画面和操作。")
MESSAGE(cancel, "Cancel", "取消")
MESSAGE(unpair_title, "Unpair this phone?", "解除手机配对？")
MESSAGE(unpair_body,
        "This phone will lose access immediately. Scan a new QR code to pair again.",
        "这部手机的连接权限会立即失效。下次连接需要重新扫码。")
MESSAGE(unpaired, "Phone unpaired. Use “Add device” to pair it again.", "已解除配对。可从「添加设备」重新连接手机。")
MESSAGE(unpair_failed,
        "Could not unpair. Stop sharing in any other windows first.",
        "无法解除配对，请先停止其他窗口的共享。")
MESSAGE(restart_phone, "Restart Remote desktop to load the phone’s permission.", "请重启远程桌面服务以加载手机授权。")
MESSAGE(phone_saved, "Phone access saved. You can now connect from your phone.", "手机授权已保存，可从手机连接本机。")
MESSAGE(renew_title, "Renew mouse and keyboard access?", "重新授权鼠标和键盘？")
MESSAGE(renew_body,
        "Allow mouse and keyboard access for your paired phone in the system prompt. The background service will start automatically. No new scan is needed.",
        "请在系统窗口中允许已配对的手机使用鼠标和键盘。授权成功后将开启后台服务，无需重新扫码。")
MESSAGE(renew_start, "Renew and start", "更新并开启")
MESSAGE(service_failed,
        "Could not update the service. Check systemd and the AfarDesk user service files, then refresh.",
        "服务操作失败。请检查 systemd 用户服务及 AfarDesk 服务文件，然后刷新。")
MESSAGE(login_enabled, "Remote desktop will start when you log in.", "以后登录桌面时会自动启动服务。")
MESSAGE(login_disabled,
        "Start on login is off. The current service state is unchanged.",
        "已取消登录自启，当前服务状态不变。")
MESSAGE(service_updated,
        "Remote desktop has been updated. After sharing ends, turn it off and back on.",
        "远程桌面服务有更新。请在结束当前共享后，停止并重新开启「远程桌面」。")
MESSAGE(unknown_path,
        "Connection route unknown. If you just upgraded, end sharing and restart the background service.",
        "当前路径尚未确认。如刚升级，请结束本次共享后重启后台服务。")
MESSAGE(service_live,
        "Your phone can reconnect after you disconnect. Turn off Remote desktop to prevent new connections.",
        "结束本次共享后，手机仍可重新连接。停止服务会阻止新的连接。")
MESSAGE(service_active,
        "Remote desktop keeps running when you close this window.",
        "关闭窗口后，远程桌面仍在后台运行。")
MESSAGE(service_inactive,
        "Turn on Remote desktop to let authorized phones and computers connect.",
        "开启「远程桌面」后，已授权的手机和电脑可以连接本机。")
MESSAGE(default_view,
        "Access starts as view only. Enable remote control in Sharing settings.",
        "默认仅查看。可在「共享设置」开启远程控制。")
MESSAGE(qr_refresh, "This QR code refreshes every two minutes. Keep it private.", "二维码每两分钟更新，请勿转发。")
MESSAGE(qr_expires, "This QR code expires in two minutes. Keep it private.", "二维码两分钟内有效，请勿转发。")
MESSAGE(phone_verified,
        "Phone verified. Waiting for screen sharing permission…",
        "手机验证通过，正在等待屏幕共享授权…")
MESSAGE(share_temporary,
        "Sharing for this session only. You’ll need to grant access again next time.",
        "本次可共享。下次连接需要重新授权。")
MESSAGE(share_waiting, "Sharing is on. Waiting for the paired phone.", "正在共享，等待已配对的手机连接。")
MESSAGE(retrying, "Reconnecting to the relay…", "正在重新连接中继…")
MESSAGE(phone_control, "Phone connected with remote control.", "手机已连接，可以远程控制。")
MESSAGE(phone_view, "Phone connected in view-only mode.", "手机已连接，仅可查看。")
MESSAGE(ssh_active, "Sharing over SSH  ·  %s  ·  Session code   %s", "SSH 共享中  ·  %s  ·  会话码   %s")
MESSAGE(control, "Control", "可控制")
MESSAGE(view_only, "View only", "仅查看")
MESSAGE(invalid_relay,
        "Enter a relay address such as relay.example.org:8443.",
        "请输入中继地址，例如 relay.example.org:8443。")
MESSAGE(select_original,
        "Choose the original connection method. Unpair before changing relays.",
        "请选择原来的连接方式。更换中继前需要解除配对。")
MESSAGE(launch_host_failed, "Could not start afardesk-host.", "无法启动 afardesk-host。")
MESSAGE(generating_qr, "Generating pairing QR code…", "正在生成配对二维码…")
MESSAGE(waiting_permission, "Waiting for screen sharing permission…", "正在等待屏幕共享授权…")
MESSAGE(stopping_sharing, "Stopping sharing…", "正在结束共享…")
MESSAGE(authorize_title, "Grant remote desktop access to this phone?", "授权手机访问远程桌面？")
MESSAGE(authorize_control,
        "Allow the paired phone to view and control your desktop.",
        "允许已配对的手机查看并控制桌面。")
MESSAGE(authorize_view, "Allow the paired phone to view your desktop.", "允许已配对的手机查看桌面。")
MESSAGE(grant_access, "Grant access", "确认授权")
MESSAGE(desktop_ended, "Desktop session ended. You can reconnect at any time.", "桌面连接已结束，可随时重新连接。")
MESSAGE(desktop_failed,
        "Could not connect. Check that the other computer is signed in, Remote desktop is on, access is granted and P2P is available.",
        "桌面连接失败。请确认对方已登录桌面、开启「远程桌面」并授权，且网络可以直连。")
MESSAGE(ended, "Disconnected", "连接已结束")
MESSAGE(ssh_failed,
        "Connection failed. Check the SSH host, key and session code.",
        "连接失败，请检查 SSH 主机、密钥和会话码。")
MESSAGE(viewer_title,
        "%s  ·  %s  ·  Direct P2P  ·  F11 full screen",
        "%s  ·  %s  ·  P2P 直连  ·  F11 全屏")
MESSAGE(ssh_connected, "AfarDesk  ·  Connected", "AfarDesk  ·  已连接")
MESSAGE(socket_failed, "Could not create a local connection.", "无法创建本地连接。")
MESSAGE(channel_failed, "Could not open a local channel.", "无法建立本地通道。")
MESSAGE(proxy_failed, "Could not start the P2P client.", "无法启动电脑直连程序。")
MESSAGE(openssh_failed, "Could not start OpenSSH.", "无法启动 OpenSSH。")
MESSAGE(viewer_connecting, "AfarDesk  ·  Connecting…", "AfarDesk  ·  正在连接…")
MESSAGE(ssh_required, "Enter an SSH host and the 8-character session code.", "请输入 SSH 主机和 8 位会话码。")

MESSAGE(copied, "Copied", "已复制")
MESSAGE(code_incomplete, "Invalid invitation. Copy the complete code.", "邀请码格式有误，请复制完整的邀请码。")
MESSAGE(ssh_key_failed,
        "Could not create terminal keys. Check OpenSSH and the configuration folder.",
        "无法创建终端密钥，请检查 OpenSSH 和配置目录。")
MESSAGE(pair_network,
        "Direct connection failed. Check the other computer’s services and network.",
        "直连失败。请检查对方的服务和网络。")
MESSAGE(pair_save_failed,
        "Could not save pairing. Check configuration folder permissions.",
        "配对信息保存失败，请检查配置目录的权限。")
MESSAGE(pair_failed,
        "Pairing failed. The invitation may have expired, been cancelled or already been used.",
        "未完成配对。邀请码可能已过期、被取消或已使用。")
MESSAGE(invite_private,
        "Share this code privately with the other computer. It works once and expires in two minutes.",
        "通过可信渠道交给另一台电脑。邀请码两分钟内有效，只能使用一次。")
MESSAGE(verify_request,
        "“%s” is requesting access. Check that both computers show the same six digits and permissions before granting access.",
        "「%s」请求访问本机。请确认两端的六位数字和下方权限一致，再授权。")
MESSAGE(verify_remote,
        "Check that the six digits and permissions match on both screens, then grant access on the other computer.",
        "请核对两端的六位数字和下方权限，确认一致后在对方电脑上授权。")
MESSAGE(verify_pairing, "Verify code and permissions", "核对配对码与权限")
MESSAGE(guest_saved, "Access granted. Use the device menu to revoke it.", "已允许对方访问本机，可在设备卡片上撤销授权。")
MESSAGE(remote_saved, "Computer saved. You can reconnect directly next time.", "电脑已保存。下次可直接连接。")
MESSAGE(pair_offline, "Network unavailable. Try again later.", "暂时无法连接到网络，请稍后重试。")
MESSAGE(pair_busy,
        "Another pairing is in progress. Close it or wait for the invitation to expire.",
        "已有配对窗口，请先关闭或等待邀请码过期。")
MESSAGE(ssh_missing,
        "OpenSSH server is unavailable or the keys could not be created.",
        "找不到可用的 OpenSSH 服务端或无法生成密钥。")
MESSAGE(invite_title, "Allow access to this computer", "允许电脑访问本机")
MESSAGE(one_time_code, "One-time invitation", "一次性邀请码")
MESSAGE(establishing, "Establishing a direct P2P connection", "正在建立 P2P 直连")
MESSAGE(generating_invite, "Creating invitation…", "正在生成邀请码…")
MESSAGE(verifying, "Verifying the other computer’s identity…", "正在验证被控电脑的身份…")
MESSAGE(copy_invite, "Copy invitation", "复制邀请码")
MESSAGE(incoming_request, "Access to this computer · Proposed", "对方访问本机 · 待授予的权限")
MESSAGE(outgoing_request, "Access to the other computer · Pending", "本机访问对方 · 等待对方授权")
MESSAGE(shell_warning,
        "Terminal access lets the other computer run commands and read or write files as your user.",
        "终端访问允许对方以你的账号执行命令和读写文件。")
MESSAGE(saving_pairing, "Saving pairing…", "正在保存配对…")
MESSAGE(enter_invite, "Enter an invitation code", "输入对方的邀请码")
MESSAGE(invite_help,
        "On the other computer, start the services you need and select “Add device → Invite a computer to access this one”. This only grants access to the other computer.",
        "在对方电脑上开启所需服务，再点「添加设备 → 邀请电脑访问本机」。此次配对仅允许本机访问对方。")
MESSAGE(paste_invite, "Paste a one-time invitation code", "粘贴一次性邀请码")
MESSAGE(code_invalid,
        "Invalid code. Copy the full invitation from the other computer.",
        "邀请码无效，请复制完整的电脑邀请码。")
MESSAGE(pair_start_failed, "Could not start computer pairing.", "无法启动电脑配对程序。")
MESSAGE(create_invite, "Create invitation", "生成邀请码")
MESSAGE(choose_access,
        "Grant only the permissions selected below. Access in the other direction requires a separate pairing.",
        "只授予下方开启的权限。本机访问对方需要单独配对。")
MESSAGE(graphical_login, "Requires a graphical login", "仅在登录图形桌面后可用")
MESSAGE(mouse_keyboard, "Mouse and keyboard", "鼠标和键盘")
MESSAGE(control_desktop_hint, "Let the other computer control your desktop", "允许对方操作桌面")
MESSAGE(shell_hint, "Run commands and access files as your user", "可用你的账号执行命令和读写文件")
MESSAGE(select_terminal,
        "Enable terminal access to create an invitation. Only allow computers you trust.",
        "请打开「终端访问」以生成邀请码。只授权给可信电脑。")
MESSAGE(start_terminal, "Turn on Remote terminal to grant terminal access.", "要同时授权终端，请先开启「远程终端」服务。")
MESSAGE(trust_computers,
        "Only allow computers you trust. Terminal access lets them change your files and settings.",
        "只授权给可信电脑。终端权限足以修改本账号的文件和设置。")
MESSAGE(select_permission, "Select at least one permission.", "请至少选择一项权限。")
MESSAGE(start_service_first, "Turn on the corresponding service first.", "请先开启对应的远程服务。")
MESSAGE(revoke_title, "Revoke access for “%s”?", "撤销「%s」访问本机的权限？")
MESSAGE(remove_title, "Remove the saved connection to “%s”?", "移除本机访问「%s」的记录？")
MESSAGE(pairing_number, "Pairing ID %.12s\n%s", "配对记录 %.12s\n%s")
MESSAGE(revoke_body,
        "This ends desktop and terminal sessions under this grant. The other computer will need a new invitation. Your access to it stays unchanged.",
        "将断开该授权下的桌面和终端连接。对方要再次访问本机需要重新配对。本机访问对方的权限不受影响。")
MESSAGE(remove_body,
        "This deletes the connection credentials stored here. You’ll need a new invitation to reconnect. The other computer’s access to this one stays unchanged.",
        "只删除保存在本机的连接凭据，下次连接需要新邀请码。对方访问本机的授权不受影响。")
MESSAGE(revoke, "Revoke access", "撤销授权")
MESSAGE(remove, "Remove connection", "移除记录")
MESSAGE(revoked, "Access revoked for this computer.", "已撤销该电脑的访问权限。")
MESSAGE(removed, "Saved connection removed.", "已从本机移除该电脑。")
MESSAGE(operation_failed,
        "Could not complete the action. Check configuration folder permissions.",
        "操作失败，请检查配置目录权限。")
MESSAGE(disconnect_requested, "Disconnect requested. The pairing will be kept.", "已请求断开连接，保留配对。")
MESSAGE(terminal_launched,
        "Connecting in your system terminal. Type exit to leave the remote session.",
        "已在系统终端中发起直连。输入 exit 可退出远程会话。")
MESSAGE(terminal_failed,
        "Could not open the system terminal. Check your terminal app and OpenSSH client.",
        "无法启动系统终端。请检查 OpenSSH 客户端和终端程序。")
MESSAGE(record_id, "Pairing ID  %.12s", "配对编号  %.12s")
MESSAGE(guest_permissions,
        "Permissions granted to this device. Stopping a service keeps them.",
        "本机授予对方的权限。停止服务后仍保留。")
MESSAGE(remote_permissions,
        "Permissions granted during pairing. Access depends on the other computer’s current settings.",
        "上次配对时对方授予本机的权限。连接时以对方当前授权为准。")
MESSAGE(open_view, "View", "查看桌面")
MESSAGE(control_desktop, "Control", "控制桌面")
MESSAGE(full_screen_hint, "F11 toggles full screen", "F11 切换全屏")
MESSAGE(open_terminal, "Terminal", "打开终端")
MESSAGE(open_terminal_hint, "Connect using your system terminal", "使用本机系统终端连接对方")
MESSAGE(live_both, "Direct · Desktop + terminal", "直连 · 桌面和终端")
MESSAGE(live_desktop, "Direct · Desktop", "直连 · 桌面")
MESSAGE(live_terminal, "Direct · Terminal", "直连 · 终端")
MESSAGE(disconnect_hint,
        "End desktop and terminal sessions for this computer and keep the pairing",
        "断开对方当前的桌面和终端会话，保留配对")
MESSAGE(revoke_hint, "Disconnect this computer and revoke its access", "断开并撤销对方访问本机的权限")
MESSAGE(remove_hint, "Only remove the connection credentials stored here", "只删除本机访问对方的凭据")
MESSAGE(not_ready, "Not ready", "未就绪")
MESSAGE(not_ready_hint,
        "Service enabled. Waiting for the network or service to start. You can turn it off and back on.",
        "服务已启用，正在等待网络或服务启动。可停止后重新开启。")
MESSAGE(choose_hint, "Choose desktop or terminal access", "选择桌面或终端访问权限")
MESSAGE(start_first, "Turn on Remote desktop or Remote terminal first", "请先开启远程桌面或远程终端服务")
MESSAGE(enabled, "Enabled", "已开启")
MESSAGE(linger_only, "Linger only", "仅账号驻留")
MESSAGE(linger_hint, "Configure lingering for your whole user account", "设置整个账号的开机驻留")
MESSAGE(linger_enabled_hint,
        "Lingering is on. Enable Remote terminal to allow connections before login.",
        "账号已驻留。开启远程终端后才能在登录前连接。")
MESSAGE(start_terminal_first, "Turn on Remote terminal first", "请先开启远程终端")
MESSAGE(terminal_service_failed,
        "Could not update Remote terminal. Check systemd and afardesk-terminal.service.",
        "服务操作失败，请检查 systemd 用户服务和 afardesk-terminal.service。")
MESSAGE(terminal_on,
        "Remote terminal is on. Use “Add device → Invite a computer to access this one” to grant access.",
        "「远程终端」已启动。通过「添加设备 → 邀请电脑访问本机」授权。")
MESSAGE(terminal_off,
        "Remote terminal is off. Desktop connections and pairings are unchanged.",
        "「远程终端」已停止，桌面连接和配对均保留。")
MESSAGE(boot_failed,
        "Could not change startup settings. Check system permissions.",
        "无法修改开机设置，请检查系统授权。")
MESSAGE(boot_enabled,
        "User services can start at boot. Authorized computers can connect to the terminal before login.",
        "已允许用户服务在开机后运行。已授权的终端无需登录图形桌面。")
MESSAGE(boot_disabled, "Lingering is off for this account.", "已关闭此账号的开机驻留。")
MESSAGE(no_systemd, "Could not find the systemd user service manager.", "未找到 systemd 用户服务管理程序。")
MESSAGE(stop_terminal_title, "Stop Remote terminal?", "停止远程终端？")
MESSAGE(start_terminal_title, "Start Remote terminal?", "开启远程终端？")
MESSAGE(stop_terminal_body,
        "This ends terminal sessions and disables automatic startup. Desktop sessions and pairings stay intact.",
        "结束远程终端并关闭终端服务自启。桌面连接和设备配对均保留。")
MESSAGE(start_terminal_body,
        "Authorized computers will be able to run commands as your user. The service starts on login, independently of Remote desktop.",
        "允许具有终端权限的电脑以你的账号执行命令。服务会在登录时自动启动，无需开启远程桌面。")
MESSAGE(stop_service, "Stop service", "停止服务")
MESSAGE(start_service, "Start service", "开启服务")
MESSAGE(disable_linger_title, "Turn off lingering for this account?", "关闭此账号的开机驻留？")
MESSAGE(enable_linger_title, "Allow terminal access before login?", "允许登录前连接终端？")
MESSAGE(disable_linger_body,
        "Other services running as this user may also stop at logout.",
        "关闭后，此账号的其他用户服务也可能在注销时停止。")
MESSAGE(enable_linger_body,
        "This enables systemd lingering for your entire account. Your services can start at boot and keep running after logout. Only authorized computers can access the terminal. Desktop access still requires a graphical login.",
        "将为此账号开启 systemd 驻留。此账号的用户服务会在开机后启动并在注销后继续运行。仅已授权终端的设备可连接，图形桌面仍需登录。")
MESSAGE(disable_linger, "Turn off lingering", "关闭驻留")
MESSAGE(enable_linger, "Enable", "确认开启")

MESSAGE(cli_connect_failed,
        "AfarDesk: Direct P2P failed. Check that the other computer is online and “%s” is on.\n",
        "AfarDesk: 无法建立 P2P 直连，请确认对方在线并已开启「%s」。\n")
MESSAGE(cli_shell_denied,
        "Terminal access refused. Check permissions, OpenSSH and whether another terminal is connected.",
        "终端连接被拒绝。请检查终端授权、OpenSSH 或是否已有终端连接。")
MESSAGE(cli_desktop_denied,
        "Desktop access refused. Check permissions, graphical login and whether another computer is connected.",
        "桌面连接被拒绝。请检查桌面授权、登录状态或是否已有桌面连接。")
MESSAGE(cli_user,
        "AfarDesk: Run as a regular user and check access to the computers folder.\n",
        "AfarDesk: 请以普通用户运行，并检查 computers 目录的访问权限。\n")

MESSAGE(cli_connecting,
        "AfarDesk  ·  %s  ·  Establishing a direct P2P connection…\n",
        "AfarDesk  ·  %s  ·  正在建立 P2P 直连…\n")
MESSAGE(cli_keys,
        "AfarDesk: Check the saved terminal permission, keys and OpenSSH client.\n",
        "AfarDesk: 请检查已保存的终端授权、密钥和 OpenSSH 客户端。\n")
MESSAGE(cli_close,
        "\nTerminal connection failed or ended. Press Enter to close.",
        "\n终端连接失败或已断开。按回车键关闭。")

MESSAGE(language, "Language", "语言")
MESSAGE(language_code, "EN", "中文")
MESSAGE(follow_system, "Follow system", "跟随系统")
MESSAGE(save_language_failed, "Could not save the language. Check configuration folder permissions.", "无法保存语言设置，请检查配置目录权限。")
