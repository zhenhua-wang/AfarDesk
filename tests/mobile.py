# SPDX-License-Identifier: GPL-2.0-or-later
from contextlib import contextmanager
from pathlib import Path
from unittest.mock import patch
import ctypes
import os
import shutil
import subprocess
import sys
import tempfile
from virtual_display import x11_display

root = Path(__file__).resolve().parents[1]
jar = root / 'android/build/zxing.jar'
src = root / 'android/src/org/afardesk'


@contextmanager
def process(*cmd, env=None):
    with subprocess.Popen(cmd, stdout=subprocess.PIPE, text=True, env=env) as proc:
        try:
            yield proc
        finally:
            proc.terminate()
            proc.wait(timeout=5)


with tempfile.TemporaryDirectory() as tmp:
    os.environ['XDG_CONFIG_HOME'] = tmp
    os.environ['XDG_RUNTIME_DIR'] = tmp
    os.environ['XDG_SESSION_TYPE'] = 'x11'
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'AFARDESK_RELAY'):
        os.environ.pop(key, None)
    subprocess.run(['javac', '-cp', jar, '-d', tmp, src/'Connection.java',
                    src/'Scanner.java', root/'tests/Phone.java'], check=True)
    png = Path(tmp)/'code.png'
    saved = Path(tmp)/'phone'
    config = Path(tmp)/'afardesk/phone.ini'

    def phone(case, profile=saved):
        subprocess.run(['java', '-Djava.awt.headless=true', '-cp', f'{tmp}:{jar}',
                        'org.afardesk.Phone', png, case, profile], check=True, timeout=12)

    def check_update(env, mode):
        # Change one small rectangle on the private X server after the first JPEG.
        with process('java', '-Djava.awt.headless=true', '-cp', f'{tmp}:{jar}',
                     'org.afardesk.Phone', png, 'resume', saved, mode) as viewer:
            assert viewer.stdout.readline().strip() == 'paint'
            x = ctypes.CDLL('libX11.so.6')
            x.XOpenDisplay.restype = ctypes.c_void_p
            with patch.dict(os.environ, env):
                display = ctypes.c_void_p(x.XOpenDisplay(env['DISPLAY'].encode()))
            assert display
            try:
                window = x.XDefaultRootWindow(display)
                x.XSetWindowBackground(display, window, 0x0000ff if mode == 'regions' else 0x00ffff)
                x.XClearArea(display, window, 80, 40, 24, 16, 0)
                x.XSync(display, 0)
                assert viewer.wait(timeout=8) == 0
            finally:
                x.XCloseDisplay(display)

    service = [sys.argv[1], '--service']

    def refused(status=4, *args, **env):
        result = subprocess.run([*service, *args], env={**os.environ, **env},
                                capture_output=True, timeout=5)
        assert result.returncode == status and not result.stdout

    refused()  # No pairing. A service must never create a QR invitation.
    refused(2, '--control')
    def authorize(address):
        return subprocess.run([sys.argv[1], '--relay', address, '--allow-relay', '--authorize'],
                              capture_output=True, timeout=5)

    assert authorize('127.0.0.1:1').returncode == 4

    # This synthetic code is missed in ZXing's first finder-pattern scan order.
    sample = f'afar3|1|{11:064x}|{12:064x}'
    subprocess.run([sys.argv[2], png], input=sample, text=True, check=True)
    phone('scan', sample)

    with process(sys.executable, root/'relay/relay.py', '--port', '0') as relay:
        address = '127.0.0.1:' + relay.stdout.readline().strip()
        # A relay address alone is not consent to forward a desktop.
        base = [sys.argv[1], '--relay', address]
        assert subprocess.run([*base, '--demo'], capture_output=True, timeout=5).returncode == 16
        cmd = [*base, '--allow-relay', '--demo']
        for case in ['pin', 'token', 'save-failed', 'ok']:
            with process(*cmd) as host:
                qr = host.stdout.readline()
                assert qr.startswith('afar2|')
                subprocess.run([sys.argv[2], png], input=qr, text=True, check=True)
                phone(case)
                if case != 'ok':
                    assert host.stdout.readline().strip() == 'failed'
                    assert not config.exists()
                    continue
                assert host.stdout.readline().strip() == 'relay'
                assert config.stat().st_mode & 0o777 == 0o600
                assert qr.strip().split('|')[-1] not in config.read_text()
                assert host.stdout.readline().strip() == 'waiting'
                phone('replay')
                assert host.stdout.readline().strip() == 'retrying'
                assert host.stdout.readline().strip() == 'waiting'
                phone('resume')
                assert host.stdout.readline().strip() == 'relay'
        refused()  # Paired, but no permission to resume.
        grant = authorize(address)
        assert grant.returncode == 0 and not grant.stdout
        assert 'control=false' in config.read_text()
        approved = config.read_text()
        assert 'allow-relay=true' in approved
        # An earlier custom profile can be kept but must not relay by default.
        config.write_text(approved.replace('allow-relay=true', ''))
        refused(16)
        config.write_text(approved)
        refused(AFARDESK_RELAY='auto')
        refused(XDG_SESSION_TYPE='wayland')
        # With no DISPLAY the service can still wait and reject a stale code.
        with process(*service) as host:
            assert host.stdout.readline().strip() == 'waiting'
            refused(3)  # Lock held by the first service.
            phone('replay')
            assert host.stdout.readline().strip() == 'retrying'
            assert host.stdout.readline().strip() == 'waiting'
        # Real ximagesrc buffers must be returned on every disconnect.
        if shutil.which('Xvfb') and Path('/proc/self/maps').exists():
            with x11_display(tmp, os.environ) as env:
                with process(*service, env=env) as host:
                    assert host.stdout.readline().strip() == 'waiting'
                    maps = Path(f'/proc/{host.pid}/maps')
                    baseline = maps.read_text().count('/SYSV')
                    for _ in range(3):
                        phone('resume')
                        assert host.stdout.readline().strip() == 'relay'
                        assert host.stdout.readline().strip() == 'waiting'
                        assert maps.read_text().count('/SYSV') == baseline, 'Leaked X11 frame'
                    for mode in ('regions', 'legacy'):
                        check_update(env, mode)
                        assert host.stdout.readline().strip() == 'relay'
                        assert host.stdout.readline().strip() == 'waiting'
                        assert maps.read_text().count('/SYSV') == baseline
                # The desktop service must also resume the original phone
                # credential. No computer invitation or terminal is needed.
                with process(sys.argv[1], '--desktop-service', env=env) as desktop:
                    assert desktop.stdout.readline().strip() == 'waiting'
                    assert desktop.stdout.readline().strip() == 'waiting'
                    phone('resume')
                    assert desktop.stdout.readline().strip() == 'relay'
                    assert desktop.stdout.readline().strip() == 'waiting'
                    assert not (Path(tmp) / 'afardesk/terminal.sock').exists()
                    assert not (Path(tmp) / 'afardesk/computers/identity').exists()
        png.unlink()
        with process(*cmd) as host:
            while host.stdout.readline().strip() == 'retrying':
                pass
            phone('resume')
            assert host.stdout.readline().strip() == 'relay'
        config.unlink()
        with process(*cmd) as host:
            assert host.stdout.readline().startswith('afar2|')
            phone('revoked')
