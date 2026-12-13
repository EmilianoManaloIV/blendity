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
ssl_args=(-DOPENSSL_USE_STATIC_LIBS=ON)
case "$(uname -s)" in
  Darwin)
    ssl="$(brew --prefix openssl@3)"
    test -f "$ssl/lib/libssl.a" && test -f "$ssl/lib/libcrypto.a"
    ssl_args+=("-DOPENSSL_ROOT_DIR=$ssl" -DCMAKE_MACOSX_RPATH=ON)
    cp "$ssl/LICENSE.txt" "$sdk/share/licenses/OpenSSL.txt"
    ;;
  Linux)
    triplet="$("${CC:-cc}" -print-multiarch)"
    lib="/usr/lib/$triplet"
    inc=/usr/include
    multiarch_inc="$inc/$triplet"
    license=/usr/share/doc/libssl-dev/copyright
    if [ ! -r "$inc/openssl/ssl.h" ] || [ ! -r "$lib/libssl.a" ] || [ ! -r "$license" ]; then
      # Some hosted Ubuntu images no longer ship SSL headers. Extract the distro's
      # exact development package under scratch, without touching the runner.
      (cd "$scratch" && apt-get download libssl-dev && dpkg-deb -x ./libssl-dev_*.deb ssl)
      lib="$scratch/ssl$lib"
      inc="$scratch/ssl$inc"
      multiarch_inc="$inc/$triplet"
      # libssl-dev's documentation can be a symlink to the main OpenSSL package.
      if [ ! -r "$scratch/ssl$license" ]; then
        (cd "$scratch" && apt-get download openssl && dpkg-deb -x ./openssl_*.deb ssl)
        license=/usr/share/doc/openssl/copyright
      fi
      license="$scratch/ssl$license"
    fi
    export C_INCLUDE_PATH="$multiarch_inc${C_INCLUDE_PATH:+:$C_INCLUDE_PATH}"
    export CPLUS_INCLUDE_PATH="$multiarch_inc${CPLUS_INCLUDE_PATH:+:$CPLUS_INCLUDE_PATH}"
    ssl_args+=("-DOPENSSL_INCLUDE_DIR=$inc" "-DOPENSSL_SSL_LIBRARY=$lib/libssl.a"
               "-DOPENSSL_CRYPTO_LIBRARY=$lib/libcrypto.a"
               "-DCMAKE_SHARED_LINKER_FLAGS=-Wl,--exclude-libs,libssl.a:libcrypto.a")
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

if [ "$(uname -s)" = Darwin ]; then
  install_name="$(otool -D "$sdk/lib/libdatachannel.dylib" | sed -n '2p')"
  case "$install_name" in @rpath/*) ;; *) echo "Unexpected install name: $install_name" >&2; exit 1 ;; esac
  dependencies="$(otool -L "$sdk/lib/libdatachannel.dylib")"
else
  dependencies="$(ldd "$sdk/lib/libdatachannel.so")"
fi
if grep -Eq 'lib(ssl|crypto)[.]|not found' <<<"$dependencies"; then
  printf 'Unexpected SDK dependencies:\n%s\n' "$dependencies" >&2
  exit 1
fi
mv -- "$sdk" "$dest"
