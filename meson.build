project('afardesk', 'c', version: '0.4.0', license: 'GPL-2.0-or-later',
  default_options: ['c_std=gnu11', 'warning_level=2'])
gtk = dependency('gtk+-3.0', version: '>=3.24')
qr = dependency('libqrencode')
viewer = dependency('gtk-vnc-2.0', version: '>=1.3')
portal = dependency('libportal', version: '>=0.7')
if meson.get_compiler('c').has_function('xdp_portal_create_remote_desktop_session_full',
    prefix: '#include <libportal/portal.h>', dependencies: portal)
  add_project_arguments('-DHAVE_REMOTE_RESTORE', language: 'c')
endif
if meson.get_compiler('c').has_function('xdp_session_request_clipboard',
    prefix: '#include <libportal/portal.h>', dependencies: portal)
  add_project_arguments('-DHAVE_PORTAL_CLIPBOARD', language: 'c')
endif
net = custom_target('afarnet', output: 'libafarnet.a',
  input: ['network/Cargo.toml', 'network/Cargo.lock', 'network/src/lib.rs'],
  command: [find_program('network/build.sh'), 'linux', '@OUTPUT@'])
xxhash = dependency('libxxhash', version: '>=0.8')
host_deps = [dependency('libvncserver'), portal, xxhash,
  dependency('threads'), meson.get_compiler('c').find_library('m'),
  dependency('gstreamer-app-1.0'), dependency('gstreamer-video-1.0'),
  dependency('x11'), dependency('xtst'), dependency('openssl', version: '>=3'), dependency('libturbojpeg', version: '>=3')]
assets = import('gnome').compile_resources('desktop-assets', 'src/desktop.gresource.xml',
  source_dir: ['src', 'android/res/drawable-nodpi'], c_name: 'afardesk')
computer_protocol = ['src/computers.c', 'src/pc-protocol.c']
dashboard = ['src/desktop.c', 'src/i18n.c', 'src/service.c', 'src/pairing.c', computer_protocol, 'src/pc-ui.c', 'src/pc-terminal.c', assets]
desktop = ['src/main.c', dashboard]
executable('afardesk', desktop, dependencies: [gtk, viewer, qr], install: true)
host_link_args = ['-Wl,--gc-sections']
if get_option('buildtype') == 'release'
  host_link_args += ['-Wl,-s']
endif
systemd = dependency('libsystemd', required: false)
if systemd.found()
  host_deps += [systemd]
endif
host_args = systemd.found() ? ['-DHAVE_SYSTEMD'] : []
ei = dependency('libei-1.0', version: '>=1.4', required: false)
have_ei = ei.found() and meson.get_compiler('c').has_function('xdp_session_connect_to_eis',
    prefix: '#include <libportal/portal.h>', dependencies: portal)
ei_args = []
if have_ei
  host_deps += [ei]
  ei_args += ['-DHAVE_LIBEI']
  if ei.version().version_compare('>=1.6')
    ei_args += ['-DHAVE_LIBEI_TEXT']
  endif
endif
xkb = dependency('xkbcommon')
host_deps += [xkb, dependency('x11-xcb'), dependency('xkbcommon-x11')]
input_sources = ['src/keyboard.c', 'src/wayland-input.c']
computer_sources = computer_protocol + ['src/i18n.c', 'src/pc-client.c', 'src/pc-server.c', 'src/pc-ssh.c']
host = executable('afardesk-host', 'src/host.c', 'src/mobile.c', 'src/frame-diff.c', 'src/pairing.c', 'src/x11-paste.c', input_sources,
  computer_sources,
  c_args: host_args + ei_args,
  link_with: net, link_args: host_link_args, dependencies: host_deps + [gtk], install: true)
install_data('afardesk.desktop', install_dir: get_option('datadir') / 'applications')
install_data('src/afardesk.svg', install_dir: get_option('datadir') / 'icons/hicolor/scalable/apps')

# The build-tree unit can be linked by systemctl --user without installing as root.
foreach name : ['afardesk', 'afardesk-terminal']
  configure_file(input: name + '.service.in', output: name + '.service',
    configuration: {'HOST_PATH': host.full_path().replace('%', '%%')})
  installed_unit = configure_file(input: name + '.service.in', output: name + '-installed.service',
    configuration: {'HOST_PATH': (get_option('prefix') / get_option('bindir') / 'afardesk-host').replace('%', '%%')})
  install_data(installed_unit, rename: name + '.service', install_dir: 'lib/systemd/user')
endforeach

if find_program('broadwayd', required: false).found()
  probe = executable('viewer-test', 'tests/viewer.c', dashboard, dependencies: [gtk, viewer, qr])
  test('loopback', find_program('python3'), args: [files('tests/smoke.py'), host, probe])
  dbus = find_program('dbus-run-session', required: false)
  if dbus.found()
    test('wayland-portal', dbus, args: ['--', 'python3', files('tests/portal.py'), probe], depends: host, timeout: 12)
    test('service-controls', dbus, args: ['--', 'python3', files('tests/service.py'), probe], timeout: 14)
  endif
endif

java = find_program('javac', required: false).found()
if java
  test('android-touch', find_program('python3'), args: ['-B', files('tests/touch.py')], timeout: 20)
endif
if java and import('fs').exists('android/build/zxing.jar')
  render = executable('qr-test', 'tests/qr.c', dependencies: [gtk, qr])
  test('android-relay', find_program('python3'), args: ['-B', files('tests/mobile.py'), host, render], timeout: 60)
endif

test('language', executable('language-test', 'tests/language.c', 'src/i18n.c',
  dependencies: dependency('glib-2.0', version: '>=2.68')))
test('translations', find_program('python3'), args: files('tests/translations.py'))
permissions = executable('permission-test', 'tests/permissions.c', 'src/pairing.c',
  dependencies: dependency('glib-2.0', version: '>=2.68'))
test('sharing-permissions', permissions)
test('computer-permissions', executable('computer-test', 'tests/computers.c', computer_protocol,
  dependencies: dependency('gio-2.0')))
test('frame-diff', executable('frame-diff-test', 'tests/frame-diff.c', 'src/frame-diff.c',
  dependencies: [dependency('glib-2.0'), xxhash]))
x11_capture = executable('x11-capture-test', 'tests/x11-capture.c',
  dependencies: [dependency('x11'), dependency('gstreamer-app-1.0')])
test('x11-capture-release', find_program('python3'), args: ['-B', files('tests/virtual_display.py'), x11_capture])
test('relay', find_program('python3'), args: ['-B', files('tests/test_relay.py')], timeout: 10)
test('pointer-mapping', executable('pointer-test', 'tests/pointer.c', dependencies: dependency('glib-2.0')))
eis = dependency('libeis-1.0', version: '>=1.4', required: false)
test_ei = have_ei and eis.found()
test('wayland-input', executable('wayland-input-test', 'tests/wayland-input.c', input_sources,
  c_args: test_ei ? ei_args : [], dependencies: test_ei ? [portal, xkb, ei, eis] : [portal, xkb]))
