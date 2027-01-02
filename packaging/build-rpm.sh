#!/usr/bin/env bash
# Builds the Bayu RPMs (one per component, bayu-desktop the metapackage that
# pulls them in, nabau) in the AlmaLinux 10 build container and publishes them
# as a dnf repository in out/repo. Icons, themes and wallpapers are noarch.
set -Eeuo pipefail
ROOT=$(realpath "$(dirname "$0")/..")
# shellcheck source=builder/lib.sh
source "$ROOT/builder/lib.sh"
cd "$ROOT"

usage() {
  cat <<'EOF'
Penggunaan:
  packaging/build-rpm.sh [OPSI]
  packaging/build-rpm.sh --target TARGET

Deskripsi:
  Membangun RPM Bayu di container AlmaLinux 10 bernama bayu-builder. Skrip
  menyiapkan image builder bila perlu, membangun target yang dipilih,
  menyalin RPM ke out/rpms/, lalu memperbarui repositori lokal out/repo/.
  Tanpa TARGET atau --target, skrip membangun semua paket.

Opsi:
  --target TARGET  Pilih target tunggal atau daftar target dipisahkan koma.
                   Bentuk --target TARGET dan --target=TARGET sama-sama berlaku.
  -h, --help       Tampilkan bantuan ini dan keluar tanpa menjalankan build.

Target build:
  all             Seluruh subpackage desktop Bayu dan Nabau (default).
  bayu            Seluruh desktop Bayu tanpa Nabau.
  bayu-applets    toolkit, framework, compositor, dan Settings.
  bayu-compositor toolkit, framework, dan compositor saja.
  bayu-dm         toolkit dan Bayu Display Manager.
  nabau           toolkit dan installer Nabau.
  bayu,nabau      Build penuh; setara dengan all.
  bayu-dm,nabau   Build parsial toolkit, Bayu Display Manager, dan Nabau.

Variabel lingkungan:
  TARGET         Target build; setara dengan --target (default: all).
  BAYU_VERSION   Versi RPM (default: dari tag/snapshot repository).
  BAYU_RELEASE   Release RPM (default: dari tag/snapshot repository).
  DNF_OFFLINE    0: gunakan repositori DNF dan cache lokal (default).
                 1: gunakan cache lebih dulu; paket yang kurang masih dapat
                    diunduh dari repositori yang dikonfigurasi.
  DNF_CACHE_DIR  Cache RPM DNF (default: ~/.cache/bayu-dnf).
  USE_CCACHE     0: nonaktifkan ccache; selain itu ccache aktif (default: 1).
  CCACHE_DIR     Lokasi cache host (default: ~/.cache/ccache).
  USE_WORKTREE   1: arsipkan working tree lokal; 0: arsipkan HEAD (default: 0).

Contoh:
  # Bantuan
  packaging/build-rpm.sh --help
  packaging/build-rpm.sh -h

  # Build penuh
  packaging/build-rpm.sh
  packaging/build-rpm.sh --target all

  # Build desktop Bayu, tanpa Nabau
  TARGET=bayu packaging/build-rpm.sh
  packaging/build-rpm.sh --target=bayu

  # Build target satu per satu
  TARGET=bayu-applets packaging/build-rpm.sh
  TARGET=bayu-compositor packaging/build-rpm.sh
  TARGET=bayu-dm packaging/build-rpm.sh
  TARGET=nabau packaging/build-rpm.sh

  # Build parsial gabungan yang didukung
  TARGET=bayu-dm,nabau packaging/build-rpm.sh
  packaging/build-rpm.sh --target bayu,nabau

  # Build offline-first dengan versi/release yang ditentukan
  DNF_OFFLINE=1 TARGET=bayu-applets BAYU_VERSION=0.3.44 BAYU_RELEASE=1 \
    packaging/build-rpm.sh
EOF
}

TARGET=${TARGET:-all}
DNF_OFFLINE=${DNF_OFFLINE:-0}
DNF_CACHE_DIR=${DNF_CACHE_DIR:-$HOME/.cache/bayu-dnf}
USE_CCACHE=${USE_CCACHE:-1}
USE_WORKTREE=${USE_WORKTREE:-0}
CCACHE_HOST_DIR=${CCACHE_DIR:-$HOME/.cache/ccache}
while (($#)); do
  case "$1" in
    -h|--help)
      usage
      exit 0
      ;;
    --target)
      TARGET=${2:?--target membutuhkan nilai target}
      shift 2
      ;;
    --target=*)
      TARGET=${1#*=}
      shift
      ;;
    *)
      echo "ERROR: Opsi tidak dikenal: $1" >&2
      usage >&2
      exit 1
      ;;
  esac
done

TARGET=${TARGET//[[:space:]]/}
if [[ $TARGET != all ]]; then
  IFS=, read -r -a target_items <<< "$TARGET"
  ((${#target_items[@]} > 0)) || { echo "ERROR: TARGET tidak boleh kosong" >&2; exit 1; }
  for item in "${target_items[@]}"; do
    case "$item" in
      bayu|nabau|bayu-dm|bayu-applets|bayu-compositor) ;;
      *) echo "ERROR: Target tidak valid: '$item' (pilihan: bayu, bayu-applets, bayu-compositor, nabau, bayu-dm, all)" >&2; exit 1 ;;
    esac
  done
fi

case "$DNF_OFFLINE" in
  0|1) ;;
  *)
    echo "ERROR: Nilai DNF_OFFLINE tidak valid: '$DNF_OFFLINE' (pilihan: 0 atau 1)" >&2
    exit 1
    ;;
esac

case "$USE_WORKTREE" in
  0|1) ;;
  *) echo "ERROR: USE_WORKTREE harus 0 atau 1 (nilai: '$USE_WORKTREE')" >&2; exit 1 ;;
esac

log() { echo "[$(date '+%H:%M:%S')] $*"; }

target_builds_nabau() {
  [[ $TARGET == all || ",$TARGET," == *",nabau,"* ]]
}

replace_repo_nabau() {
  if target_builds_nabau; then
    # The repo may contain an older Nabau build left by a previous run.
    rm -f out/repo/nabau-*.rpm
  fi
}

replace_repo_toolkit() {
  # bayu-toolkit is rebuilt for every target; keep only this run's packages.
  rm -f out/repo/bayu-toolkit-*.rpm
}

replace_repo_bayu_outputs() {
  if [[ $TARGET == all || $TARGET == bayu,nabau ]]; then
    # Keep the repository's Bayu packages on the same build as this full run.
    rm -f out/repo/bayu-*.rpm out/repo/nabau-*.rpm out/repo/xdg-desktop-portal-bayu-*.rpm
  else
    replace_repo_nabau
    replace_repo_toolkit
  fi
}

if [[ $USE_CCACHE != 0 ]]; then
  mkdir -p "$CCACHE_HOST_DIR"
  export CCACHE_DIR="$CCACHE_HOST_DIR"
  export CCACHE_NOHASHDIR=${CCACHE_NOHASHDIR:-1}
  log "==> ccache: enabled (host: $CCACHE_HOST_DIR)"
else
  log "==> ccache: disabled (USE_CCACHE=0)"
fi

if is_native; then
  log "[1/3] Mode native: menjalankan packaging/rpmbuild.sh langsung di host (TARGET=$TARGET)..."
  env TARGET="$TARGET" USE_WORKTREE="$USE_WORKTREE" \
    ${BAYU_VERSION:+BAYU_VERSION="$BAYU_VERSION"} \
    ${BAYU_RELEASE:+BAYU_RELEASE="$BAYU_RELEASE"} \
    "$ROOT/packaging/rpmbuild.sh"

  log "[2/3] Menyalin RPM ke out/repo/..."
  shopt -s nullglob
  rpms=(out/rpms/*.x86_64.rpm out/rpms/*.noarch.rpm)
  ((${#rpms[@]} > 0)) || { echo "ERROR: Tidak ada RPM hasil build di out/rpms/" >&2; exit 1; }
  mkdir -p out/repo
  replace_repo_bayu_outputs
  cp -v "${rpms[@]}" out/repo/

  log "[3/3] Memperbarui metadata repodata dengan createrepo_c..."
  createrepo_c -v --update "$ROOT/out/repo"
else
  mkdir -p "$DNF_CACHE_DIR"
  build_context=$(mktemp -d)
  trap 'rm -rf "$build_context"' EXIT
  cp packaging/Containerfile packaging/bayu-desktop.spec "$build_context/"
  mkdir -p "$build_context/repos.d"
  shopt -s nullglob
  repo_configs=(builder/repos.d/*.repo builder/repos.d/*.conf)
  if ((${#repo_configs[@]} == 0)); then
    echo "ERROR: Tidak ada file repositori .repo atau .conf di builder/repos.d/" >&2
    exit 1
  fi
  declare -A repo_names=()
  for repo_config in "${repo_configs[@]}"; do
    repo_name=$(basename "${repo_config%.*}")
    if [[ -n ${repo_names[$repo_name]+x} ]]; then
      echo "ERROR: Konfigurasi duplikat untuk repo '$repo_name' (.repo dan .conf)" >&2
      exit 1
    fi
    repo_names[$repo_name]=1
    cp "$repo_config" "$build_context/repos.d/$repo_name.repo"
  done
  log "[1/4] Build container image bayu-builder (repos dari builder/repos.d/*.repo dan *.conf, DNF_OFFLINE=$DNF_OFFLINE, cache=$DNF_CACHE_DIR)..."
  log "      (tahap 'COMMIT bayu-builder' di akhir bisa memakan beberapa menit pada sebagian lingkungan)"
  podman build --progress=plain -t bayu-builder \
    --build-arg DNF_OFFLINE="$DNF_OFFLINE" \
    -v "$DNF_CACHE_DIR":/var/cache/dnf:Z \
    -f "$build_context/Containerfile" "$build_context"

  log "[2/4] Menjalankan packaging/rpmbuild.sh di dalam container bayu-builder (TARGET=$TARGET)..."
  # The host cache directory was prepared above; build.sh uses the source tree
  # or RPM topdir as CCACHE_BASEDIR inside the container.
  EXTRA_PODMAN_ARGS=()
  if [[ $USE_CCACHE != 0 && -d "$CCACHE_HOST_DIR" ]]; then
    EXTRA_PODMAN_ARGS+=(
      -v "$CCACHE_HOST_DIR:/root/.cache/ccache:Z"
      -e CCACHE_DIR=/root/.cache/ccache
      -e "CCACHE_NOHASHDIR=$CCACHE_NOHASHDIR"
      -e USE_CCACHE=1
      -e PATH="/usr/lib64/ccache:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"
    )
    if [[ -n ${CCACHE_BASEDIR:-} ]]; then
      EXTRA_PODMAN_ARGS+=(-e "CCACHE_BASEDIR=$CCACHE_BASEDIR")
    fi
    if [[ -n ${RPM_TOPDIR:-} ]]; then
      EXTRA_PODMAN_ARGS+=(-e "RPM_TOPDIR=$RPM_TOPDIR")
    fi
  else
    EXTRA_PODMAN_ARGS+=(-e USE_CCACHE=0)
  fi
  podman run --rm -e TARGET="$TARGET" \
    -e "USE_WORKTREE=$USE_WORKTREE" \
    ${BAYU_VERSION:+-e BAYU_VERSION="$BAYU_VERSION"} \
    ${BAYU_RELEASE:+-e BAYU_RELEASE="$BAYU_RELEASE"} \
    "${EXTRA_PODMAN_ARGS[@]}" \
    -v "$ROOT":/src:Z -w /src bayu-builder packaging/rpmbuild.sh

  log "[3/4] Menyalin RPM ke out/repo/..."
  shopt -s nullglob
  rpms=(out/rpms/*.x86_64.rpm out/rpms/*.noarch.rpm)
  mkdir -p out/repo
  replace_repo_bayu_outputs
  cp -v "${rpms[@]}" out/repo/

  log "[4/4] Memperbarui metadata repodata dengan createrepo_c..."
  podman run --rm -v "$ROOT/out/repo":/repo:Z bayu-builder createrepo_c -v --update /repo
fi

log "Selesai. Daftar RPM di out/repo/:"
ls -lh out/repo/*.rpm
