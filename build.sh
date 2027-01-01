#!/usr/bin/env bash
# Builds every component in dependency order.
# With STAGE set, each component is installed only into $STAGE and later
# components find earlier ones there (this is what the RPM does). Without it,
# each component is installed to / as upstream intends, which needs root.
#   COMPONENTS="bayu-toolkit ..."   build only these
#   JOBS=N                          parallel jobs (default: nproc)
set -Eeuo pipefail

ROOT=$(realpath "$(dirname "$0")")
BUILD=${BUILD:-$ROOT/build}
JOBS=${JOBS:-$(nproc)}
COMPONENTS=${COMPONENTS:-"bayu-toolkit bayu-framework qt-plugins icons bayu-core bayu-dm
filemanager terminal xdg-desktop-portal-bayu settings system-monitor text-editor
calendar bayu-compositor wallpapers gtk-theme nabau bayu-store"}

[[ -d $ROOT/components/bayu-toolkit/third_party/skia ]] || "$ROOT/components/bayu-toolkit/scripts/fetch-skia.sh"

if [[ -n ${STAGE:-} ]]; then
  STAGE=$(realpath -m "$STAGE")
  export CMAKE_PREFIX_PATH=$STAGE/usr
  export PKG_CONFIG_PATH=$STAGE/usr/lib64/pkgconfig:$STAGE/usr/share/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}
  export LD_LIBRARY_PATH=$STAGE/usr/lib64${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
  export PATH=$STAGE/usr/bin:$PATH
fi

USE_CCACHE=${USE_CCACHE:-1}
CMAKE_COMPILER_LAUNCHER_ARGS=(-DCMAKE_C_COMPILER_LAUNCHER= -DCMAKE_CXX_COMPILER_LAUNCHER=)
if [[ $USE_CCACHE != 0 ]] && command -v ccache >/dev/null 2>&1; then
  CCACHE_DIR=${CCACHE_DIR:-$HOME/.cache/ccache}
  if mkdir -p "$CCACHE_DIR" && [[ -w $CCACHE_DIR ]]; then
    export CCACHE_DIR
    export CCACHE_NOHASHDIR=${CCACHE_NOHASHDIR:-1}
    export CCACHE_BASEDIR=${CCACHE_BASEDIR:-$ROOT}
    CMAKE_COMPILER_LAUNCHER_ARGS=(
      -DCMAKE_C_COMPILER_LAUNCHER=ccache
      -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
    )
    echo "==> ccache aktif (CCACHE_DIR=$CCACHE_DIR, CCACHE_BASEDIR=$CCACHE_BASEDIR)"
  else
    echo "==> ccache dilewati: direktori cache tidak dapat ditulis ($CCACHE_DIR)"
  fi
elif [[ $USE_CCACHE != 0 ]]; then
  echo "==> ccache tidak ditemukan; kompilasi langsung"
else
  echo "==> ccache dimatikan (USE_CCACHE=0)"
fi

for c in $COMPONENTS; do
  echo "==> $c"
  cmake -S "$ROOT/components/$c" -B "$BUILD/$c" -G Ninja -DCMAKE_INSTALL_PREFIX=/usr \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF "${CMAKE_COMPILER_LAUNCHER_ARGS[@]}"
  cmake --build "$BUILD/$c" --parallel "$JOBS"
  if [[ -n ${STAGE:-} ]]; then DESTDIR=$STAGE cmake --install "$BUILD/$c"; else cmake --install "$BUILD/$c"; fi
done
