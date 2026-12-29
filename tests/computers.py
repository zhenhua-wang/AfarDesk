# SPDX-License-Identifier: GPL-2.0-or-later
"""Opt-in iroh test. Uses temporary identities, Xvfb and an SSH command limited to tty."""
from contextlib import contextmanager
import os
from pathlib import Path
import pty
import shlex
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile

host = Path(sys.argv[1]).resolve()


@contextmanager
def process(env, *args):
    with subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, env=env) as p:
        try:
            yield p
        finally:
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(5)
                except subprocess.TimeoutExpired:
                    p.kill()


def profile(path):
    path.mkdir(mode=0o700)
    return dict(HOME=str(path), XDG_RUNTIME_DIR=str(path), XDG_CONFIG_HOME=str(path),
                PATH=os.environ['PATH'], GSETTINGS_BACKEND='memory', G_DEBUG='fatal-criticals')


@contextmanager
def command(env, message, role="desktop"):
    with socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET) as sock:
        sock.settimeout(35)
        sock.connect(env['XDG_RUNTIME_DIR'] + f'/afardesk/{role}.sock')
        sock.sendall(message)
        yield sock


def pair(server, client, mask, decision="approve"):
    with command(server, b'+' + mask, "terminal" if mask == b'4' else "desktop") as ui, process(client, host, '--pc-pair') as helper:
        code = ui.recv(128)
        assert code.startswith(b'afarpc1-') and len(code) == 96
        helper.stdin.write(code + b'\n')
        helper.stdin.flush()
        check = ui.recv(128).split()
        assert check[0] == b'check' and len(check[1]) == 6
        assert helper.stdout.readline().split() == check[:2]
        if decision == "cancel":
            helper.terminate()
            assert ui.recv(32) == b'cancelled'
            assert helper.wait(8) == 5
            return
        if decision == "reject":
            ui.close()
            assert helper.wait(8) == 5
            return
        ui.sendall(b'Y')
        assert ui.recv(32) == b'ok'
        assert helper.stdout.readline().startswith(b'ok ') and helper.wait(8) == 0
        return code


def request(env, action, endpoint, expected):
    with process(env, host, action, endpoint) as p:
        assert p.wait(40) == expected


@contextmanager
def desktop(client, endpoint):
    with process(client, host, '--pc-view', endpoint) as p:
        def send(data):
            p.stdin.write(data)
            p.stdin.flush()

        read = p.stdout.read
        assert read(12).startswith(b'RFB 003.')
        send(b'RFB 003.008\n')
        assert read(2) == b'\1\1'
        send(b'\1')
        assert read(4) == bytes(4)
        send(b'\1')
        header = read(24)
        assert header[:4] == struct.pack('>HH', 640, 480)
        assert read(struct.unpack('>I', header[20:])[0]) == b'AfarDesk'
        send(struct.pack('>BBHi', 2, 0, 1, 0))  # raw pixel encoding
        def frame():
            send(struct.pack('>BBHHHH', 3, 0, 0, 0, 48, 32))
            assert read(4) == b'\0\0\0\1'
            assert read(12) == struct.pack('>HHHHi', 0, 0, 48, 32, 0)
            assert len(read(48 * 32 * 4)) == 48 * 32 * 4

        frame()
        yield p
        if p.poll() is None:
            frame()  # The desktop must still send pixels after the terminal stops.
        p.stdin.close()
        assert p.wait(6) == 0


def terminal(client, endpoint):
    with process(client, host, '--pc-terminal', endpoint) as p:
        assert p.stdout.readline().startswith(b'/dev/pts/')
        assert p.wait(8) == 0


def denied_terminal(client, endpoint):
    master, slave = pty.openpty()
    try:
        with subprocess.Popen([host, '--pc-terminal', endpoint], env=client,
                              stdin=slave, stdout=slave, stderr=slave) as p:
            try:
                output = b''
                while '按回车键关闭'.encode() not in output:
                    output += os.read(master, 2048)
                assert p.poll() is None
                os.write(master, b'\n')
                assert p.wait(5) == 255
            finally:
                if p.poll() is None:
                    p.kill()
    finally:
        os.close(master)
        os.close(slave)


def status(env, role):
    with command(env, b'?', role) as ui:
        state, session = ui.recv(128).split()
        assert state == b'ready'
        return session


@contextmanager
def service(env, role):
    with process(env, 'setpriv', '--no-new-privs', host, '--' + role + '-service') as p:
        assert p.stdout.readline() == b'waiting\n'
        yield p


def check(root):
    server, client, viewer = (profile(root / name) for name in ('server', 'client', 'viewer'))
    sshd, tty = shutil.which('sshd'), shutil.which('tty')
    assert sshd and tty and shutil.which('Xvfb') and os.getuid() != 0
    wrapper = root / 'sshd'
    wrapper.write_text('#!/bin/sh\nexec ' + shlex.join([sshd, '-oForceCommand=' + tty]) + ' "$@"\n')
    wrapper.chmod(0o700)
    server['PATH'] = str(root) + ':' + server['PATH']
    records = root / 'server/afardesk/computers/guests'
    auth = root / 'cookie'
    auth.write_bytes(b'\xff\xff' + b''.join(struct.pack('>H', len(x)) + x for x in
                     (b'', b'', b'MIT-MAGIC-COOKIE-1', os.urandom(16))))
    with process(server, 'Xvfb', '-displayfd', '1', '-auth', auth, '-nolisten', 'tcp',
                 '-screen', '0', '640x480x24', '-noreset') as display:
        number = display.stdout.readline().decode().strip()
        assert number.isdigit()
        graphical = dict(server, XAUTHORITY=str(auth), DISPLAY=':' + number, XDG_SESSION_TYPE='x11')
        with service(graphical, "desktop") as screen, service(server, "terminal") as shell:
            pair(server, client, b'7', "reject")
            pair(server, client, b'7', "cancel")
            assert not list(records.glob('*.ini'))
            code = pair(server, client, b'7')
            guest, = records.glob('*.ini')
            remote, = (root / 'client/afardesk/computers/remotes').glob('*.ini')
            for path in (guest, remote):
                assert path.stat().st_mode & 0o777 == 0o600 and code not in path.read_bytes()
            endpoint = remote.stem
            with process(client, host, '--pc-pair') as replay:
                replay.stdin.write(code + b'\n')
                replay.stdin.flush()
                assert replay.wait(36) == 5
            print('PASS single-use invitation, approval, private storage', flush=True)
            pair(server, viewer, b'1')
            request(viewer, '--pc-ssh', endpoint, 2)
            with desktop(viewer, endpoint):
                request(client, '--pc-view', endpoint, 5)
            with desktop(client, endpoint):
                assert status(server, "desktop") == guest.stem.encode()
                terminal(client, endpoint)
                shell.terminate()
                assert shell.wait(6) == 0
                assert status(server, "desktop") == guest.stem.encode()
            print('PASS permissions, desktop reconnect, simultaneous terminal', flush=True)
            with desktop(client, endpoint) as session:
                with command(server, b'-' + guest.stem.encode()) as ui:
                    assert ui.recv(32) == b'ok'
                assert session.wait(6) == 0
            assert guest.exists()
            with service(server, "terminal"), process(client, host, '--pc-ssh', endpoint) as transport:
                assert transport.stdout.readline().startswith(b'SSH-')
                screen.terminate()
                assert screen.wait(6) == 0
                assert status(server, "terminal") == guest.stem.encode()
                assert transport.poll() is None
                print('PASS desktop and terminal stop independently', flush=True)
    with service(server, "terminal"):
        terminal_only = profile(root / 'terminal-only')
        pair(server, terminal_only, b'4')
        request(terminal_only, '--pc-view', endpoint, 2)
        terminal(terminal_only, endpoint)
        terminal(client, endpoint)
        guest.unlink()
        request(client, '--pc-ssh', endpoint, 5)
        denied_terminal(client, endpoint)
        assert not (root / 'server/afardesk/phone.ini').exists()
        print('PASS headless restart, terminal reconnect and revocation', flush=True)


def timeout(*_):
    raise TimeoutError('computer integration test exceeded 3 minutes')


signal.signal(signal.SIGALRM, timeout)
signal.alarm(180)
# Use an owner-only tree below the build directory for OpenSSH StrictModes.
with tempfile.TemporaryDirectory(dir=host.parent) as tmp:
    check(Path(tmp))
