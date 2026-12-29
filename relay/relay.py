#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pair an outbound desktop socket with a phone; forward opaque TLS traffic."""
import argparse
import asyncio
import re

waiting = {}
clients = set()


async def copy(reader, writer):
    while data := await asyncio.wait_for(reader.read(65536), 45):
        writer.write(data)
        await asyncio.wait_for(writer.drain(), 30)


async def host(room, reader, writer):
    if room in waiting:
        return

    # Until 'J' the host sends nothing. Detect disconnects immediately without
    # waking up every second or leaving a stale room across application restarts.
    joined = waiting[room] = asyncio.get_running_loop().create_future()
    closed = asyncio.create_task(reader.read(1))
    try:
        writer.write(b'R')
        await asyncio.wait((closed, joined), timeout=120, return_when=asyncio.FIRST_COMPLETED)
    finally:
        del waiting[room]
        closed.cancel()
        await asyncio.gather(closed, return_exceptions=True)

    if not joined.done():
        return
    phone, output = joined.result()
    pipes = []
    try:
        writer.write(b'J')
        pipes = [asyncio.create_task(copy(reader, output)),
                 asyncio.create_task(copy(phone, writer))]
        await asyncio.wait(pipes, return_when=asyncio.FIRST_COMPLETED)
    finally:
        output.close()
        for task in pipes:
            task.cancel()
        await asyncio.gather(*pipes, return_exceptions=True)


async def connect(reader, writer):
    if len(clients) >= 512:
        writer.close()
        return
    clients.add(writer)
    try:
        header = await asyncio.wait_for(reader.readexactly(34), 5)
        if not re.fullmatch(rb'[HC][a-f0-9]{32}\n', header):
            return
        room = header[1:33]
        if header.startswith(b'H'):
            await host(room, reader, writer)
        else:
            joined = waiting.get(room)
            if joined and not joined.done():
                joined.set_result((reader, writer))
                await writer.wait_closed()
    except (OSError, asyncio.IncompleteReadError, asyncio.TimeoutError):
        pass
    finally:
        clients.discard(writer)
        writer.close()


async def serve(args):
    server = await asyncio.start_server(connect, args.bind, args.port)
    async with server:
        print(server.sockets[0].getsockname()[1], flush=True)
        await server.serve_forever()


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--bind', default='127.0.0.1')
    parser.add_argument('--port', type=int, default=8443)
    asyncio.run(serve(parser.parse_args()))
