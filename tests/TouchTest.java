// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import java.io.*;
import java.util.concurrent.FutureTask;

/** The test harness gives us two private socket pairs, the link and a test-only signal. */
public final class TouchTest {
    public static void main(String[] args) throws Exception {
        Connection.Automatic transport = new Connection.Automatic() {
            public FileDescriptor connect(byte[] peer, int hint, boolean allowRelay) {
                if (allowRelay) throw new AssertionError("Unexpected relay permission");
                return FileDescriptor.in;
            }
            public int route() { return Connection.DIRECT; }
            public void close() {}
        };
        String key = "0".repeat(64);
        try (Connection link = new Connection(transport, false)) {
            int flags = Integer.parseInt(args[0]);
            boolean keyboard = (flags & 0x40000000) != 0;
            boolean scroll = Boolean.parseBoolean(args[1]);
            boolean control = link.open("saved3|1|" + key + "|" + key, null);
            if (link.route() != Connection.DIRECT) throw new AssertionError("Direct path not reported");
            if (args.length > 3) {
                try {
                    link.readFrame();
                    throw new AssertionError("Accepted invalid first frame");
                } catch (IOException expected) { return; }
            }
            if (link.readFrame() != 1 || link.payload()[0] != 42) throw new AssertionError("First frame");
            link.enableRegions(2);
            if (link.scroll(.5f, .5f, true)) throw new AssertionError("Scroll before negotiation");
            if (flags != 0 && link.readFrame() != 0) throw new AssertionError("Probe reply");
            if (link.scrollAvailable() != scroll) throw new AssertionError("Scroll support");
            if (link.pasteAvailable() != Boolean.parseBoolean(args[2])) throw new AssertionError("Paste support");
            if (link.keyboardAvailable() != keyboard || link.legacyHost() != (flags == 0))
                throw new AssertionError("Input capabilities");
            if (!keyboard && (link.key(28) || link.text("a")))
                throw new AssertionError("Input without keyboard permission");
            if (!control) {
                if (link.tap(.5f, .5f, false)) throw new AssertionError("View-only input");
                if (link.readFrame() != 13 || !link.partial() || link.payload()[12] != 43)
                    throw new AssertionError("Missing view-only patch");
                if (link.readFrame() != 1 || link.partial()) throw new AssertionError("Full refresh");
                return;
            }
            if (link.text("") || link.text("a".repeat(1025)) || link.text("hello\n") || link.text("a\u2028b"))
                throw new AssertionError("Invalid text accepted");
            FutureTask<Integer> blocked = new FutureTask<>(link::readFrame);
            new Thread(blocked).start();
            // The host withholds the JPEG until all input has arrived.
            if (new FileInputStream(FileDescriptor.out).read() != 1) throw new EOFException();
            if (!link.tap(.5f, 1f, false) || !link.tap(0f, .25f, true))
                throw new AssertionError("Input blocked behind video");
            if (scroll && (!link.scroll(.5f, 0, true) || !link.scroll(.25f, 1, false)))
                throw new AssertionError("Scroll blocked behind video");
            if (keyboard && (!link.text("Hi 中文🙂") || !link.text("abc") || !link.key(28)))
                throw new AssertionError("Keyboard blocked behind video");
            if (blocked.get() != (scroll ? 13 : 1) || link.partial() != scroll ||
                    link.payload()[scroll ? 12 : 0] != 43) throw new AssertionError("Incomplete frame");
            for (int i = 0; i < 2 + (keyboard ? 3 : 0) + (scroll ? 2 : 0); ++i)
                if (link.readFrame() != 0) throw new AssertionError("Input replies");
            if (link.readFrame() != 1 || link.payload()[0] != 44) throw new AssertionError("Polling stalled");
            link.close();
            if (link.tap(.2f, .2f, false) || link.scroll(.2f, .2f, true) || link.key(28) || link.text("a"))
                throw new AssertionError("Input after disconnect");
        }
    }
}
