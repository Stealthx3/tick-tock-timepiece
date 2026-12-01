#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Builds KWin with patches/kwin/0001-layershell-give-the-keyboard-back.patch
# applied and runs KWin's own layer-shell tests, in a throwaway Arch container
# as its root (it installs KWin's build dependencies from Arch's kwin
# PKGBUILD). Read-only towards KDE: it clones invent.kde.org/plasma/kwin and
# never pushes. Adapted from tick-tock-context-pies' patches/kwin script.
#
# The merge request targets master. Master may need frameworks newer than the
# image's, so the patch is checked against master and built and tested on
# TICKTOCK_KWIN_BASE (default: Plasma/6.8, the release the image's KDE matches).
#
# A big build: run it on the Dell (tick-tock-shell's scripts/dell.sh), e.g.
# KWin's integration tests need a render node: without one, testScreenEdge
# crashes in EffectsHandler (no effects without compositing). Pass it in:
#   podman run --rm --device /dev/dri/renderD128 --group-add keep-groups \
#       -e CMAKE_BUILD_PARALLEL_LEVEL=2 -v "$HOME/src:/src:Z" -w /src/tick-tock-timepiece \
#       docker.io/library/archlinux:latest sh patches/kwin/build-and-test.sh
set -eu
here="${TICKTOCK_TIMEPIECE_DIR:-/src/tick-tock-timepiece}"
w="$here/build-kwin"
mkdir -p "$w"
pacman -Syu --noconfirm --needed base-devel git curl cmake ninja extra-cmake-modules >/dev/null
git config --global --add safe.directory '*'
curl -fsSL https://gitlab.archlinux.org/archlinux/packaging/packages/kwin/-/raw/main/PKGBUILD -o "$w/PKGBUILD"
deps=$(bash -c ". '$w/PKGBUILD'; echo \${depends[@]} \${makedepends[@]} \${checkdepends[@]}" | tr ' ' '\n' | sed 's/[<>=].*//' | sort -u | tr '\n' ' ')
# One at a time: one name pacman does not know would fail the whole batch.
for d in $deps; do
    pacman -S --noconfirm --needed "$d" >/dev/null 2>&1 || echo "not installed: $d"
done
if [ ! -d "$w/src/.git" ]; then
    git clone -q https://invent.kde.org/plasma/kwin.git "$w/src"
fi
base="${TICKTOCK_KWIN_BASE:-Plasma/6.8}"
patch="$here/patches/kwin/0001-layershell-give-the-keyboard-back.patch"
git -C "$w/src" fetch -q origin master "$base"
git -C "$w/src" reset -q --hard
git -C "$w/src" clean -qfd
git -C "$w/src" checkout -q --detach origin/master
git -C "$w/src" apply --check "$patch" && echo "applies to master $(git -C "$w/src" rev-parse origin/master) ($(git -C "$w/src" log -1 --format=%cs origin/master))"
git -C "$w/src" checkout -q -B tt-layershell-focus "origin/$base"
git -C "$w/src" reset -q --hard "origin/$base"
git -C "$w/src" clean -qfd
echo "build base: $base $(git -C "$w/src" rev-parse HEAD)"
# The same change on the release branch, for building it here.
case "$base" in
master) git -C "$w/src" apply "$patch" ;;
*) git -C "$w/src" apply "$here/patches/kwin/0001-layershell-give-the-keyboard-back-$(echo "$base" | tr 'A-Z/' 'a-z-').patch" ;;
esac
git -C "$w/src" diff --stat
# Reuses an earlier build folder, so a rerun compiles only what changed.
cmake -S "$w/src" -B "$w/build" -G Ninja -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release ${TICKTOCK_KWIN_CMAKE_ARGS:-} >"$w/configure.log" 2>&1 || { tail -30 "$w/configure.log"; exit 1; }
cmake --build "$w/build" >"$w/build.log" 2>&1 || { grep -E "error|FAILED" "$w/build.log" | head -30; exit 1; }
echo "built"
# KWin's integration tests run a compositor of their own: they need a runtime folder.
export XDG_RUNTIME_DIR=/tmp/runtime-kwin-tests
mkdir -p "$XDG_RUNTIME_DIR" && chmod 700 "$XDG_RUNTIME_DIR"
QT_QPA_PLATFORM=offscreen ctest --test-dir "$w/build" -N | grep -i layershell; ctest --test-dir "$w/build" -R '[Ll]ayer[Ss]hell[Vv]1[Ww]indow' --output-on-failure >"$w/ctest.log" 2>&1; grep -E '^(PASS|FAIL|QFATAL|QWARN|Totals)|Received signal|   Loc:|^#[0-9]+ ' "$w/ctest.log" | head -60; tail -8 "$w/ctest.log"
