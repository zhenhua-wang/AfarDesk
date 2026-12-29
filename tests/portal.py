# SPDX-License-Identifier: GPL-2.0-or-later
"""Reproduce a stale Wayland portal on a private bus, without screen access."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path
import time

try:
    import dbus.service
    import dbus.mainloop.glib
    from gi.repository import GLib
except ImportError:
    sys.exit(77)


class Portal(dbus.service.Object):
    checked = False

    @dbus.service.method('org.freedesktop.DBus.Properties', in_signature='s', out_signature='a{sv}')
    def GetAll(self, interface):
        if interface != 'org.freedesktop.portal.ScreenCast':
            return {}
        self.checked = True
        return {'version': dbus.UInt32(5), 'AvailableSourceTypes': dbus.UInt32(0),
                'AvailableCursorModes': dbus.UInt32(0)}


dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
name = dbus.service.BusName('org.freedesktop.portal.Desktop', bus, do_not_queue=True)
portal = Portal(bus, '/org/freedesktop/portal/desktop')
loop = GLib.MainLoop()
with tempfile.TemporaryDirectory() as tmp:
    env = dict(os.environ, GDK_BACKEND='broadway', BROADWAY_DISPLAY=':79',
               XDG_RUNTIME_DIR=tmp, XDG_CONFIG_HOME=tmp, XDG_SESSION_TYPE='wayland',
               TEST_PORTAL='1', AFARDESK_RELAY='127.0.0.1:1')
    env.pop('EXPECT_FRAME', None)
    with subprocess.Popen(['broadwayd', '-u', tmp + '/http', ':79'], env=env) as display:
        try:
            while not Path(tmp, 'http').exists():
                assert display.poll() is None
                time.sleep(0.01)
            with subprocess.Popen([sys.argv[1]], env=env) as child:
                def poll():
                    if child.poll() is None:
                        return GLib.SOURCE_CONTINUE
                    loop.quit()
                    return GLib.SOURCE_REMOVE

                GLib.timeout_add(25, poll)
                loop.run()
                assert child.returncode == 0 and portal.checked
        finally:
            display.terminate()
