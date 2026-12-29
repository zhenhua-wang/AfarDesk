// SPDX-License-Identifier: GPL-2.0-or-later
//! One authenticated QUIC stream per session, exposed as an ordinary local socket.
//! QR codes carry an endpoint key and a hint into iroh's built-in relay list.
//! A scanned string can never supply an arbitrary server URL to this transport.
use iroh::{
    Endpoint, RelayMode, RelayUrl,
    endpoint::{Connection, RecvStream, SendStream, presets},
};
use std::{os::unix::net::UnixStream, time::Duration};
use tokio::{io, net::UnixStream as AsyncSocket, runtime::Builder, time::timeout};

const ALPN: &[u8] = b"afardesk/1";

#[cfg(test)]
mod tests;

fn relays() -> Vec<RelayUrl> {
    let mut urls = RelayMode::Default.relay_map().urls::<Vec<_>>();
    urls.sort();
    urls
}

async fn bridge(
    conn: Connection,
    (mut tx, mut rx): (SendStream, RecvStream),
    mut socket: AsyncSocket,
) {
    let (mut input, mut output) = socket.split();
    // AfarDesk is request/response: EOF in either direction ends this session.
    tokio::select! {
        _ = io::copy(&mut input, &mut tx) => {},
        _ = io::copy(&mut rx, &mut output) => {},
    }
    conn.close(0u32.into(), b"");
}

#[cfg(not(target_os = "android"))]
mod desktop {
    use super::*;
    use iroh::SecretKey;
    use std::{
        os::fd::{IntoRawFd, RawFd},
        ptr,
    };
    use tokio::{runtime::Runtime, sync::Notify};

    pub struct Host {
        endpoint: Endpoint,
        stop: Notify,
        runtime: Runtime,
    }

    // The caller owns the two 32-byte arrays and the returned host handle.
    #[unsafe(no_mangle)]
    unsafe extern "C" fn afarnet_open(key: &[u8; 32], id: &mut [u8; 32]) -> *mut Host {
        let Ok(runtime) = Builder::new_multi_thread()
            .worker_threads(1)
            .enable_all()
            .build()
        else {
            return ptr::null_mut();
        };
        let builder = Endpoint::builder(presets::N0)
            .secret_key(SecretKey::from_bytes(key))
            .alpns(vec![ALPN.to_vec()]);
        let Ok(endpoint) = runtime.block_on(builder.bind()) else {
            return ptr::null_mut();
        };
        *id = *endpoint.id().as_bytes();
        Box::into_raw(Box::new(Host {
            endpoint,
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

    async fn accept(endpoint: &Endpoint) -> Option<RawFd> {
        while let Some(incoming) = endpoint.accept().await {
            let pending = async {
                let conn = incoming.await.ok()?;
                let streams = conn.accept_bi().await.ok()?;
                let (local, remote) = UnixStream::pair().ok()?;
                remote.set_nonblocking(true).ok()?;
                let remote = AsyncSocket::from_std(remote).ok()?;
                tokio::spawn(bridge(conn, streams, remote));
                Some(local.into_raw_fd())
            };
            if let Ok(Some(fd)) = timeout(Duration::from_secs(8), pending).await {
                return Some(fd);
            }
        }
        None
    }

    #[unsafe(no_mangle)]
    extern "C" fn afarnet_accept(host: &Host, seconds: u32) -> RawFd {
        host.runtime.block_on(async {
            tokio::select! {
                _ = host.stop.notified() => -1,
                result = accept(&host.endpoint) => result.unwrap_or(-1),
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
    use iroh::{EndpointAddr, EndpointId, address_lookup::PkarrResolver};
    use tokio::io::{AsyncReadExt, AsyncWriteExt};

    pub fn run(id: [u8; 32], hint: i32, socket: UnixStream) {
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
                let conn = ep.connect(addr, ALPN).await.ok()?;
                let streams = conn.open_bi().await.ok()?;
                Some((ep, conn, streams))
            };
            // Java waits for a local ready byte before sending the credential.
            // Closing the app socket during dialing cancels the connection immediately.
            let result = tokio::select! {
                _ = socket.read_u8() => return,
                result = timeout(Duration::from_secs(16), dial) => result,
            };
            if let Ok(Some((ep, conn, streams))) = result {
                if socket.write_u8(1).await.is_ok() {
                    bridge(conn, streams, socket).await;
                }
                ep.close().await;
            }
        })
    }
}

#[cfg(target_os = "android")]
mod android {
    use super::*;
    use jni_sys::{JNIEnv, JavaVM, jbyteArray, jclass, jint, jobject};
    use std::{os::fd::FromRawFd, ptr, sync::Once};

    #[unsafe(no_mangle)]
    unsafe extern "system" fn Java_org_afardesk_AutoLink_forward(
        env: *mut JNIEnv,
        _: jclass,
        app: jobject,
        peer: jbyteArray,
        hint: jint,
        fd: jint,
    ) {
        // The Java side transfers ownership of a socket-pair fd and passes the
        // Application context, never an Activity, for Android's DNS resolver.
        let socket = unsafe { UnixStream::from_raw_fd(fd) };
        let mut id = [0u8; 32];
        static INIT: Once = Once::new();
        unsafe {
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
        }
        phone::run(id, hint, socket);
    }
}
