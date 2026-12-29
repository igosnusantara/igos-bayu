#!/usr/bin/env bash
# Builds the Bayu RPMs (one per component, bayu-desktop the metapackage that
# pulls them in, nabau) in the AlmaLinux 10 build container and publishes them
# as a dnf repository in out/repo. Icons, themes and wallpapers are noarch.
set -Eeuo pipefail
ROOT=$(realpath "$(dirname "$0")/..")
cd "$ROOT"

usage() {
  cat <<'EOF'
Penggunaan:
  packaging/build-rpm.sh [OPSI]

Deskripsi:
  Membangun paket RPM Bayu di dalam container AlmaLinux 10 (bayu-builder),
  menyalin hasilnya ke out/rpms/ dan out/repo/, lalu memperbarui repodata.

Opsi:
  --only MODE    Target build subset: all (default), nabau, bayu-dm, bayu
  -h, --help     Tampilkan bantuan ini dan keluar

Variabel lingkungan:
  ONLY           Sama dengan --only (default: all)
                   all      : seluruh subpackage Bayu + nabau
                   nabau    : hanya bayu-toolkit + nabau
                   bayu-dm  : hanya bayu-toolkit + bayu-dm
                   bayu     : seluruh desktop Bayu tanpa nabau
  BAYU_VERSION   Override versi RPM (default: dari git tag / snapshot)
  BAYU_RELEASE   Override release RPM
  DNF_OFFLINE    0 (default): ambil RPM dari repositori & simpan ke cache lokal
                 1: pakai cache lokal dulu (--cacheonly); jika ada RPM kurang,
                    otomatis ambil kekurangannya dari repositori internet
  DNF_CACHE_DIR  Direktori cache dnf lokal (default: ~/.cache/bayu-dnf)
  MIRROR         no (default): pakai packaging/repo-igos.conf
                 yes: pakai packaging/repo-mirror.conf
  ALMA_MIRROR    Opsional: override manual URL mirror AlmaLinux
  EPEL_MIRROR    Opsional: override manual URL mirror EPEL

Contoh:
  packaging/build-rpm.sh
  MIRROR=yes packaging/build-rpm.sh
  MIRROR=no packaging/build-rpm.sh
  DNF_OFFLINE=1 ONLY=nabau packaging/build-rpm.sh
  ONLY=nabau packaging/build-rpm.sh
  packaging/build-rpm.sh --only bayu-dm
  ONLY=bayu BAYU_VERSION=0.3.39 BAYU_RELEASE=1 packaging/build-rpm.sh
EOF
}

ONLY=${ONLY:-all}
DNF_OFFLINE=${DNF_OFFLINE:-0}
DNF_CACHE_DIR=${DNF_CACHE_DIR:-$HOME/.cache/bayu-dnf}
MIRROR=${MIRROR:-no}
while (($#)); do
  case "$1" in
    -h|--help)
      usage
      exit 0
      ;;
    --only)
      ONLY=${2:?--only membutuhkan nilai: all, nabau, bayu-dm, atau bayu}
      shift 2
      ;;
    --only=*)
      ONLY=${1#*=}
      shift
      ;;
    *)
      echo "ERROR: Opsi tidak dikenal: $1" >&2
      usage >&2
      exit 1
      ;;
  esac
done

case "$ONLY" in
  all|nabau|bayu-dm|bayu) ;;
  *)
    echo "ERROR: Nilai ONLY tidak valid: '$ONLY' (pilihan: all, nabau, bayu-dm, bayu)" >&2
    exit 1
    ;;
esac

case "$DNF_OFFLINE" in
  0|1) ;;
  *)
    echo "ERROR: Nilai DNF_OFFLINE tidak valid: '$DNF_OFFLINE' (pilihan: 0 atau 1)" >&2
    exit 1
    ;;
esac

case "$MIRROR" in
  yes|no) ;;
  *)
    echo "ERROR: Nilai MIRROR tidak valid: '$MIRROR' (pilihan: yes atau no)" >&2
    exit 1
    ;;
esac

log() { echo "[$(date '+%H:%M:%S')] $*"; }

mkdir -p "$DNF_CACHE_DIR"
log "[1/4] Build container image bayu-builder (MIRROR=$MIRROR, DNF_OFFLINE=$DNF_OFFLINE, cache=$DNF_CACHE_DIR)..."
log "      (tahap 'COMMIT bayu-builder' di akhir bisa memakan beberapa menit di WSL2)"
podman build --progress=plain -t bayu-builder \
  --build-arg MIRROR="$MIRROR" \
  --build-arg DNF_OFFLINE="$DNF_OFFLINE" \
  ${ALMA_MIRROR:+--build-arg ALMA_MIRROR=$ALMA_MIRROR} \
  ${EPEL_MIRROR:+--build-arg EPEL_MIRROR=$EPEL_MIRROR} \
  -v "$DNF_CACHE_DIR":/var/cache/dnf:Z \
  -f packaging/Containerfile packaging

log "[2/4] Menjalankan packaging/rpmbuild.sh di dalam container bayu-builder (ONLY=$ONLY)..."
podman run --rm -e ONLY="$ONLY" \
  ${BAYU_VERSION:+-e BAYU_VERSION="$BAYU_VERSION"} \
  ${BAYU_RELEASE:+-e BAYU_RELEASE="$BAYU_RELEASE"} \
  -v "$ROOT":/src:Z -w /src bayu-builder packaging/rpmbuild.sh

log "[3/4] Menyalin RPM ke out/repo/..."
shopt -s nullglob
rpms=(out/rpms/*.x86_64.rpm out/rpms/*.noarch.rpm)
mkdir -p out/repo && cp -v "${rpms[@]}" out/repo/

log "[4/4] Memperbarui metadata repodata dengan createrepo_c..."
podman run --rm -v "$ROOT/out/repo":/repo:Z bayu-builder createrepo_c -v --update /repo

log "Selesai. Daftar RPM di out/repo/:"
ls -lh out/repo/*.rpm
