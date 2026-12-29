# SPDX-License-Identifier: GPL-2.0-or-later
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

# Replace only the SSH process. Exercise the real socketpair, GTK viewer,
# RFB authentication and capture pipeline without requiring an SSH account.
relay = """#!/usr/bin/env python3
import os, select, socket, sys
assert sys.argv[-4:] == ['-W', '127.0.0.1:5908', '--', 'demo']
s = socket.create_connection(('127.0.0.1', 5908))
while True:
    for fd in select.select([0, s], [], [])[0]:
        data = os.read(0, 65536) if fd == 0 else s.recv(65536)
        if not data:
            sys.exit()
        if fd == 0:
            s.sendall(data)
        else:
            sys.stdout.buffer.write(data)
            sys.stdout.buffer.flush()
"""

with tempfile.TemporaryDirectory() as tmp:
    mock = Path(tmp, "ssh")
    mock.write_text(relay)
    mock.chmod(0o700)
    env = dict(os.environ, GDK_BACKEND="broadway", BROADWAY_DISPLAY=":78",
               PATH=tmp + ":" + os.environ["PATH"], XDG_RUNTIME_DIR=tmp, XDG_CONFIG_HOME=tmp, AFARDESK_RELAY="")
    env.pop("EXPECT_FRAME", None)
    env.pop("TEST_PORTAL", None)
    with subprocess.Popen(["broadwayd", "-u", tmp + "/http", ":78"], env=env) as gtk, \
         subprocess.Popen([sys.argv[1], "--demo"], stdout=subprocess.PIPE, text=True) as host:
        try:
            code = host.stdout.readline().strip()
            assert len(code) == 8
            time.sleep(0.3)
            subprocess.run([sys.argv[2]], env=dict(env, TEST_CODE="00000000"), check=True, timeout=6)
            subprocess.run([sys.argv[2]], env=dict(env, TEST_CODE=code, EXPECT_FRAME="1"), check=True, timeout=6)
            assert host.wait(timeout=5) == 0, "Sharing must end on disconnect"

            # Run the first-launch UI next to a local stand-in for the network host.
            probe = shutil.copy(sys.argv[2], Path(tmp, "viewer-test"))
            offer = Path(tmp, "afardesk-host")
            offer.write_text("""#!/usr/bin/env python3
import os, signal, sys
from pathlib import Path
first = Path(os.environ['XDG_CONFIG_HOME'], 'first-offer')
flags = ['--allow-relay'] if first.exists() else []
assert sys.argv[1:] == ['--relay', 'auto', *flags, '--offer']
first.touch()
print('afar3|1|' + 'a' * 64 + '|' + 'b' * 64, flush=True)
signal.pause()
""")
            offer.chmod(0o700)
            del env["AFARDESK_RELAY"]
            env.pop("TEST_CODE", None)
            subprocess.run([probe], env=env, check=True, timeout=6)
        finally:
            host.terminate()
            gtk.terminate()
