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
        FileDescriptor connect(byte[] peer, int hint) throws IOException;
    }

    private final Automatic automatic;
    private static final byte[] POLL = new byte[5];
    // Old desktops treat this as a regular poll. Only the reply to this first
    // request may carry capabilities in the unused high bits of the JPEG size.
    private static final byte[] HELLO = {0, 'K', 'B', 'D', 1};
    private static final int CAPABILITIES = 0x20000000, KEYBOARD = 0x40000000;
    private boolean firstFrame = true;
    private int capabilities;
    private final Socket socket = new Socket();
    private static final int MAX_PENDING = 16;
    private final ArrayBlockingQueue<byte[]> requests = new ArrayBlockingQueue<>(MAX_PENDING);
    private Thread writer;
    private int pending;
    private boolean closed;
    private DataInputStream input;
    private OutputStream output;
    private byte[] jpeg = new byte[0];

    Connection(Automatic link) { automatic = link; }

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
            FileDescriptor fd = automatic.connect(pin, Integer.parseInt(fields[1]));
            input = new DataInputStream(new FileInputStream(fd));
            output = new FileOutputStream(fd);
            // AutoLink signals readiness only after authenticating the endpoint.
            if (input.readUnsignedByte() != 1) throw new IOException("Connection unavailable");
        } else openRelay(fields, pin);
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

    boolean tap(float x, float y, boolean right) {
        int a = Math.round(x * 65535), b = Math.round(y * 65535);
        return enqueue(new byte[]{(byte)(right ? 4 : 1), (byte)(a >> 8), (byte)a, (byte)(b >> 8), (byte)b});
    }

    boolean keyboardAvailable() { return (capabilities & KEYBOARD) != 0; }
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
        return enqueue(ByteBuffer.allocate(5 + text.length).put((byte)'T').putInt(text.length).put(text).array());
    }

    // Only the first n bytes are valid. Keep the buffer private to this session.
    int readFrame() throws IOException {
        if (writer == null) output.write(POLL);
        else synchronized (this) {
            if (closed) throw new IOException("Disconnected");
            // Each input request already earns one frame reply.
            if (pending == 0) {
                requests.add(firstFrame ? HELLO : POLL);
                pending++;
            }
        }
        int n = input.readInt();
        if (firstFrame && writer != null && (n & CAPABILITIES) != 0) {
            capabilities = n & (CAPABILITIES | KEYBOARD);
            n &= ~capabilities;
        }
        firstFrame = false;
        if (n < 0 || n > 16*1024*1024) throw new IOException("Invalid frame size");
        if (n > jpeg.length) jpeg = new byte[(n + 65535) & ~65535];
        input.readFully(jpeg, 0, n);
        if (writer != null) synchronized (this) { pending--; }
        return n;
    }

    byte[] jpeg() { return jpeg; }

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
