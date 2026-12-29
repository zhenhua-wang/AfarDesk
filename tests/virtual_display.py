# SPDX-License-Identifier: GPL-2.0-or-later
"""Private X server for capture tests, including tests that abort on failure."""
from contextlib import contextmanager
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile


@contextmanager
def x11_display(root, env, size='320x240', *, shm=True):
    auth = Path(root) / 'cookie'
    auth.write_bytes(b'\xff\xff' + b''.join(struct.pack('>H', len(x)) + x for x in
                     (b'', b'', b'MIT-MAGIC-COOKIE-1', os.urandom(16))))
    with subprocess.Popen(['Xvfb', '-displayfd', '1', '-auth', auth, '-nolisten', 'tcp',
                           *([] if shm else ['-extension', 'MIT-SHM']),
                           '-screen', '0', size + 'x24', '-noreset', '-wr'],
                          env=env, stdout=subprocess.PIPE, text=True) as display:
        try:
            number = display.stdout.readline().strip()
            assert number.isdigit()
            yield dict(env, XAUTHORITY=str(auth), DISPLAY=':' + number, XDG_SESSION_TYPE='x11')
        finally:
            display.terminate()


if __name__ == '__main__':
    if not shutil.which('Xvfb'):
        sys.exit(77)
    for shm in (True, False):
        with tempfile.TemporaryDirectory() as tmp, x11_display(tmp, os.environ, shm=shm) as env:
            if shm:
                env.pop('AFAR_TEST_NO_SHM', None)
            else:
                env['AFAR_TEST_NO_SHM'] = '1'
            subprocess.run(sys.argv[1:], env=env, check=True, timeout=12)
