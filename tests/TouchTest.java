// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import java.io.*;
import java.util.concurrent.FutureTask;

/** The test harness gives us two private socket pairs, the link and a test-only signal. */
public final class TouchTest {
    public static void main(String[] args) throws Exception {
        Connection.Automatic transport = new Connection.Automatic() {
            public FileDescriptor connect(byte[] peer, int hint) { return FileDescriptor.in; }
            public void close() {}
        };
        String key = "0".repeat(64);
        try (Connection link = new Connection(transport)) {
            int flags = Integer.parseInt(args[0]);
            boolean keyboard = (flags & 0x40000000) != 0;
            boolean control = link.open("saved3|1|" + key + "|" + key, null);
            if (link.readFrame() != 1 || link.jpeg()[0] != 42) throw new AssertionError("First frame");
            if (link.keyboardAvailable() != keyboard || link.legacyHost() != (flags == 0))
                throw new AssertionError("Input capabilities");
            if (!keyboard && (link.key(28) || link.text("a")))
                throw new AssertionError("Input without keyboard permission");
            if (!control) {
                if (link.tap(.5f, .5f, false)) throw new AssertionError("View-only input");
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
            if (keyboard && (!link.text("Hi 中文🙂") || !link.key(28)))
                throw new AssertionError("Keyboard blocked behind video");
            if (blocked.get() != 1 || link.jpeg()[0] != 43) throw new AssertionError("Incomplete frame");
            for (int i = 0; i < (keyboard ? 4 : 2); ++i)
                if (link.readFrame() != 0) throw new AssertionError("Input replies");
            if (link.readFrame() != 1 || link.jpeg()[0] != 44) throw new AssertionError("Polling stalled");
            link.close();
            if (link.tap(.2f, .2f, false) || link.key(28) || link.text("a"))
                throw new AssertionError("Input after disconnect");
        }
    }
}
