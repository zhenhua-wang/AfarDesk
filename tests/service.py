# SPDX-License-Identifier: GPL-2.0-or-later
"""Drive the actual GTK buttons against a temporary user manager and pairing."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

with tempfile.TemporaryDirectory() as tmp:
    d = Path(tmp)
    probe = shutil.copy(sys.argv[1], d/'client')
    (d/'afardesk.service').touch()
    (d/'afardesk-terminal.service').touch()
    (d/'afardesk').mkdir()
    (d/'afardesk/phone.ini').write_text('[pair]\nrelay=auto\n[auto]\ncontrol=true\n')
    remotes = d/'afardesk/computers/remotes'
    remotes.mkdir(mode=0o700, parents=True)
    remote = remotes / ('a' * 64 + '.ini')
    remote.write_text('[device]\nname=Studio\naccess=5\n')
    remote.chmod(0o600)
    # Even identical names and record identifiers belong to separate directions.
    guests = d/'afardesk/computers/guests'
    guests.mkdir(mode=0o700)
    guest = guests / remote.name
    guest.write_text('[device]\nname=Studio\naccess=4\n')
    guest.chmod(0o600)
    (d/'loginctl').write_text("""#!/bin/sh
set -eu
case "$1" in
  show-user) echo no; exit 0 ;;
  enable-linger) touch linger ;;
  disable-linger) rm linger ;;
  *) exit 1 ;;
esac
echo "$1" >> actions
""")
    (d/'loginctl').chmod(0o700)
    (d/'enabled').touch()
    (d/'loaded').touch()
    (d/'stale').touch()
    ctl = d/'systemctl'
    ctl.write_text("""#!/bin/sh
set -eu
test "$1" = --user
if test "$3" = show && test "$5" = afardesk-terminal.service; then
    echo ActiveState=inactive
    echo UnitFileState=disabled
    exit 0
fi
if test "$3" = --now; then
    case "$4" in
      enable) test "$5" = "$PWD/afardesk-terminal.service"; touch terminal ;;
      disable) test "$5" = afardesk-terminal.service; test -f linger; rm terminal ;;
      *) exit 1 ;;
    esac
    test -f running
    echo "terminal-$4" >> actions
    exit 0
fi
shift 3
case $1 in
  show)
    if test -f loaded; then echo LoadState=loaded; else echo LoadState=not-found; fi
    if test -f enabled; then echo UnitFileState=enabled; else echo UnitFileState=disabled; fi
    if test -f running; then echo ActiveState=active; else echo ActiveState=inactive; fi
    if test -f connected; then echo "StatusText=AfarDesk $(cat connected)"; fi
    if test -f stale; then echo NeedDaemonReload=yes; fi
    exit 0 ;;
  start) test -f loaded; test ! -f stale; touch running ;;
  stop) rm running ;;
  kill) test "$3" = --signal=SIGUSR1; test "$4" = --kill-whom=main; rm connected ;;
  enable) touch enabled loaded ;;
  disable) rm enabled loaded ;;
  daemon-reload) rm stale ;;
  link) test "$3" = --runtime; test -f "$2"; touch loaded ;;
  *) exit 1 ;;
esac
echo "$1" >> actions
""")
    ctl.chmod(0o700)
    env = dict(os.environ, XDG_CONFIG_HOME=tmp, XDG_RUNTIME_DIR=tmp, XDG_SESSION_TYPE='x11',
               GDK_BACKEND='broadway', BROADWAY_DISPLAY=':80', TEST_SERVICE='1',
               GSETTINGS_BACKEND='memory', PATH=tmp + ':' + os.environ['PATH'])
    for k in ('TEST_CODE', 'TEST_PORTAL', 'EXPECT_FRAME', 'AFARDESK_RELAY', 'WAYLAND_DISPLAY', 'DISPLAY'):
        env.pop(k, None)
    with subprocess.Popen(['broadwayd', '-u', tmp + '/http', ':80'], env=env) as gtk:
        try:
            while not (d/'http').exists():
                assert gtk.poll() is None
                time.sleep(.01)
            subprocess.run([probe], check=True, cwd=tmp, env=env, timeout=9)
        finally:
            gtk.terminate()
    assert (d/'actions').read_text().split() == [
        'daemon-reload', 'start', 'disable', 'enable', 'kill', 'stop', 'disable', 'link', 'start',
        'terminal-enable', 'enable-linger', 'terminal-disable', 'disable-linger']
    assert (d/'running').exists() and remote.exists() and (d/'afardesk/phone.ini').exists()
    assert not guest.exists()
