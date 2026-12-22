#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Blender's prebuilt libraries for one platform (task 0078): the folders Blendity links, at the commits pinned in
# packaging/blender-libs.txt, as sparse shallow clones (only those folders, only that commit), into Blender's layout
# next to this project: ../blender/lib/<platform> (reusing a clone already there) and, when missing,
# ../blender/release/datafiles/colormanagement. The build scripts then use them by themselves. Needs git with git-lfs
# (the libraries are LFS files). About 600 MB a platform.
#   packaging/fetch_blender_libs.sh windows_x64|linux_x64|macos_arm64 [blender folder] [--extras]
# --extras (round 419, ADR 0112) also fetches the developers' extras pinned in blender-libs.txt (Tracy) into
# <blender folder>/extra; no release build uses them.
set -euo pipefail
cd "$(dirname "$0")/.."
EXTRAS=0
ARGS=()
for a in "$@"; do if [ "$a" = --extras ]; then EXTRAS=1; else ARGS+=("$a"); fi; done
set -- "${ARGS[@]}"
PLAT="${1:?usage: fetch_blender_libs.sh windows_x64|linux_x64|macos_arm64 [blender folder] [--extras]}"
BL="${2:-../blender}"
pin() { awk -v n="$1" '$1 == n { print $2 }' packaging/blender-libs.txt; }
[ -n "$(pin "$PLAT")" ] || { echo "no pinned commit for $PLAT in packaging/blender-libs.txt" >&2; exit 1; }

# What build.bat / build.sh link (and their runtime-only dependencies).
FOLDERS="tbb embree openimagedenoise eigen opensubdiv openexr imath openjph opencolorio manifold meshoptimizer openpgl"
FOLDERS="$FOLDERS jolt jpeg png zlib zstd shaderc vulkan ffmpeg"
case "$PLAT" in
  windows_x64) FOLDERS="$FOLDERS aom dpcpp" ;; # (FFmpeg's AV1 DLL; Embree's SYCL runtime)
  linux_x64) FOLDERS="$FOLDERS dpcpp openjpeg" ;;  # (Embree's SYCL runtime; inside FFmpeg's static build)
  macos_arm64) FOLDERS="$FOLDERS openjpeg" ;;
esac

# A sparse, shallow, blob-less clone of `url` at `commit` holding only the given folders, in `dest`.
sparse_fetch() {
  local url="$1" dest="$2" commit="$3"
  # A conditional caller disables errexit inside this function. Propagate each failure.
  shift 3
  if [ ! -d "$dest/.git" ]; then
    mkdir -p "$dest" || return
    git -C "$dest" init -q || return
    git -C "$dest" remote add origin "$url" || return
  fi
  git -C "$dest" lfs install --local >/dev/null || return
  git -C "$dest" sparse-checkout set "$@" || return
  git -C "$dest" fetch -q --depth 1 --filter=blob:none origin "$commit" || return
  git -C "$dest" checkout -q -f FETCH_HEAD
}

echo "[fetch] lib-$PLAT at $(pin "$PLAT"): $FOLDERS"
# shellcheck disable=SC2086
sparse_fetch "https://projects.blender.org/blender/lib-$PLAT.git" "$BL/lib/$PLAT" "$(pin "$PLAT")" --cone $FOLDERS
# Use separate disposable clones so a failed fetch cannot reuse FETCH_HEAD or
# redirect lazy blob downloads through a previous checkout's origin.
fetch_colours() (
  local commit parent stage source name checkout colours head
  commit=$(pin blender)
  [[ "$commit" =~ ^[0-9a-f]{40}$ ]] || { echo "[fetch] invalid Blender pin" >&2; exit 1; }
  parent="$BL/release/datafiles"
  mkdir -p "$parent"
  stage=$(mktemp -d "$parent/.colour-fetch.XXXXXXXX")
  trap 'rm -rf -- "$stage"' EXIT
  for source in https://projects.blender.org/blender/blender.git https://github.com/blender/blender.git; do
    name=${source#https://}
    checkout="$stage/${name%%/*}"
    colours="$checkout/release/datafiles/colormanagement"
    echo "[fetch] Blender colour management at $commit from $source"
    # Cone mode also smudges unrelated LFS files in ancestor directories.
    # Send the anchored pattern on stdin to avoid Git Bash path conversion.
    if ! sparse_fetch "$source" "$checkout" "$commit" --no-cone --stdin <<< '/release/datafiles/colormanagement/'; then
      echo "[fetch] colour checkout failed from $source" >&2
      continue
    fi
    head=$(git -C "$checkout" rev-parse --verify HEAD) || continue
    if [ "$head" != "$commit" ] || [ ! -f "$colours/config.ocio" ] || [ ! -s "$colours/config.ocio" ]; then
      echo "[fetch] unexpected Blender HEAD $head or missing config.ocio from $source" >&2
      continue
    fi
    # Stage on the destination volume. Never merge into an incomplete existing tree.
    if [ -e "$CM" ] || [ -L "$CM" ]; then
      rmdir "$CM" || { echo "[fetch] refusing to replace $CM" >&2; exit 1; }
    fi
    mv "$colours" "$CM"
    exit 0
  done
  echo "[fetch] no verified colour management data for $commit" >&2
  exit 1
)
CM="$BL/release/datafiles/colormanagement"
if [ ! -f "$CM/config.ocio" ]; then
  fetch_colours
fi
# Round 419 (ADR 0112): the developers' extras, only with --extras - a release tag each, its commit checked (a clone at
# another commit - an older pin - is fetched at the pinned tag again) - into $BL/extra/<name>.
if [ "$EXTRAS" = 1 ]; then
  awk '$1 ~ /^extra-/ { print substr($1, 7), $2, $3, $4 }' packaging/blender-libs.txt | while read -r name tag commit url; do
    dest="$BL/extra/$name"
    if [ ! -d "$dest/.git" ]; then
      echo "[fetch] $name $tag"
      git clone -q --depth 1 --branch "$tag" "$url" "$dest"
    elif [ "$(git -C "$dest" rev-parse HEAD)" != "$commit" ]; then
      echo "[fetch] $name $tag (the clone was at another commit)"
      git -C "$dest" fetch -q --depth 1 origin "refs/tags/$tag:refs/tags/$tag"
      git -C "$dest" checkout -q -f "$tag"
    fi
    got="$(git -C "$dest" rev-parse HEAD)"
    [ "$got" = "$commit" ] || { echo "[fetch] $name: $got is not the pinned $commit" >&2; exit 1; }
  done
fi
echo "[fetch] done: $(du -sh "$BL/lib/$PLAT" | cut -f1) in $BL/lib/$PLAT"
