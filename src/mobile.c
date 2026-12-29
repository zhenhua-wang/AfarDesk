// SPDX-License-Identifier: GPL-2.0-or-later
#include "mobile.h"
#include "afarnet.h"
#include "frame-diff.h"
#include "pairing.h"
#include "keyboard.h"
#include "x11-capture.h"
#include <errno.h>
#include <openssl/pem.h>
#include <gio/gio.h>
#include <gst/app/gstappsink.h>
#include <gst/video/video.h>
#include <openssl/ssl.h>
#include <openssl/rand.h>
#include <turbojpeg.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#ifdef HAVE_SYSTEMD
#include <systemd/sd-daemon.h>
#endif

static Mobile mobile;
static Capture capture;
static GMutex capture_mutex;
static GCond capture_ready;
static gboolean changing_capture;
static int viewer_fd = -1;
static GThread *worker;
static GCancellable *cancel;

static void report(const char *state) {
#ifdef HAVE_SYSTEMD
    if (mobile.release_capture) sd_notifyf(0, "STATUS=AfarDesk %s", state);
#endif
    g_print("%s\n", state);
    fflush(stdout);
}

static void hex(const unsigned char *data, int count, char *out) {
    for (int i = 0; i < count; i++)
        g_snprintf(out + 2*i, 3, "%02x", data[i]);
}

typedef struct {
    SSL_CTX *ctx;
    AfarNet *net;
    char room[33], pin[65], token[65], invitation[65];
    const char *network_key;
    gint64 expires;
    gboolean saved;
    HostStatus failure;
} Pairing;

// Renew the certificate on each launch. The phone pins the stable public key.
static gboolean identity(Pairing *p) {
    EVP_PKEY *key = NULL;
    if (p->saved) {
        g_autofree char *pem = g_key_file_get_string(mobile.file, "pair", "key", NULL);
        g_autofree char *room = g_key_file_get_string(mobile.file, "pair", "room", NULL);
        g_autofree char *token = g_key_file_get_string(mobile.file, "pair", "token", NULL);
        if (!pem || !room || !token ||
            !g_regex_match_simple("^[0-9a-f]{32}\\z", room, 0, 0) ||
            !g_regex_match_simple("^[0-9a-f]{64}\\z", token, 0, 0)) return FALSE;
        g_strlcpy(p->room, room, sizeof p->room);
        g_strlcpy(p->token, token, sizeof p->token);
        BIO *input = BIO_new_mem_buf(pem, -1);
        if (input) key = PEM_read_bio_PrivateKey(input, NULL, NULL, NULL);
        BIO_free(input);
    } else {
        unsigned char random[80];
        if (RAND_bytes(random, sizeof random) != 1) return FALSE;
        hex(random, 16, p->room);
        hex(random+16, 32, p->token);
        hex(random+48, 32, p->invitation);
        key = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "prime256v1");
        BIO *out = BIO_new(BIO_s_mem());
        if (!key || !out || !PEM_write_bio_PrivateKey(out, key, NULL, NULL, 0, NULL, NULL)) {
            BIO_free(out);
            EVP_PKEY_free(key);
            return FALSE;
        }
        char *buffer;
        long size = BIO_get_mem_data(out, &buffer);
        g_autofree char *pem = g_strndup(buffer, size);
        BIO_free(out);
        g_key_file_set_string(mobile.file, "pair", "key", pem);
        g_key_file_set_string(mobile.file, "pair", "room", p->room);
        g_key_file_set_string(mobile.file, "pair", "token", p->token);
        g_key_file_set_string(mobile.file, "pair", "relay", mobile.relay);
    }
    SSL_CTX *ctx = p->ctx;
    X509 *cert = X509_new();
    unsigned char digest[32];
    X509_NAME *name = X509_NAME_new();
    unsigned char *der = NULL;
    int der_size = key ? i2d_PUBKEY(key, &der) : 0;
    gboolean ok = der_size > 0 && cert && name && key && X509_set_version(cert, 2) &&
        ASN1_INTEGER_set(X509_get_serialNumber(cert), 1) &&
        X509_gmtime_adj(X509_getm_notBefore(cert), -300) &&
        X509_gmtime_adj(X509_getm_notAfter(cert), 86400) &&
        X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC,
                                  (unsigned char *)"AfarDesk", -1, -1, 0) &&
        X509_set_subject_name(cert, name) && X509_set_issuer_name(cert, name) && X509_set_pubkey(cert, key) &&
        X509_sign(cert, key, EVP_sha256()) > 0 &&
        EVP_Digest(der, der_size, digest, NULL, EVP_sha256(), NULL) &&
        SSL_CTX_use_certificate(ctx, cert) && SSL_CTX_use_PrivateKey(ctx, key);
    if (ok) hex(digest, 32, p->pin);
    OPENSSL_free(der);
    EVP_PKEY_free(key);
    X509_NAME_free(name);
    X509_free(cert);
    return ok;
}

typedef struct {
    guint button, value;
    char text[];
} Input;

// Clipboard delivery is asynchronous. Serialize later input on the main
// loop so a second commit cannot replace the first before it is requested.
static GQueue deferred;
static guint paste_wait;
static gboolean awaiting_transfer;

static gboolean drain(gpointer unused);

static gboolean dispatch(gpointer data) {
    g_autofree Input *event = data;
    if (paste_wait) {
        if (deferred.length < 32) g_queue_push_tail(&deferred, g_steal_pointer(&event));
    } else if (event->button) {
        if (capture.tap) capture.tap(event->value >> 16, event->value & 0xffff, event->button);
    } else if (capture.keyboard) {
        // A window that does not handle paste must not block input forever.
        if (event->value == KEY_PASTE) {
            awaiting_transfer = TRUE;
            paste_wait = g_timeout_add(750, drain, NULL);
        }
        capture.keyboard(event->value, event->text);
    }
    return G_SOURCE_REMOVE;
}

static gboolean drain(gpointer unused G_GNUC_UNUSED) {
    paste_wait = 0;
    while (!paste_wait && !g_queue_is_empty(&deferred)) dispatch(g_queue_pop_head(&deferred));
    return G_SOURCE_REMOVE;
}

void mobile_paste_consumed(void) {
    if (!paste_wait || !awaiting_transfer) return;
    awaiting_transfer = FALSE;
    g_source_remove(paste_wait);
    // Let the receiving application process the transfer before Enter or a
    // focus change. Selection providers can receive multiple format requests.
    paste_wait = g_timeout_add(24, drain, NULL);
}

static void clear_input(void) {
    g_clear_handle_id(&paste_wait, g_source_remove);
    g_queue_clear_full(&deferred, g_free);
}

static gboolean read_bytes(BIO *channel, unsigned char *buffer, int size) {
    while (size > 0) {
        int n = BIO_read(channel, buffer, size);
        if (n <= 0) return FALSE;
        size -= n;
        buffer += n;
    }
    return TRUE;
}

static gboolean write_bytes(BIO *channel, const void *buffer, int size) {
    const unsigned char *data = buffer;
    while (size > 0) {
        int n = BIO_write(channel, data, size);
        if (n <= 0) return FALSE;
        data += n;
        size -= n;
    }
    return TRUE;
}

typedef struct {
    tjhandle encoder;
    unsigned char *jpeg;
    size_t size;
    FrameHistory history;
    GByteArray *patches;
} Frame;

enum { MAX_FRAME_BYTES = 16 * 1024 * 1024 };

// The high bit of the length identifies one atomic update. All integers
// are big endian: signed dy (16), count (16), scroll bounds if dy != 0
// (x, y, w, h, 16 each), then x (16), y (16), length (32) and JPEG data
// per rectangle. Older viewers only get full JPEGs.
static int compress_frame(Frame *out, Pixels pixels, int sample) {
    FrameUpdate update = frame_changes(&out->history, pixels, sample);
    if (!update.count) return 0;
    gboolean full = update.count == 1 && update.rects[0].width == pixels.width &&
                    update.rects[0].height == pixels.height;
    g_byte_array_set_size(out->patches, 0);
    if (!full) {
        FrameRect r = update.scroll;
        guint16 header[] = {GUINT16_TO_BE((guint16)update.dy), GUINT16_TO_BE(update.count),
                            GUINT16_TO_BE(r.x), GUINT16_TO_BE(r.y),
                            GUINT16_TO_BE(r.width), GUINT16_TO_BE(r.height)};
        g_byte_array_append(out->patches, (guint8 *)header, update.dy ? sizeof header : 4);
    }
    for (int i = 0; i < update.count; i++) {
        FrameRect r = update.rects[i];
        const guint8 *data = pixels.data + (gssize)r.y * pixels.stride + 4 * r.x;
        if (tj3Compress8(out->encoder, data, r.width, pixels.stride, r.height,
                         TJPF_BGRX, &out->jpeg, &out->size) || out->size > MAX_FRAME_BYTES) return -1;
        if (full) return (int)out->size;
        guint32 header[] = {GUINT32_TO_BE(((guint32)r.x << 16) | r.y), GUINT32_TO_BE(out->size)};
        if (out->patches->len + sizeof header + out->size > MAX_FRAME_BYTES) return -1;
        g_byte_array_append(out->patches, (guint8 *)header, sizeof header);
        g_byte_array_append(out->patches, out->jpeg, out->size);
    }
    return out->patches->len;
}

static int encode(Frame *out, GstSample *sample, int step) {
    GstVideoInfo info;
    GstVideoFrame frame;
    if (!gst_video_info_from_caps(&info, gst_sample_get_caps(sample)) ||
        info.width != capture.width || info.height != capture.height ||
        !gst_video_frame_map(&frame, &info, gst_sample_get_buffer(sample), GST_MAP_READ)) {
        if (!mobile.release_capture) g_main_loop_quit(mobile.loop);
        return -1;
    }
    Pixels pixels = {GST_VIDEO_FRAME_PLANE_DATA(&frame, 0), info.width, info.height,
                     GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0)};
    int length = pixels.stride < info.width * 4 ? -1 : compress_frame(out, pixels, step);
    gst_video_frame_unmap(&frame);
    return length;
}

typedef struct {
    BIO *channel;
    int fd, pending;
    gint64 next_frame, interactive_until;
    guint32 capabilities, announce;
    int sample_step;
    CaptureRate rate;
} Stream;

enum { PASTE = 0x08000000, SCROLL = 0x10000000, CAPABILITIES = 0x20000000, KEYBOARD = 0x40000000 };

// Keep all BIO operations on this worker. TLS can have decrypted input even
// when the underlying socket isn't readable.
static int stream_ready(Stream *stream, gushort events, int timeout) {
    if (BIO_pending(stream->channel) > 0) return G_IO_IN;
    GPollFD io = {stream->fd, events, 0};
    int n;
    do n = g_poll(&io, 1, timeout); while (n < 0 && errno == EINTR);
    return n < 0 ? G_IO_ERR : io.revents;
}

static gboolean receive_request(Stream *stream, gboolean allow_input) {
    unsigned char request[5];
    if (!read_bytes(stream->channel, request, sizeof request)) return FALSE;
    stream->pending++;
    if (!request[0]) {
        // Keep the original keyboard handshake intact. Older viewers interpret
        // any extra capability bits as part of the JPEG length.
        if (!memcmp(request, "\0ROI", 4) && (request[4] == 1 || request[4] == 2 || request[4] == 4)) {
            // View-only clients can also opt into partial JPEGs.
            stream->sample_step = request[4];
        } else if (!allow_input && capture.tap && !memcmp(request, "\0KBD\1", 5)) {
            stream->capabilities = CAPABILITIES | (capture.keyboard ? KEYBOARD : 0);
            stream->announce = stream->capabilities;
        } else if (allow_input && stream->capabilities && !memcmp(request, "\0EXT\1", 5)) {
            if (capture.scroll) stream->capabilities |= SCROLL;
            if (capture.keyboard && capture.paste) stream->capabilities |= PASTE;
            stream->announce = stream->capabilities;
        }
        return TRUE;
    }
    guint32 value;
    memcpy(&value, request + 1, sizeof value);
    value = GUINT32_FROM_BE(value);
    // The pointer byte is a single RFB button mask. Never accept combinations.
    gboolean tap = request[0] == 1 || request[0] == 4 ||
        ((stream->capabilities & SCROLL) && (request[0] == 8 || request[0] == 16));
    guint size = 0;
    if (tap) {
        if (!allow_input) return TRUE;
    } else {
        if (!allow_input || !(stream->capabilities & KEYBOARD)) return FALSE;
        if (request[0] == 'T' || (request[0] == 'P' && (stream->capabilities & PASTE))) {
            if (!value || value > 4096) return FALSE;
            size = value;
        } else if (request[0] != 'K' || !keyboard_key_allowed(value)) return FALSE;
    }
    g_autofree Input *event = g_malloc0(sizeof *event + size + 1);
    event->button = tap ? request[0] : 0;
    if (!size) event->value = value;
    else if (!read_bytes(stream->channel, (unsigned char *)event->text, size) ||
             !keyboard_text_valid(event->text, size)) return FALSE;
    if (request[0] == 'P') {
        if (g_str_is_ascii(event->text)) return FALSE;
        event->value = KEY_PASTE;
    }
    g_main_context_invoke(NULL, dispatch, g_steal_pointer(&event));
    // Give the compositor a frame to repaint, then sample quickly during feedback.
    gint64 now = g_get_monotonic_time();
    capture_rate(&stream->rate, capture.pipeline, now, TRUE);
    stream->next_frame = now + 20000;
    stream->interactive_until = stream->next_frame + 120000;
    return TRUE;
}

// A slow receiver can fill the socket partway through a JPEG. Read input
// between TLS-sized chunks, but finish this image before writing their replies.
static gboolean send_frame(Stream *stream, const unsigned char *data, int size, gboolean allow_input) {
    if (!allow_input || size <= 16384) return write_bytes(stream->channel, data, size);
    while (size && stream->pending < 16) {
        int ready = stream_ready(stream, G_IO_IN | G_IO_OUT, 15000);
        if (ready & G_IO_IN) {
            if (!receive_request(stream, TRUE)) return FALSE;
            continue;
        }
        int chunk = MIN(size, 16384);
        if (!(ready & G_IO_OUT) || !write_bytes(stream->channel, data, chunk)) return FALSE;
        data += chunk;
        size -= chunk;
    }
    return write_bytes(stream->channel, data, size);
}

static void stream_frames(BIO *channel, int fd, AfarNet *net) {
    Frame frame = {.encoder = tj3Init(TJINIT_COMPRESS)};
    if (!frame.encoder) return;
    frame.patches = g_byte_array_new();
    tj3Set(frame.encoder, TJPARAM_SUBSAMP, TJSAMP_420);
    tj3Set(frame.encoder, TJPARAM_QUALITY, 72);
    tj3Set(frame.encoder, TJPARAM_FASTDCT, 1);
    Stream stream = {.channel = channel, .fd = fd};
    // X11 stops reading the screen entirely while the phone is disconnected.
    if (capture.pipeline) gst_element_set_state(capture.pipeline, GST_STATE_PLAYING);
    gboolean allow_input = FALSE;
    const gint64 idle_interval = G_TIME_SPAN_SECOND / 10;
    gint64 reply_due = 0;
    int last_route = -1;
    while (stream.pending || receive_request(&stream, allow_input)) {
        // Polls continue even on a static screen. Only publish changes, and
        // never advertise a connected device before credential validation.
        if (net) {
            int route = afarnet_route(net);
            if (route == AFAR_NO_DIRECT) break;
            if (last_route != route) {
                last_route = route;
                report(route == AFAR_DIRECT ? "direct" : route == AFAR_RELAY ? "relay" : "paired");
            }
        }
        guint32 flags = stream.announce;
        stream.announce = 0;
        gint64 delay = stream.next_frame - g_get_monotonic_time();
        if (stream.pending > 1 || (delay > 0 && stream_ready(&stream, G_IO_IN, (delay + 999) / 1000))) {
            // Preserve one response per request without sending a stale JPEG.
            stream.pending--;
            guint32 empty = GUINT32_TO_BE(flags);
            if (!write_bytes(channel, &empty, sizeof empty)) break;
            continue;
        }
        gint64 start = g_get_monotonic_time();
        GstClockTime wait = !frame.jpeg && capture.pipeline ? GST_SECOND : 0;
        g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample(capture.sink, wait);
        if (!sample && !frame.jpeg) {
            // Wayland may only produce another buffer after the desktop changes.
            sample = gst_base_sink_get_last_sample(GST_BASE_SINK(capture.sink));
            if (!sample) break;
        }
        int length = sample ? encode(&frame, sample, stream.sample_step) : 0;
        if (length < 0) break;
        capture_rate(&stream.rate, capture.pipeline, start, length > 0);
        // A late capture should not cost another network round trip. Keep
        // this poll pending briefly. Any input wakes stream_ready above.
        if (!length && !flags && !stream.rate.idle && start < reply_due) {
            stream.next_frame = MIN(reply_due, start + 10000);
            continue;
        }
        stream.pending--;
        reply_due = start + idle_interval;
        stream.next_frame = stream.rate.idle ? reply_due :
            start + (!length || start < stream.interactive_until ? 20000 : 50000);
        gboolean partial = length && frame.patches->len;
        guint32 size = GUINT32_TO_BE((guint32)length | flags | (partial ? 0x80000000u : 0));
        if (!write_bytes(channel, &size, sizeof size) ||
            !send_frame(&stream, partial ? frame.patches->data : frame.jpeg, length, allow_input)) break;
        allow_input = capture.tap != NULL;
    }
    if (stream.rate.idle && !mobile.release_capture)
        capture_rate(&stream.rate, capture.pipeline, g_get_monotonic_time(), TRUE);
    tj3Free(frame.jpeg);
    tj3Destroy(frame.encoder);
    frame_history_clear(&frame.history);
    g_byte_array_unref(frame.patches);
}

static void interrupt_socket(GCancellable *source G_GNUC_UNUSED, gpointer data) {
    shutdown(GPOINTER_TO_INT(data), SHUT_RDWR);
}

// The worker borrows the sink only between these two main-thread transitions.
static gboolean change_capture(GSourceFunc task, int fd) {
    g_mutex_lock(&capture_mutex);
    viewer_fd = fd;
    changing_capture = TRUE;
    g_mutex_unlock(&capture_mutex);
    g_main_context_invoke(NULL, task, NULL);
    g_mutex_lock(&capture_mutex);
    while (changing_capture && !g_cancellable_is_cancelled(cancel))
        g_cond_wait(&capture_ready, &capture_mutex);
    gboolean ready = !g_cancellable_is_cancelled(cancel);
    g_mutex_unlock(&capture_mutex);
    return ready;
}

// A portal can close even before the first frame arrives.
void mobile_disconnect(void) {
    g_mutex_lock(&capture_mutex);
    if (viewer_fd >= 0) {
        shutdown(viewer_fd, SHUT_RDWR);
        changing_capture = FALSE;
        g_cond_signal(&capture_ready);
    }
    g_mutex_unlock(&capture_mutex);
}

static gboolean release_capture(gpointer unused G_GNUC_UNUSED) {
    clear_input();
    mobile.release_capture();
    mobile_ready((Capture){0});
    return G_SOURCE_REMOVE;
}

static gboolean reset_input(gpointer unused G_GNUC_UNUSED) {
    clear_input();
    if (capture.cancel_input) capture.cancel_input(NULL);
    return G_SOURCE_REMOVE;
}

static gboolean authenticate_phone(Pairing *p, BIO *channel, int fd) {
    unsigned char received[64];
    if (!read_bytes(channel, received, sizeof received) ||
        (p->expires && g_get_monotonic_time() >= p->expires) ||
        CRYPTO_memcmp(received, p->saved ? p->token : p->invitation, sizeof received))
        return FALSE;
    if (!p->saved) {
        p->failure = HOST_PAIRING;
        OPENSSL_cleanse(p->invitation, sizeof p->invitation);
    }
    if (!capture.sink) {
        if (!change_capture(mobile.request_capture, fd)) return FALSE;
        if (!capture.sink) return change_capture(release_capture, -1);
    }
    if (!p->saved) {
        const char *hostname = g_get_host_name();
        unsigned char length = MIN(strlen(hostname), 255);
        if (!write_bytes(channel, p->token, 64) || !write_bytes(channel, &length, 1) ||
            !write_bytes(channel, hostname, length) ||
            !read_bytes(channel, received, 1) || received[0] != 1) return FALSE;
        if (p->network_key) {
            g_key_file_set_string(mobile.file, "pair", "key", p->network_key);
            g_key_file_set_string(mobile.file, "pair", "token", p->token);
            g_key_file_set_string(mobile.file, "pair", "relay", AUTO_RELAY);
        }
        g_key_file_set_boolean(mobile.file, "pair", "allow-relay", mobile.allow_relay);
        if (!pairing_save(mobile.file)) {
            p->failure = HOST_CONFIG;
            return FALSE;
        }
        p->saved = TRUE;
        p->expires = 0;
        p->failure = HOST_NETWORK;
    }
    if (!p->net) report("relay");
    unsigned char mode = capture.tap != NULL;
    if (write_bytes(channel, &mode, 1)) stream_frames(channel, fd, p->net);
    if (mobile.release_capture) change_capture(release_capture, -1);
    else {
        capture_idle_x11(capture.pipeline, capture.sink);
        g_main_context_invoke(NULL, reset_input, NULL);
    }
    return TRUE;
}

static gboolean rendezvous(Pairing *p, int fd) {
    char header[36], reply;
    int yes = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof yes);
    // GSocket uses nonblocking descriptors. Switch to blocking I/O for OpenSSL.
    if (fcntl(fd, F_SETFL, 0) < 0) return FALSE;
    struct timeval timeout = {10, 0};
    if (setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout) ||
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout)) return FALSE;
    g_snprintf(header, sizeof header, "H%s\n", p->room);
    if (send(fd, header, 34, 0) != 34 || recv(fd, &reply, 1, 0) != 1 || reply != 'R') return FALSE;
    if (p->saved) report("waiting");
    else g_print("afar2|%s|%s|%s|%s\n", mobile.relay, p->room, p->pin, p->invitation);
    if (!p->saved) p->failure = HOST_PAIRING;
    fflush(stdout);
    timeout.tv_sec = 125;
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout) ||
        recv(fd, &reply, 1, 0) != 1 || reply != 'J') return FALSE;
    timeout.tv_sec = 15;
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout)) return FALSE;
    BIO *channel = BIO_new_ssl(p->ctx, 0);
    BIO *socket = BIO_new_socket(fd, BIO_NOCLOSE);
    if (!channel || !socket) {
        BIO_free(channel);
        BIO_free(socket);
        return FALSE;
    }
    BIO_push(channel, socket);
    gboolean ok = BIO_do_handshake(channel) == 1 && authenticate_phone(p, channel, fd);
    BIO_free_all(channel);
    return ok;
}

static gboolean serve_phone(Pairing *p) {
    g_autoptr(GSocketClient) client = g_socket_client_new();
    g_socket_client_set_enable_proxy(client, FALSE);
    g_socket_client_set_timeout(client, 10);
    g_autoptr(GSocketConnection) conn = g_socket_client_connect_to_host(client, mobile.relay, 8443, cancel, NULL);
    if (!conn) return FALSE;

    int fd = g_socket_get_fd(g_socket_connection_get_socket(conn));
    gulong handler = g_cancellable_connect(cancel, G_CALLBACK(interrupt_socket), GINT_TO_POINTER(fd), NULL);
    gboolean connected = handler && rendezvous(p, fd);
    g_cancellable_disconnect(cancel, handler);
    return connected;
}

static void stop_network(GCancellable *source G_GNUC_UNUSED, gpointer host) {
    afarnet_stop(host);
}

static void serve_automatic(Pairing *p) {
    unsigned char key[32], id[32];
    g_autofree char *stored = g_key_file_get_string(mobile.file, "pair", "key", NULL);
    if (p->saved) {
        p->failure = HOST_CONFIG;
        g_autofree char *token = g_key_file_get_string(mobile.file, "pair", "token", NULL);
        if (!stored || !token || !g_regex_match_simple("^[0-9a-f]{64}\\z", token, 0, 0)) return;
        gsize length;
        g_autofree guchar *bytes = g_base64_decode(stored, &length);
        if (length != sizeof key) return;
        memcpy(key, bytes, sizeof key);
        g_strlcpy(p->token, token, sizeof p->token);
        p->failure = HOST_NETWORK;
    } else {
        unsigned char secret[32];
        if (RAND_bytes(key, sizeof key) != 1 || RAND_bytes(secret, sizeof secret) != 1) return;
        hex(secret, sizeof secret, p->token);
        stored = g_base64_encode(key, sizeof key);
        p->network_key = stored;
    }
    AfarNet *host = p->net = afarnet_open(key, id, mobile.allow_relay);
    OPENSSL_cleanse(key, sizeof key);
    if (!host) return;
    hex(id, sizeof id, p->pin);
    gulong stop = g_cancellable_connect(cancel, G_CALLBACK(stop_network), host, NULL);
    int hint = stop ? afarnet_online(host) : -1;
    while (hint >= 0 && !g_cancellable_is_cancelled(cancel)) {
        gint64 now = g_get_monotonic_time();
        if (p->saved) report("waiting");
        else if (now >= p->expires) {
            unsigned char invitation[32];
            if (RAND_bytes(invitation, sizeof invitation) != 1) break;
            hex(invitation, sizeof invitation, p->invitation);
            p->expires = now + 120 * G_TIME_SPAN_SECOND;
            g_print("afar3|%d|%s|%s\n", hint, p->pin, p->invitation);
        }
        fflush(stdout);
        unsigned int remaining = p->saved ? 0 : (p->expires - now + 999999) / G_TIME_SPAN_SECOND;
        int fd = afarnet_accept(host, remaining);
        if (fd == -2) continue; // Refresh an unused invitation.
        if (fd < 0) break;
        struct timeval timeout = {15, 0};
        gulong handler = g_cancellable_connect(cancel, G_CALLBACK(interrupt_socket), GINT_TO_POINTER(fd), NULL);
        // iroh has already authenticated the computer key and encrypted this stream.
        if (handler && !setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout) &&
            !setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout)) {
            BIO *channel = BIO_new_socket(fd, BIO_NOCLOSE);
            if (channel) authenticate_phone(p, channel, fd);
            BIO_free(channel);
        }
        g_cancellable_disconnect(cancel, handler);
        close(fd);
        if (!p->saved && !p->invitation[0]) break;
    }
    g_cancellable_disconnect(cancel, stop);
    afarnet_close(host);
}

static gpointer run(gpointer unused G_GNUC_UNUSED) {
    Pairing p = {.saved = g_key_file_has_group(mobile.file, "pair"), .failure = HOST_NETWORK};
    if (!strcmp(mobile.relay, AUTO_RELAY)) serve_automatic(&p);
    else if ((p.ctx = SSL_CTX_new(TLS_server_method())) &&
             SSL_CTX_set_min_proto_version(p.ctx, TLS1_2_VERSION) && identity(&p)) {
        while (!g_cancellable_is_cancelled(cancel)) {
            gboolean connected = serve_phone(&p);
            if (!p.saved || g_cancellable_is_cancelled(cancel)) break;
            if (!connected) {
                report("retrying");
                g_usleep(G_USEC_PER_SEC);
            }
        }
    } else if (p.saved) p.failure = HOST_CONFIG;
    if (g_cancellable_is_cancelled(cancel)) p.failure = HOST_OK;
    else {
        report("failed");
        g_main_loop_quit(mobile.loop);
    }
    SSL_CTX_free(p.ctx);
    return GINT_TO_POINTER(p.failure);
}

// Start on the main loop so even an immediately invalid profile can quit it.
static gboolean start_worker(gpointer unused G_GNUC_UNUSED) {
    worker = g_thread_new("phone", run, NULL);
    return G_SOURCE_REMOVE;
}

void mobile_start(Mobile options) {
    mobile = options;
    cancel = g_cancellable_new();
    if (mobile.request_capture) g_idle_add(start_worker, NULL);
}

void mobile_ready(Capture options) {
    // A service starts capture only once the phone has authenticated.
    if (!mobile.release_capture) capture_idle_x11(options.pipeline, options.sink);
    g_mutex_lock(&capture_mutex);
    capture = options;
    changing_capture = FALSE;
    g_cond_signal(&capture_ready);
    g_mutex_unlock(&capture_mutex);
    if (!worker) start_worker(NULL);
}

HostStatus mobile_stop(void) {
    if (!cancel) return HOST_OK;
    clear_input();
    g_cancellable_cancel(cancel);
    g_mutex_lock(&capture_mutex);
    g_cond_signal(&capture_ready);
    g_mutex_unlock(&capture_mutex);
    HostStatus result = worker ? GPOINTER_TO_INT(g_thread_join(worker)) : HOST_OK;
    g_clear_object(&cancel);
    return result;
}
