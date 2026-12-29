// SPDX-License-Identifier: GPL-2.0-or-later
use super::*;
use tokio::io::{AsyncReadExt, AsyncWriteExt};

#[tokio::test]
async fn stricter_peer_wins() {
    for (host_relay, phone_relay) in [(false, false), (true, false), (false, true), (true, true)] {
        let host = Endpoint::builder(presets::Minimal)
            .alpns(desktop::protocols(host_relay))
            .bind()
            .await
            .unwrap();
        let client = Endpoint::bind(presets::Minimal).await.unwrap();
        let addr = iroh::EndpointAddr::new(host.id())
            .with_ip_addr(([127, 0, 0, 1], host.bound_sockets()[0].port()).into());
        let strict = !(host_relay && phone_relay);
        let server = async {
            let conn = host.accept().await.unwrap().await.unwrap();
            assert_eq!(conn.alpn(), if strict { DIRECT } else { AUTOMATIC });
            let mut session = Session::prepare(conn, host_relay).await.unwrap();
            assert_eq!(session.pinned.is_some(), strict);
            let mut data = [0; 4];
            session.rx.read_exact(&mut data).await.unwrap();
            assert_eq!(&data, b"ping");
            session.tx.write_all(b"pong").await.unwrap();
            session
        };
        let phone = async {
            let conn = client::connect(&client, addr, DIRECT, phone_relay)
                .await
                .unwrap();
            let mut session = Session::prepare(conn, phone_relay).await.unwrap();
            assert_eq!(session.pinned.is_some(), strict);
            session.tx.write_all(b"ping").await.unwrap();
            let mut data = [0; 4];
            session.rx.read_exact(&mut data).await.unwrap();
            assert_eq!(&data, b"pong");
            assert_eq!(route(&session.conn.paths(), session.pinned), Route::Direct);
            // A live path cannot replace a missing pinned path.
            assert_eq!(
                route(&session.conn.paths(), Some(PathId::MAX)),
                Route::NoDirect
            );
        };
        timeout(Duration::from_secs(8), async {
            tokio::join!(server, phone)
        })
        .await
        .unwrap();
        host.close().await;
        client.close().await;
    }
}

#[tokio::test]
async fn strict_peers_reject_legacy_fallback() {
    for old_host in [false, true] {
        let alpns = if old_host {
            vec![AUTOMATIC.to_vec()]
        } else {
            desktop::protocols(false)
        };
        let host = Endpoint::builder(presets::Minimal)
            .alpns(alpns)
            .bind()
            .await
            .unwrap();
        let client = Endpoint::bind(presets::Minimal).await.unwrap();
        let addr = iroh::EndpointAddr::new(host.id())
            .with_ip_addr(([127, 0, 0, 1], host.bound_sockets()[0].port()).into());
        let server = async {
            assert!(host.accept().await.unwrap().await.is_err());
        };
        let phone = async {
            if old_host {
                assert!(
                    client::connect(&client, addr, DIRECT, false)
                        .await
                        .is_none()
                );
            } else {
                assert!(client.connect(addr, AUTOMATIC).await.is_err());
            }
        };
        timeout(Duration::from_secs(8), async {
            tokio::join!(server, phone)
        })
        .await
        .unwrap();
        host.close().await;
        client.close().await;
    }
}

// Explicit opt-in: this sends only synthetic messages to a temporary peer.
#[tokio::test]
#[ignore = "uses the public iroh development network"]
async fn relay_only() {
    let host = Endpoint::builder(presets::N0)
        .clear_ip_transports()
        .alpns(vec![AUTOMATIC.to_vec(), DIRECT.to_vec(), COMPUTER.to_vec()])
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

    // The QUIC handshake and NAT traversal can use the relay. No ready byte,
    // application stream or credential may follow when there is no direct path.
    let peer = *host.id().as_bytes();
    for protocol in [DIRECT, COMPUTER] {
        let (app, native) = UnixStream::pair().unwrap();
        app.set_nonblocking(true).unwrap();
        let mut app = AsyncSocket::from_std(app).unwrap();
        let task = std::thread::spawn(move || {
            let mut last = Route::Checking;
            client::run(peer, hint, native, protocol, false, |r| last = r);
            last
        });
        timeout(Duration::from_secs(32), async {
            let conn = host.accept().await.unwrap().await.unwrap();
            assert_eq!(conn.alpn(), protocol);
            let mut paths = conn.paths_stream();
            let relay = paths
                .wait_any(|p| p.is_relay() && p.is_selected())
                .await
                .unwrap();
            assert_eq!(route(&conn.paths(), Some(relay.id())), Route::NoDirect);
            assert!(app.read_u8().await.is_err());
            assert!(conn.accept_bi().await.is_err());
            assert_eq!(
                tokio::task::spawn_blocking(move || task.join().unwrap())
                    .await
                    .unwrap(),
                Route::NoDirect
            );
        })
        .await
        .expect("strict client did not close a relay-only connection");
    }

    // A saved phone must still connect if the host switches to another relay.
    // Use a fresh endpoint on every attempt so no cached path can mask failure.
    let other = hint % relays().len() as i32 + 1;
    for hint in [hint, 0, other] {
        let (app, native) = UnixStream::pair().unwrap();
        app.set_nonblocking(true).unwrap();
        let mut app = AsyncSocket::from_std(app).unwrap();
        let task = std::thread::spawn(move || {
            let mut saw_relay = false;
            client::run(peer, hint, native, DIRECT, true, |r| {
                saw_relay |= r == Route::Relay
            });
            assert!(saw_relay);
        });
        let exchange = async {
            // The client signals readiness only after we accept the QUIC handshake.
            let conn = host.accept().await.unwrap().await.unwrap();
            assert_eq!(conn.alpn(), AUTOMATIC);
            assert_eq!(app.read_u8().await.unwrap(), 1);
            app.write_all(b"ping").await.unwrap();
            let mut session = Session::prepare(conn, true).await.unwrap();
            assert_eq!(route(&session.conn.paths(), session.pinned), Route::Relay);
            let mut data = [0; 4];
            session.rx.read_exact(&mut data).await.unwrap();
            assert_eq!(&data, b"ping");
            session.tx.write_all(b"pong").await.unwrap();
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

#[tokio::test]
async fn computers_require_their_own_direct_protocol() {
    let host = Endpoint::builder(presets::Minimal)
        .alpns(vec![COMPUTER.to_vec()])
        .bind()
        .await
        .unwrap();
    let viewer = Endpoint::bind(presets::Minimal).await.unwrap();
    let addr = iroh::EndpointAddr::new(host.id())
        .with_ip_addr(([127, 0, 0, 1], host.bound_sockets()[0].port()).into());
    let server = async {
        assert!(host.accept().await.unwrap().await.is_err());
        let conn = host.accept().await.unwrap().await.unwrap();
        assert_eq!(conn.alpn(), COMPUTER);
        let mut stream = Session::prepare(conn, false).await.unwrap();
        assert!(stream.pinned.is_some());
        let mut data = [0; 3];
        stream.rx.read_exact(&mut data).await.unwrap();
        assert_eq!(&data, b"RFB");
        stream.tx.write_all(b"SSH").await.unwrap();
        stream
    };
    let controller = async {
        assert!(
            client::connect(&viewer, addr.clone(), DIRECT, true)
                .await
                .is_none()
        );
        let conn = client::connect(&viewer, addr, COMPUTER, false)
            .await
            .unwrap();
        let mut stream = Session::prepare(conn, false).await.unwrap();
        assert!(stream.pinned.is_some());
        stream.tx.write_all(b"RFB").await.unwrap();
        let mut data = [0; 3];
        stream.rx.read_exact(&mut data).await.unwrap();
        assert_eq!(&data, b"SSH");
    };
    timeout(Duration::from_secs(8), async {
        tokio::join!(server, controller)
    })
    .await
    .unwrap();
    host.close().await;
    viewer.close().await;
}
