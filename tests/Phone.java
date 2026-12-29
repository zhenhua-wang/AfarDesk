// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import java.awt.image.BufferedImage;
import java.io.*;
import java.nio.file.*;
import javax.imageio.ImageIO;
import javax.net.ssl.SSLException;

public class Phone {
    static String scan(String[] args) throws Exception {
        BufferedImage qr = ImageIO.read(new File(args[0]));
        int w = qr.getWidth(), h = qr.getHeight();
        byte[] y = new byte[w*h];
        for (int i = 0; i < y.length; i++)
            y[i] = (byte)qr.getRGB(i%w, i/w);
        String value = Scanner.decode(y, w, h);
        if (value == null) throw new AssertionError("QR unreadable");
        if (args[1].equals("scan")) {
            int stride = w * 3;
            byte[] frame = new byte[stride * (h + 48)];
            for (int row = 0; row < h; row++)
                System.arraycopy(y, row * w, frame, (row + 24) * stride + w, w);
            if (!value.equals(Scanner.decode(frame, stride, h + 48, w)))
                throw new AssertionError("Centered QR unreadable");
            if (Scanner.decode(frame, stride, h + 48, w / 2) != null)
                throw new AssertionError("Scanner read beyond the finder");
        }
        return value;
    }

    public static void main(String[] args) throws Exception {
        if (args[1].equals("scan")) {
            if (!args[2].equals(scan(args))) throw new AssertionError("QR content changed");
            return;
        }
        Path saved = Path.of(args[2]);
        boolean reconnect = args[1].equals("resume") || args[1].equals("revoked");
        String value = reconnect ? Files.readString(saved) : scan(args);
        try (Connection strict = new Connection(null, false)) {
            try {
                strict.open(value, null);
                throw new AssertionError("Custom relay bypassed direct-only policy");
            } catch (Connection.RelayDisabled expected) {
                if (strict.route() != Connection.CHECKING) throw new AssertionError("Reported blocked relay as connected");
            }
        }
        String[] fields = value.split("[|]");
        if (args[1].equals("pin")) fields[3] = "0".repeat(64);
        if (args[1].equals("token")) fields[4] = "0".repeat(64);
        try (Connection link = new Connection(null, true)) {
            try {
                boolean control = link.open(String.join("|", fields), (profile, hostname) -> {
                    if (args[1].equals("save-failed")) throw new IOException("Storage failure");
                    if (hostname.isEmpty()) throw new AssertionError("Missing computer name");
                    if (!profile.startsWith("saved2|") || profile.contains(fields[4]))
                        throw new AssertionError("Invitation persisted");
                    Files.writeString(saved, profile);
                });
                if (control) throw new AssertionError("Unexpected control");
                if (link.route() != Connection.RELAY) throw new AssertionError("Missing custom relay label");
            } catch (IOException e) {
                if (args[1].equals("pin") && e instanceof SSLException) return;
                if (args[1].matches("token|replay|revoked|save-failed")) return;
                throw e;
            }
            if (!args[1].matches("ok|resume")) throw new AssertionError("Invalid credential accepted");
            for (int i = 0; i < 3; i++) {
                int length = link.readFrame();
                if (i > 0) {
                    if (length != 0) throw new AssertionError("Redundant frame");
                    continue;
                }
                BufferedImage frame = ImageIO.read(new ByteArrayInputStream(link.jpeg(), 0, length));
                if (frame.getWidth() != 320 || frame.getHeight() != 240 ||
                    ((frame.getRGB(20,20)>>16)&255) < 230) throw new AssertionError("Bad frame");
            }
        }
    }
}
