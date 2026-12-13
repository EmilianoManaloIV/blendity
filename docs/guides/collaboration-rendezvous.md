# Shared project rendezvous

The rendezvous lets a host and guest exchange WebRTC session descriptions when LAN discovery cannot reach the host. Both peers need the same configured HTTPS origin. The host shares a room ID. The guest requests a connection to that room and receives a fresh request ID. Each guest has its own offer and answer.

## Operate the reference mailbox

Run `python3 tools/collab_rendezvous.py --port 8076` on the proxy host (on Windows, use `py -3`). The Python standard-library service listens on IPv4 loopback. Configure your HTTPS reverse proxy to forward `/v1/rooms` and its subpaths to `http://127.0.0.1:8076`. Give participants the HTTPS origin, such as `https://collab.example.org`. The client requires a trusted certificate for that hostname and refuses redirects.

Forward GET, POST, PUT and DELETE, the Authorization header and the original request bytes. Forward a single Content-Length for a nonempty body. Disable caching and access/body/header logging for these routes. Descriptions include ICE addresses and credentials. Set a 32 KiB request body limit and a request deadline at the proxy. For a public endpoint, limit request and connection rates at the proxy. Opening a room and requesting a seat each consume bounded service capacity.

The mailbox holds up to 64 rooms in memory, each with up to eight outstanding requests. The host's poll renews the room for five minutes. Requests expire 90 seconds after creation, including requests that have already received an offer or answer. Host dismissal releases a request immediately. Host closure or service restart discards the room and its messages. A mailbox slot represents one pending handshake. Session membership limits belong to the host.

## Connect the editor Worker

Use one `bl::collab::RendezvousPump` per start attempt. Its public methods enqueue work or poll local events. The pump performs network operations on its own thread. Destroy it on a background thread because destruction waits for in-flight HTTP and host cleanup. The origin accepts an optional port. An explicit test setting allows HTTP only on a numeric loopback address.

1. The host calls `start_host` and publishes the room ID from `ready`. The guest calls `start_guest` with the configured origin and that room ID.
2. On `join_request`, the host allocates a peer and queues its complete `PeerTransport::local_invite()` with `offer(request_id, sdp)`. It can dismiss a request when full. The guest receives `offer`, prepares its peer response, and queues `answer(request_id, sdp)`. Keep the guest pump alive through upload and connection confirmation.
3. The host receives `answer`. Preserve the original SDP bytes on both sides, including CRLF, for the authenticated handshake. The admission layer verifies the intended peer and enforces role and capacity before attaching project channels. A mailbox control credential authorizes mailbox operations only.
4. The host calls `dismiss` when finished with a request and `close` when done hosting. A failed event with an empty ID applies to the whole attempt. A failed request identifies the request when known. An enqueue result of false means the caller must handle the command locally.

The only signaling bodies the editor supplies are peer-generated SDP offers and answers. Keep private invitation codes, passcodes, admission proofs and project data on their designated routes. The reference service validates SDP framing and bounds, while peer and admission code validate the description and connection. The synchronous client uses WinHTTP on Windows and the system curl program on Linux and macOS. The reference service is independent of the program used to host the editor. [Shared project transport](collaboration-transport.md) · [Admission and access decision](../decisions/0168-collab-host-access.md)

## Verify a scratch service

Run `py -B tests/test_collab_rendezvous.py -v` or `python3 -B tests/test_collab_rendezvous.py -v`. The suite starts an ephemeral loopback service and exercises role controls, retry behavior, exact bytes, concurrent capacity and expiry. To include the native client, build `tests/test_collab_rendezvous.cpp` with `BL_RENDEZVOUS_PROBE` and pass the resulting executable with `--adapter`. OpenSSL on the test machine enables a temporary certificate fixture. The Unix test trusts its certificate only in the client subprocess. Windows exercises the rejection path with the normal system trust store.

For an integrated editor test executable, register `run_collab_rendezvous_tests()`. Setting `BLENDITY_TEST_RENDEZVOUS_ORIGIN` to the origin of an isolated test mailbox also exercises its live adapter and pump checks. These checks cover signaling. Run the joined admission and project-channel checks separately.
