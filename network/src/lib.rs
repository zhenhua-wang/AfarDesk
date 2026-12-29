// SPDX-License-Identifier: GPL-2.0-or-later
//! One authenticated QUIC stream per session, exposed as an ordinary local socket.
//! QR codes carry an endpoint key and a hint into iroh's built-in relay list.
//! A scanned string can never supply an arbitrary server URL to this transport.
use futures_util::StreamExt;
use iroh::{
    Endpoint, RelayMode, RelayUrl,
    endpoint::{Connection, PathId, PathList, RecvStream, SendStream, presets},
};
use noq::StreamAffinity;
use std::{os::unix::net::UnixStream, time::Duration};
use tokio::{io, net::UnixStream as AsyncSocket, runtime::Builder, time::timeout};

// A strict peer never negotiates the old, unrestricted protocol. ALPN is
// authenticated by QUIC, before either side can send a credential or a frame.
const DIRECT: &[u8] = b"afardesk/1/direct";
const AUTOMATIC: &[u8] = b"afardesk/1";
const PATH_TIMEOUT: Duration = Duration::from_secs(10);

// Local interface only. Keep in sync with afarnet.h and Connection.java.
#[repr(u8)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Route {
    Checking = 0,
    Direct = 1,
    Relay = 2,
    NoDirect = 3,
}

#[cfg(test)]
mod tests;

fn relays() -> Vec<RelayUrl> {
    let mut urls = RelayMode::Default.relay_map().urls::<Vec<_>>();
    urls.sort();
    urls
}

fn route(paths: &PathList<'_>, pinned: Option<PathId>) -> Route {
    if let Some(id) = pinned {
        return if paths.get(id).is_some_and(|p| p.is_selected() && p.is_ip()) {
            Route::Direct
        } else {
            Route::NoDirect
        };
    }
    match paths.iter().find(|p| p.is_selected()) {
        Some(p) if p.is_ip() => Route::Direct,
        Some(p) if p.is_relay() => Route::Relay,
        _ => Route::Checking,
    }
}

struct Session {
    conn: Connection,
    tx: SendStream,
    rx: RecvStream,
    pinned: Option<PathId>,
}

impl Session {
    async fn prepare(conn: Connection, allow_relay: bool) -> Option<Self> {
        let pinned = match conn.alpn() {
            DIRECT => {
                let mut paths = conn.paths_stream();
                let path = timeout(
                    PATH_TIMEOUT,
                    paths.wait_any(|p| p.is_selected() && p.is_ip()),
                )
                .await
                .ok()??;
                Some(path.id())
            }
            AUTOMATIC if allow_relay => None,
            _ => return None,
        };
        let (tx, rx) = if conn.side().is_client() {
            conn.open_bi().await.ok()?
        } else {
            // The phone opens the stream by sending its credential.
            timeout(Duration::from_secs(12), conn.accept_bi())
                .await
                .ok()?
                .ok()?
        };
        if let Some(id) = pinned {
            // A path watcher alone is too late: queued frames and retransmits
            // could already have switched to the relay. Pin BOTH senders
            // before exposing the stream to the app. Never reset to Any.
            tx.set_affinity(StreamAffinity::Sticky(id)).ok()?;
            if route(&conn.paths(), pinned) != Route::Direct {
                return None;
            }
        }
        Some(Self {
            conn,
            tx,
            rx,
            pinned,
        })
    }

    async fn bridge(self, mut socket: AsyncSocket, mut report: impl FnMut(Route)) {
        let Self {
            conn,
            mut tx,
            mut rx,
            pinned,
        } = self;
        let (mut input, mut output) = socket.split();
        let watch = async {
            let mut paths = conn.paths_stream();
            while let Some(snapshot) = paths.next().await {
                let current = route(&snapshot, pinned);
                report(current);
                if current == Route::NoDirect {
                    break;
                }
            }
        };
        // EOF in either direction, or losing the pinned path, ends the session.
        tokio::select! {
            biased;
            _ = watch => {},
            _ = io::copy(&mut input, &mut tx) => {},
            _ = io::copy(&mut rx, &mut output) => {},
        }
        conn.close(0u32.into(), b"");
    }
}

#[cfg(not(target_os = "android"))]
mod desktop {
    use super::*;
    use iroh::SecretKey;
    use std::{
        os::fd::{IntoRawFd, RawFd},
        ptr,
        sync::{
            Arc, Mutex,
            atomic::{AtomicU8, Ordering},
        },
    };
    use tokio::{runtime::Runtime, sync::Notify};

    pub struct Host {
        endpoint: Endpoint,
        allow_relay: bool,
        route: Mutex<Arc<AtomicU8>>,
        stop: Notify,
        runtime: Runtime,
    }

    // The caller owns the two 32-byte arrays and the returned host handle.
    #[unsafe(no_mangle)]
    unsafe extern "C" fn afarnet_open(
        key: &[u8; 32],
        id: &mut [u8; 32],
        allow_relay: bool,
    ) -> *mut Host {
        let Ok(runtime) = Builder::new_multi_thread()
            .worker_threads(1)
            .enable_all()
            .build()
        else {
            return ptr::null_mut();
        };
        let builder = Endpoint::builder(presets::N0)
            .secret_key(SecretKey::from_bytes(key))
            .alpns(protocols(allow_relay));
        let Ok(endpoint) = runtime.block_on(builder.bind()) else {
            return ptr::null_mut();
        };
        *id = *endpoint.id().as_bytes();
        Box::into_raw(Box::new(Host {
            endpoint,
            allow_relay,
            route: Mutex::default(),
            stop: Notify::new(),
            runtime,
        }))
    }

    #[unsafe(no_mangle)]
    extern "C" fn afarnet_online(host: &Host) -> i32 {
        host.runtime.block_on(async {
            tokio::select! {
                _ = host.stop.notified() => -1,
                ready = timeout(Duration::from_secs(18), host.endpoint.online()) => {
                    if ready.is_err() { return -1; }
                    let addr = host.endpoint.addr();
                    relays().iter().position(|url| addr.relay_urls().any(|v| v == url))
                        .map_or(0, |i| i as i32 + 1)
                }
            }
        })
    }

    pub(super) fn protocols(allow_relay: bool) -> Vec<Vec<u8>> {
        // Server preference wins. Automatic is available only by mutual opt-in.
        if allow_relay {
            vec![AUTOMATIC.to_vec(), DIRECT.to_vec()]
        } else {
            vec![DIRECT.to_vec()]
        }
    }

    async fn accept(host: &Host) -> Option<RawFd> {
        while let Some(incoming) = host.endpoint.accept().await {
            let Ok(Ok(conn)) = timeout(Duration::from_secs(8), incoming).await else {
                continue;
            };
            let Some(session) = Session::prepare(conn, host.allow_relay).await else {
                continue;
            };
            let (local, remote) = UnixStream::pair().ok()?;
            remote.set_nonblocking(true).ok()?;
            let remote = AsyncSocket::from_std(remote).ok()?;
            // A previous bridge can still be finishing when we accept again.
            // Give each session a separate status cell.
            let route = Arc::new(AtomicU8::new(
                route(&session.conn.paths(), session.pinned) as u8
            ));
            *host.route.lock().ok()? = route.clone();
            tokio::spawn(session.bridge(remote, move |r| route.store(r as u8, Ordering::Relaxed)));
            return Some(local.into_raw_fd());
        }
        None
    }

    #[unsafe(no_mangle)]
    extern "C" fn afarnet_route(host: &Host) -> i32 {
        host.route
            .lock()
            .map(|r| r.load(Ordering::Relaxed) as i32)
            .unwrap_or(0)
    }

    #[unsafe(no_mangle)]
    extern "C" fn afarnet_accept(host: &Host, seconds: u32) -> RawFd {
        host.runtime.block_on(async {
            tokio::select! {
                _ = host.stop.notified() => -1,
                result = accept(host) => result.unwrap_or(-1),
                _ = tokio::time::sleep(Duration::from_secs(seconds as u64)), if seconds > 0 => -2,
            }
        })
    }

    #[unsafe(no_mangle)]
    extern "C" fn afarnet_stop(host: &Host) {
        host.stop.notify_one();
    }

    // Called only after disconnecting cancellation and joining any blocked accept.
    #[unsafe(no_mangle)]
    unsafe extern "C" fn afarnet_close(raw: *mut Host) {
        let host = unsafe { Box::from_raw(raw) };
        host.runtime.block_on(host.endpoint.close());
    }
}

#[cfg(any(target_os = "android", test))]
mod phone {
    use super::*;
    use iroh::{EndpointAddr, EndpointId, address_lookup::PkarrResolver, endpoint::ConnectOptions};
    use tokio::io::{AsyncReadExt, AsyncWriteExt};

    pub(super) async fn connect(
        ep: &Endpoint,
        addr: EndpointAddr,
        allow_relay: bool,
    ) -> Option<Connection> {
        let mut options = ConnectOptions::new();
        if allow_relay {
            options = options.with_additional_alpns(vec![AUTOMATIC.to_vec()]);
        }
        ep.connect_with_opts(addr, DIRECT, options)
            .await
            .ok()?
            .await
            .ok()
    }

    pub(super) fn run(
        id: [u8; 32],
        hint: i32,
        socket: UnixStream,
        allow_relay: bool,
        mut report: impl FnMut(Route),
    ) {
        let Ok(key) = EndpointId::from_bytes(&id) else {
            return;
        };
        let mut addr = EndpointAddr::new(key);
        if hint > 0
            && let Some(url) = relays().get(hint as usize - 1)
        {
            addr = addr.with_relay_url(url.clone());
        }
        let Ok(runtime) = Builder::new_current_thread().enable_all().build() else {
            return;
        };
        runtime.block_on(async {
            if socket.set_nonblocking(true).is_err() {
                return;
            }
            let Ok(mut socket) = AsyncSocket::from_std(socket) else {
                return;
            };
            // The client only needs to look up the desktop. Never publish its own location.
            let dial = async {
                let ep = Endpoint::builder(presets::Minimal)
                    .relay_mode(RelayMode::Default)
                    .address_lookup(PkarrResolver::n0_dns())
                    .bind()
                    .await
                    .ok()?;
                let conn = connect(&ep, addr, allow_relay).await?;
                Some((ep, conn))
            };
            // Java waits for a local ready byte before sending the credential.
            // Closing the app socket during dialing cancels the connection immediately.
            let result = tokio::select! {
                _ = socket.read_u8() => return,
                result = timeout(Duration::from_secs(16), dial) => result,
            };
            if let Ok(Some((ep, conn))) = result {
                let strict = conn.alpn() == DIRECT;
                let session = tokio::select! {
                    _ = socket.read_u8() => return,
                    result = Session::prepare(conn, allow_relay) => result,
                };
                if let Some(session) = session {
                    if socket.write_u8(1).await.is_ok() {
                        session.bridge(socket, report).await;
                    }
                } else if strict {
                    report(Route::NoDirect);
                }
                ep.close().await;
            }
        })
    }
}

#[cfg(target_os = "android")]
mod android {
    use super::*;
    use jni_sys::{JNIEnv, JavaVM, jboolean, jbyteArray, jint, jobject};
    use std::{os::fd::FromRawFd, ptr, sync::Once};

    #[unsafe(no_mangle)]
    unsafe extern "system" fn Java_org_afardesk_AutoLink_forward(
        env: *mut JNIEnv,
        link: jobject,
        app: jobject,
        peer: jbyteArray,
        hint: jint,
        fd: jint,
        allow_relay: jboolean,
    ) {
        // The Java side transfers ownership of a socket-pair fd and passes the
        // Application context, never an Activity, for Android's DNS resolver.
        let socket = unsafe { UnixStream::from_raw_fd(fd) };
        let mut id = [0u8; 32];
        static INIT: Once = Once::new();
        let field = unsafe {
            let jni = &**env;
            if jni.GetArrayLength.unwrap()(env, peer) != 32 {
                return;
            }
            jni.GetByteArrayRegion.unwrap()(env, peer, 0, 32, id.as_mut_ptr().cast());
            INIT.call_once(|| {
                let mut vm: *mut JavaVM = ptr::null_mut();
                if jni.GetJavaVM.unwrap()(env, &mut vm) == 0 {
                    let context = jni.NewGlobalRef.unwrap()(env, app);
                    if !context.is_null() {
                        iroh::dns::install_android_jni_context(vm.cast(), context.cast());
                    }
                }
            });
            let class = jni.GetObjectClass.unwrap()(env, link);
            if class.is_null() {
                return;
            }
            jni.GetFieldID.unwrap()(env, class, c"route".as_ptr(), c"I".as_ptr())
        };
        if field.is_null() {
            return;
        }
        // The current-thread runtime keeps the local JNI reference and JNIEnv
        // on the calling Java thread. No per-frame JNI calls or global listener.
        phone::run(id, hint, socket, allow_relay == 1, |route| unsafe {
            (**env).SetIntField.unwrap()(env, link, field, route as jint);
        });
    }
}
