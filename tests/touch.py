# SPDX-License-Identifier: GPL-2.0-or-later
"""A partially delivered JPEG must not hold up the mouse or keyboard."""
from pathlib import Path
import socket
import struct
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]


def check(classes, control, flags=0):
    host, phone = socket.socketpair()
    signal, ready = socket.socketpair()
    host.settimeout(4)
    with host, phone, signal, ready, subprocess.Popen(
        ['java', '-cp', classes, 'org.afardesk.TouchTest', str(flags)], stdin=phone, stdout=ready
    ) as child:
        phone.close()
        ready.close()
        try:
            def read(n):
                data = b''
                while len(data) < n:
                    chunk = host.recv(n - len(data))
                    assert chunk, 'Unexpected disconnect'
                    data += chunk
                return data
            host.sendall(b'\x01')
            assert read(64) == b'0' * 64
            host.sendall(bytes([control]))
            assert read(5) == (b'\x00KBD\x01' if control else bytes(5))
            host.sendall(struct.pack('>IB', flags | 1, 42))
            if control:
                assert read(5) == bytes(5)
                host.sendall(struct.pack('>I', 1))
                signal.sendall(b'\x01')
                assert read(10) == struct.pack('>BHHBHH', 1, 32768, 65535, 4, 0, 16384)
                keyboard = flags & 0x40000000
                if keyboard:
                    text = 'Hi 中文🙂'.encode()
                    assert read(5 + len(text)) == struct.pack('>cI', b'T', len(text)) + text
                    assert read(5) == struct.pack('>cI', b'K', 28)
                host.sendall(bytes([43]) + bytes(16 if keyboard else 8))
                assert read(5) == bytes(5)
                host.sendall(struct.pack('>IB', 1, 44))
            assert child.wait(timeout=4) == 0
            assert not host.recv(1), 'Extra poll or input'
        finally:
            if child.poll() is None:
                child.terminate()


with tempfile.TemporaryDirectory() as tmp:
    subprocess.run(['javac', '-d', tmp, root/'android/src/org/afardesk/Connection.java',
                    root/'tests/TouchTest.java'], check=True)
    check(tmp, True)
    check(tmp, True, 0x20000000)
    check(tmp, True, 0x60000000)
    check(tmp, False)
