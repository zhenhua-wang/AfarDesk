# SPDX-License-Identifier: GPL-2.0-or-later
import asyncio
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from relay.relay import connect


class RelayTest(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.server = await asyncio.start_server(connect, '127.0.0.1', 0)
        self.addCleanup(self.server.close)
        self.address = self.server.sockets[0].getsockname()

    async def peer(self, role):
        reader, writer = await asyncio.open_connection(*self.address)
        self.addCleanup(writer.close)
        writer.write(role + b'0' * 32 + b'\n')
        return reader, writer

    async def test_restart_without_viewer(self):
        for _ in range(4):
            rx, tx = await self.peer(b'H')
            self.assertEqual(await rx.read(1), b'R')
            tx.close()
            await tx.wait_closed()

    async def test_pair_and_disconnect(self):
        host, a = await self.peer(b'H')
        self.assertEqual(await host.read(1), b'R')
        phone, b = await self.peer(b'C')
        self.assertEqual(await host.read(1), b'J')
        a.write(b'frame')
        b.write(b'input')
        self.assertEqual(await phone.readexactly(5), b'frame')
        self.assertEqual(await host.readexactly(5), b'input')
        b.close()
        self.assertEqual(await host.read(1), b'')


if __name__ == '__main__':
    unittest.main()
