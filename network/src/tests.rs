// SPDX-License-Identifier: GPL-2.0-or-later
use super::*;
use tokio::io::{AsyncReadExt, AsyncWriteExt};

// Explicit opt-in: this sends only synthetic messages to a temporary peer.
#[tokio::test]
#[ignore = "uses the public iroh development network"]
async fn relay_only() {
    let host = Endpoint::builder(presets::N0)
        .clear_ip_transports()
        .alpns(vec![ALPN.to_vec()])
        .bind()
        .await
        .unwrap();
    timeout(Duration::from_secs(20), host.online())
        .await
        .unwrap();
    let addr = host.addr();
    assert_eq!(addr.ip_addrs().count(), 0);
    let hint = relays()
        .iter()
        .position(|u| addr.relay_urls().any(|v| v == u))
        .unwrap() as i32
        + 1;

    // A saved phone must still connect if the host switches to another relay.
    // Use a fresh endpoint on every attempt so no cached path can mask failure.
    let other = hint % relays().len() as i32 + 1;
    for hint in [hint, 0, other] {
        let (app, native) = UnixStream::pair().unwrap();
        app.set_nonblocking(true).unwrap();
        let mut app = AsyncSocket::from_std(app).unwrap();
        let peer = *host.id().as_bytes();
        let task = std::thread::spawn(move || phone::run(peer, hint, native));
        let exchange = async {
            // The client signals readiness only after we accept the QUIC handshake.
            let conn = host.accept().await.unwrap().await.unwrap();
            assert_eq!(app.read_u8().await.unwrap(), 1);
            app.write_all(b"ping").await.unwrap();
            let (mut tx, mut rx) = conn.accept_bi().await.unwrap();
            let mut data = [0; 4];
            rx.read_exact(&mut data).await.unwrap();
            assert_eq!(&data, b"ping");
            tx.write_all(b"pong").await.unwrap();
            app.read_exact(&mut data).await.unwrap();
            assert_eq!(&data, b"pong");
        };
        timeout(Duration::from_secs(24), exchange)
            .await
            .unwrap_or_else(|_| panic!("relay exchange timed out (hint {hint})"));
        drop(app);
        tokio::task::spawn_blocking(move || task.join().unwrap())
            .await
            .unwrap();
    }
    host.close().await;
}
