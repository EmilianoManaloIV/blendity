#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build a versioned Unix SDK in a new scratch directory. No system install is required.
# Usage: bash packaging/build_collab_sdk.sh <new-scratch-prefix>
set -euo pipefail

if [ "$#" -ne 1 ] || [ -z "$1" ] || [ -e "$1" ] || [ -L "$1" ]; then
  echo "Usage: $0 <new-scratch-prefix>" >&2
  exit 2
fi
mkdir -p -- "$(dirname -- "$1")"
dest="$(cd "$(dirname -- "$1")" && pwd -P)/$(basename -- "$1")"
scratch="$(mktemp -d "$(dirname -- "$dest")/.collab-sdk-XXXXXXXX")"
trap 'rm -rf -- "$scratch"' EXIT

version=v0.25.0
commit=af4d275e6a61ba3da7ed83dec8d2edb63f51a2bc
git clone --quiet --depth 1 --branch "$version" https://github.com/paullouisageneau/libdatachannel.git "$scratch/source"
test "$(git -C "$scratch/source" rev-parse HEAD)" = "$commit"
git -C "$scratch/source" submodule update --init --depth 1 deps/libjuice deps/plog deps/usrsctp

sdk="$scratch/sdk"
mkdir -p "$sdk/share/licenses"
platform="$(uname -s)"
case "$platform" in
  Darwin)
    ssl="$(brew --prefix openssl@3)"
    test -f "$ssl/lib/libssl.a" && test -f "$ssl/lib/libcrypto.a"
    ssl_args=(-DOPENSSL_USE_STATIC_LIBS=ON "-DOPENSSL_ROOT_DIR=$ssl" -DCMAKE_MACOSX_RPATH=ON)
    cp "$ssl/LICENSE.txt" "$sdk/share/licenses/OpenSSL.txt"
    ;;
  Linux)
    triplet="$("${CC:-cc}" -print-multiarch)"
    lib="/usr/lib/$triplet"
    inc=/usr/include
    multiarch_inc="$inc/$triplet"
    license=/usr/share/doc/libssl-dev/copyright
    if [ ! -r "$inc/openssl/ssl.h" ] || [ ! -r "$license" ]; then
      # Some hosted Ubuntu images no longer ship SSL headers. Extract the distro's
      # exact development package under scratch, without touching the runner.
      (cd "$scratch" && apt-get download libssl-dev && dpkg-deb -x ./libssl-dev_*.deb ssl)
      inc="$scratch/ssl$inc"
      multiarch_inc="$inc/$triplet"
      license="$scratch/ssl$license"
      if [ ! -r "$license" ]; then
        # Debian packages refer to the exact version of the runtime containing
        # the shared copyright. The package is libssl3 or libssl3t64.
        deb=("$scratch"/libssl-dev_*.deb)
        runtime="$(dpkg-deb -f "${deb[0]}" Depends | sed -nE 's/.*(libssl3(t64)?) \(= ([^)]+)\).*/\1=\3/p')"
        if [ -z "$runtime" ]; then
          echo "Cannot identify the OpenSSL 3 runtime for the downloaded headers." >&2
          exit 1
        fi
        (
          cd "$scratch"
          apt-get download "$runtime"
          dpkg-deb -x ./libssl3*.deb ssl
        )
      fi
    fi
    if [ ! -r "$lib/libssl.so.3" ] || [ ! -r "$lib/libcrypto.so.3" ]; then
      echo "The Linux SDK needs the installed platform OpenSSL 3 runtime." >&2
      exit 1
    fi
    export C_INCLUDE_PATH="$multiarch_inc${C_INCLUDE_PATH:+:$C_INCLUDE_PATH}"
    export CPLUS_INCLUDE_PATH="$multiarch_inc${CPLUS_INCLUDE_PATH:+:$CPLUS_INCLUDE_PATH}"
    # Linux distributions build their static OpenSSL with differing private
    # dependencies. Use the distro's shared OpenSSL 3 ABI and its own link set.
    ssl_args=(-DOPENSSL_USE_STATIC_LIBS=OFF "-DOPENSSL_INCLUDE_DIR=$inc"
              "-DOPENSSL_SSL_LIBRARY=$lib/libssl.so.3" "-DOPENSSL_CRYPTO_LIBRARY=$lib/libcrypto.so.3")
    cp "$license" "$sdk/share/licenses/OpenSSL-Distribution.txt"
    cp /usr/share/common-licenses/Apache-2.0 "$sdk/share/licenses/OpenSSL.txt"
    ;;
  *)
    echo "This SDK builder supports Linux and macOS." >&2
    exit 2
    ;;
esac

cmake -S "$scratch/source" -B "$scratch/build" "-DCMAKE_INSTALL_PREFIX=$sdk" \
  -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON \
  -DNO_MEDIA=ON -DNO_WEBSOCKET=ON -DNO_TESTS=ON -DNO_EXAMPLES=ON "${ssl_args[@]}"
cmake --build "$scratch/build" --target datachannel --parallel 2
cmake --install "$scratch/build"

cp "$scratch/source/LICENSE" "$sdk/"
cp "$scratch/source/deps/plog/LICENSE" "$sdk/share/licenses/plog.txt"
cp "$scratch/source/deps/libjuice/LICENSE" "$sdk/share/licenses/libjuice.txt"
cp "$scratch/source/deps/usrsctp/LICENSE.md" "$sdk/share/licenses/usrsctp.txt"

if [ "$platform" = Darwin ]; then
  install_name="$(otool -D "$sdk/lib/libdatachannel.dylib" | sed -n '2p')"
  case "$install_name" in @rpath/*) ;; *) echo "Unexpected install name: $install_name" >&2; exit 1 ;; esac
  dependencies="$(otool -L "$sdk/lib/libdatachannel.dylib")"
  if grep -Eq 'lib(ssl|crypto)[.]' <<<"$dependencies"; then
    printf 'Unexpected SDK dependencies:\n%s\n' "$dependencies" >&2
    exit 1
  fi
else
  dependencies="$(ldd "$sdk/lib/libdatachannel.so")"
  if grep -q 'not found' <<<"$dependencies" ||
      ! grep -Eq '^[[:space:]]*libssl[.]so[.]3 =>' <<<"$dependencies" ||
      ! grep -Eq '^[[:space:]]*libcrypto[.]so[.]3 =>' <<<"$dependencies"; then
    printf 'OpenSSL 3 runtime dependencies were not resolved:\n%s\n' "$dependencies" >&2
    exit 1
  fi
fi
mv -- "$sdk" "$dest"
