// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import android.content.Context;
import android.os.ParcelFileDescriptor;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import java.io.*;

// The JNI worker owns one end of a private socket pair. No local TCP listener.
final class AutoLink implements Connection.Automatic {
    private final Context app;
    private ParcelFileDescriptor local;
    private boolean closed;
    // Set by the native path watcher, including on a static desktop.
    private volatile int route;

    AutoLink(Context context) { app = context.getApplicationContext(); }

    private native void forward(Context app, byte[] peer, int hint, int fd, boolean allowRelay);

    @Override public int route() { return route; }

    @Override public synchronized FileDescriptor connect(byte[] peer, int hint, boolean allowRelay) throws IOException {
        if (closed) throw new IOException("Disconnected");
        try { System.loadLibrary("afarnet"); }
        catch (UnsatisfiedLinkError e) { throw new IOException("Transport unavailable", e); }
        ParcelFileDescriptor[] pair = ParcelFileDescriptor.createSocketPair();
        local = pair[0];
        new Thread(() -> forward(app, peer, hint, pair[1].detachFd(), allowRelay), "afardesk-iroh").start();
        return local.getFileDescriptor();
    }

    @Override public synchronized void close() throws IOException {
        closed = true;
        if (local == null) return;
        try { Os.shutdown(local.getFileDescriptor(), OsConstants.SHUT_RDWR); }
        catch (ErrnoException ignored) {}
        local.close();
        local = null;
    }
}
