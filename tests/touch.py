# SPDX-License-Identifier: GPL-2.0-or-later
"""A partially delivered JPEG must not hold up the mouse or keyboard."""
from pathlib import Path
import socket
import struct
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]


def check(classes, control, flags=0, scroll=False, paste=False, invalid=None):
    host, phone = socket.socketpair()
    signal, ready = socket.socketpair()
    host.settimeout(4)
    with host, phone, signal, ready, subprocess.Popen(
        ['java', '-cp', classes, 'org.afardesk.TouchTest', str(flags), str(scroll), str(paste),
         *(['invalid'] if invalid else [])],
        stdin=phone, stdout=ready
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
            if invalid:
                host.sendall(struct.pack('>I', invalid))
                assert child.wait(timeout=4) == 0
                return
            host.sendall(struct.pack('>IB', flags | 1, 42))
            # The size includes the signed scroll offset, patch count and
            # region header. Withhold the last byte to test concurrent input.
            patch = struct.pack('>IhHHHI', 0x8000000d, -2, 1, 64, 16, 1)
            if flags:
                assert read(5) == b'\x00EXT\x01'
                extra = (0x10000000 if scroll else 0) | (0x08000000 if paste else 0)
                host.sendall(struct.pack('>I', flags | extra if extra else 0))
            assert read(5) == b'\x00ROI\x02'
            if control:
                host.sendall(patch if scroll else struct.pack('>I', 1))
                signal.sendall(b'\x01')
                assert read(10) == struct.pack('>BHHBHH', 1, 32768, 65535, 4, 0, 16384)
                if scroll:
                    assert read(10) == struct.pack('>BHHBHH', 16, 32768, 0, 8, 16384, 65535)
                keyboard = flags & 0x40000000
                if keyboard:
                    text = 'Hi 中文🙂'.encode()
                    assert read(5 + len(text)) == struct.pack('>cI', b'P' if paste else b'T', len(text)) + text
                    assert read(8) == struct.pack('>cI', b'T', 3) + b'abc'
                    assert read(5) == struct.pack('>cI', b'K', 28)
                host.sendall(bytes([43]) + bytes(8 + 12 * bool(keyboard) + 8 * scroll))
            else:
                host.sendall(patch + bytes([43]))
            assert read(5) == bytes(5)
            host.sendall(struct.pack('>IB', 1, 44))
            assert child.wait(timeout=4) == 0
            assert not host.recv(1), 'Extra poll or input'
        finally:
            if child.poll() is None:
                child.terminate()


with tempfile.TemporaryDirectory() as tmp:
    src = root/'android/src/org/afardesk'
    subprocess.run(['javac', '-d', tmp, src/'Connection.java', src/'Viewport.java', src/'ScrollGesture.java',
                    root/'tests/TouchTest.java', root/'tests/ViewportTest.java'], check=True)
    subprocess.run(['java', '-cp', tmp, 'org.afardesk.ViewportTest'], check=True)
    check(tmp, True)
    check(tmp, True, 0x20000000)
    check(tmp, True, 0x60000000)
    check(tmp, True, 0x20000000, True)
    check(tmp, True, 0x60000000, True)
    check(tmp, True, 0x60000000, True, True)
    check(tmp, False)
    check(tmp, False, invalid=0x8000000d)  # partial before the base frame
    check(tmp, True, invalid=0x01000001)   # exceeds the allocation limit
