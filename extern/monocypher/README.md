# Monocypher 4.0.3

Blendity uses the optional SHA-512 Ed25519 module to sign and verify collaboration identity transcripts. The four C source and header files here are byte-for-byte copies of the release's `src/monocypher.{c,h}` and `src/optional/monocypher-ed25519.{c,h}`. The original file headers and upstream license accompany the source and the binary distribution. [Release](https://monocypher.org/download/monocypher-4.0.3.tar.gz) · [Upstream license](../../licenses/Monocypher.md) · [Ed25519 API](https://monocypher.org/manual/ed25519)

Verify the release archive before extracting. Its SHA-512 is `40904ada5c7ee4f7741733e38b69a30a4b0561cbffba5ffe7c2dce16136d540251ec0d9056ff606510d3b5b708fb8a40db7e0870d4a0b2dc17ba2bfb880f8965`. [Official checksum](https://monocypher.org/download/monocypher-4.0.3.tar.gz.sha512)

Compile both C files as C with this directory on the include path. Link the objects into the engine wherever `src/core/collab_identity.cpp` is built. The native tests exercise the public interface with RFC 8032 vectors. [Test vectors](https://www.rfc-editor.org/rfc/rfc8032.html#section-7.1)
