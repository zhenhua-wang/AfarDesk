// SPDX-License-Identifier: GPL-2.0-or-later
package org.afardesk;

import com.google.zxing.*;
import com.google.zxing.common.HybridBinarizer;
import com.google.zxing.qrcode.QRCodeReader;

final class Scanner {
    static String decode(byte[] luminance, int width, int height) {
        return decode(luminance, width, height, Math.min(width, height));
    }

    static String decode(byte[] luminance, int width, int height, int side) {
        PlanarYUVLuminanceSource source = new PlanarYUVLuminanceSource(
            luminance, width, height, (width - side) / 2, (height - side) / 2, side, side, false);
        BinaryBitmap image = new BinaryBitmap(new HybridBinarizer(source));
        QRCodeReader reader = new QRCodeReader();
        try {
            return reader.decode(image).getText();
        } catch (ReaderException first) {
            // Finder patterns can be ambiguous in scan order. Reuse the binary
            // image for a second pass without touching the camera's NV21 buffer.
            try {
                image.getBlackMatrix().rotate180();
                return reader.decode(image).getText();
            } catch (ReaderException ignored) { return null; }
        }
    }
}
