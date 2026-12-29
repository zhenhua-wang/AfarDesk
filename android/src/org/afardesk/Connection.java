// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import java.io.*;
import java.net.*;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.security.*;
import java.security.cert.CertificateException;
import java.security.cert.X509Certificate;
import java.util.concurrent.ArrayBlockingQueue;
import javax.net.ssl.*;

final class Connection implements Closeable {
    interface SaveHost {
        void save(String profile, String hostname) throws Exception;
    }

    interface Automatic extends Closeable {
        FileDescriptor connect(byte[] peer, int hint, boolean allowRelay) throws IOException;
        int route();
    }

    // Local native status only. No fields are added to saved profiles or JPEGs.
    static final int CHECKING = 0, DIRECT = 1, RELAY = 2, NO_DIRECT = 3;
    static final class RelayDisabled extends IOException {}
    private final Automatic automatic;
    private final boolean allowRelay;
    private boolean custom;
    private static final byte[] POLL = new byte[5];
    // Older desktops treat unknown probes as regular polls. Keep the first
    // handshake unchanged so their keyboard support remains available.
    private static final byte[] HELLO = {0, 'K', 'B', 'D', 1};
    private static final byte[] EXTENSIONS = {0, 'E', 'X', 'T', 1};
    private static final int PASTE = 0x08000000, SCROLL = 0x10000000,
            CAPABILITIES = 0x20000000, KEYBOARD = 0x40000000;
    private boolean firstFrame = true, extensionsPending, regions;
    private int sampleStep;
    private boolean partial;
    private volatile int capabilities;
    private final Socket socket = new Socket();
    private static final int MAX_PENDING = 16;
    private final ArrayBlockingQueue<byte[]> requests = new ArrayBlockingQueue<>(MAX_PENDING);
    private Thread writer;
    private int pending;
    private boolean closed;
    private DataInputStream input;
    private OutputStream output;
    private byte[] payload = new byte[0];

    Connection(Automatic link, boolean allowRelay) {
        this.automatic = link;
        this.allowRelay = allowRelay;
    }

    int route() { return custom ? RELAY : automatic != null ? automatic.route() : CHECKING; }

    static boolean isInvitation(String value) {
        return value.startsWith("afar2|") || value.startsWith("afar3|");
    }

    private static byte[] decodeKey(String hex) {
        byte[] pin = new byte[32];
        for (int i = 0; i < pin.length; i++)
            pin[i] = (byte) Integer.parseInt(hex.substring(i*2, i*2+2), 16);
        return pin;
    }

    private static X509TrustManager pinnedKey(byte[] pin) {
        return new X509TrustManager() {
            public X509Certificate[] getAcceptedIssuers() { return new X509Certificate[0]; }
            public void checkClientTrusted(X509Certificate[] chain, String auth) throws CertificateException {
                throw new CertificateException();
            }
            public void checkServerTrusted(X509Certificate[] chain, String auth) throws CertificateException {
                try {
                    if (chain == null || chain.length == 0 || !MessageDigest.isEqual(pin,
                            MessageDigest.getInstance("SHA-256").digest(chain[0].getPublicKey().getEncoded())))
                        throw new CertificateException("Host mismatch");
                } catch (NoSuchAlgorithmException e) { throw new CertificateException(e); }
            }
        };
    }

    boolean open(String credential, SaveHost store) throws Exception {
        String[] fields = credential.split("[|]", -1);
        boolean auto = fields[0].equals("afar3") || fields[0].equals("saved3");
        int last = auto ? 3 : 4;
        if (fields.length != last + 1 || !fields[last].matches("[0-9a-f]{64}") ||
            !fields[last-1].matches("[0-9a-f]{64}")) throw new IOException("Invalid code");
        byte[] pin = decodeKey(fields[last-1]);
        if (auto) {
            if (automatic == null || !fields[1].matches("[0-9]{1,2}")) throw new IOException("Invalid hint");
            FileDescriptor fd = automatic.connect(pin, Integer.parseInt(fields[1]), allowRelay);
            input = new DataInputStream(new FileInputStream(fd));
            output = new FileOutputStream(fd);
            // AutoLink signals readiness only after authenticating the endpoint.
            if (input.readUnsignedByte() != 1) throw new IOException("Connection unavailable");
        } else {
            if (!allowRelay) throw new RelayDisabled();
            openRelay(fields, pin);
            custom = true;
        }
        output.write(fields[last].getBytes(StandardCharsets.US_ASCII));
        if (isInvitation(credential)) saveProfile(fields, store);
        int mode = input.readUnsignedByte();
        if (mode > 1) throw new IOException("Invalid sharing mode");
        if (mode == 1) startWriter();
        return mode == 1;
    }

    private void openRelay(String[] fields, byte[] pin) throws Exception {
        if ((!fields[0].equals("afar2") && !fields[0].equals("saved2")) ||
            !fields[1].matches("[A-Za-z0-9.-]{1,253}:[0-9]{1,5}") ||
            !fields[2].matches("[0-9a-f]{32}")) throw new IOException("Invalid relay");
        String[] address = fields[1].split(":");
        int port = Integer.parseInt(address[1]);
        if (port < 1 || port > 65535) throw new IOException("Invalid port");

        SSLContext context = SSLContext.getInstance("TLS");
        context.init(null, new TrustManager[]{pinnedKey(pin)}, null);
        socket.connect(new InetSocketAddress(address[0], port), 10000);
        socket.setSoTimeout(15000);
        socket.setTcpNoDelay(true);
        socket.getOutputStream().write(("C"+fields[2]+"\n").getBytes(StandardCharsets.US_ASCII));
        SSLSocket tls = (SSLSocket) context.getSocketFactory().createSocket(socket, address[0], port, true);
        tls.setSoTimeout(15000);
        tls.startHandshake();
        output = tls.getOutputStream();
        input = new DataInputStream(tls.getInputStream());
    }

    private void saveProfile(String[] fields, SaveHost store) throws Exception {
        byte[] token = new byte[64];
        input.readFully(token);
        int last = fields.length - 1;
        fields[last] = new String(token, StandardCharsets.US_ASCII);
        if (!fields[last].matches("[0-9a-f]{64}")) throw new IOException("Invalid token");
        byte[] name = new byte[input.readUnsignedByte()];
        input.readFully(name);
        String hostname = new String(name, StandardCharsets.UTF_8).replaceAll("[\\p{C}]", "").trim();
        fields[0] = fields[0].equals("afar3") ? "saved3" : "saved2";
        // The desktop must not lock itself to a phone that couldn't save the key.
        store.save(String.join("|", fields), hostname);
        output.write(1);
    }

    // One writer keeps requests intact while the reader receives or decodes a JPEG.
    private synchronized void startWriter() throws IOException {
        if (closed) throw new IOException("Disconnected");
        writer = new Thread(() -> {
            try {
                while (!Thread.currentThread().isInterrupted()) output.write(requests.take());
            } catch (InterruptedException ignored) {
                // The viewer closed this session.
            } catch (IOException failed) {
                close(); // Wake the reader even if no reply will arrive.
            }
        }, "afardesk-input");
        writer.start();
    }

    private synchronized boolean enqueue(byte[] request) {
        if (writer == null || closed || pending >= MAX_PENDING) return false;
        requests.add(request);
        pending++;
        return true;
    }

    private boolean pointer(float x, float y, int mask) {
        int a = Math.round(x * 65535), b = Math.round(y * 65535);
        return enqueue(new byte[]{(byte)mask, (byte)(a >> 8), (byte)a, (byte)(b >> 8), (byte)b});
    }

    boolean tap(float x, float y, boolean right) { return pointer(x, y, right ? 4 : 1); }
    boolean scrollAvailable() { return (capabilities & SCROLL) != 0; }
    boolean scroll(float x, float y, boolean down) {
        return scrollAvailable() && pointer(x, y, down ? 16 : 8);
    }
    boolean keyboardAvailable() { return (capabilities & KEYBOARD) != 0; }
    boolean pasteAvailable() { return (capabilities & PASTE) != 0 && keyboardAvailable(); }
    boolean legacyHost() { return (capabilities & CAPABILITIES) == 0; }

    boolean key(int code) {
        return keyboardAvailable() && enqueue(ByteBuffer.allocate(5).put((byte)'K').putInt(code).array());
    }

    boolean text(String value) {
        if (!keyboardAvailable() || value.isEmpty() || value.length() > 1024) return false;
        for (int i = 0; i < value.length(); i++) {
            char c = value.charAt(i);
            if (Character.isISOControl(c) || c == '\u2028' || c == '\u2029') return false;
        }
        byte[] text = value.getBytes(StandardCharsets.UTF_8);
        // A non-ASCII commit has more UTF-8 bytes than UTF-16 code units.
        byte kind = (byte) (pasteAvailable() && text.length > value.length() ? 'P' : 'T');
        return enqueue(ByteBuffer.allocate(5 + text.length).put(kind).putInt(text.length).put(text).array());
    }

    // Negotiate once in place of an ordinary poll, after the first full
    // desktop and any keyboard probes. Older hosts just send another JPEG.
    void enableRegions(int sample) { sampleStep = sample; }

    private byte[] poll() {
        if (firstFrame || regions || sampleStep == 0) return POLL;
        regions = true;
        return new byte[]{0, 'R', 'O', 'I', (byte)sampleStep};
    }

    // Only the first n bytes are valid. Keep the buffer private to this session.
    int readFrame() throws IOException {
        boolean probe = false;
        if (writer == null) output.write(poll());
        else synchronized (this) {
            if (closed) throw new IOException("Disconnected");
            // Each input request already earns one frame reply.
            if (pending == 0) {
                probe = extensionsPending;
                requests.add(firstFrame ? HELLO : probe ? EXTENSIONS : poll());
                pending++;
            }
        }
        int n = input.readInt();
        if (probe) extensionsPending = false;
        if ((firstFrame || probe) && writer != null && (n & CAPABILITIES) != 0) {
            capabilities = n & (CAPABILITIES | KEYBOARD | SCROLL | PASTE);
            n &= ~capabilities;
            extensionsPending = firstFrame;
        }
        partial = n < 0;
        n &= Integer.MAX_VALUE;
        if (n > 16*1024*1024 || (partial && (!regions || n < 13)))
            throw new IOException("Invalid frame header");
        firstFrame = false;
        if (n > payload.length) payload = new byte[(n + 65535) & ~65535];
        input.readFully(payload, 0, n);
        if (writer != null) synchronized (this) { pending--; }
        return n;
    }

    byte[] payload() { return payload; }
    boolean partial() { return partial; }

    public void close() {
        synchronized (this) {
            if (closed) return;
            closed = true;
            requests.clear();
            if (writer != null) writer.interrupt();
        }
        try { socket.close(); } catch (IOException ignored) {}
        if (automatic != null) try { automatic.close(); } catch (IOException ignored) {}
    }
}
