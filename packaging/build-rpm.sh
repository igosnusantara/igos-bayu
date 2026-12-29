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
  --target TARGET  Target build: all, bayu, nabau, bayu-dm, atau daftar koma
  -h, --help     Tampilkan bantuan ini dan keluar

Variabel lingkungan:
  TARGET         Target build (default: all); target dapat digabung dengan koma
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

Contoh:
  packaging/build-rpm.sh
  DNF_OFFLINE=1 TARGET=nabau packaging/build-rpm.sh
  TARGET=nabau packaging/build-rpm.sh
  packaging/build-rpm.sh --target bayu-dm
  TARGET=bayu,nabau BAYU_VERSION=0.3.39 BAYU_RELEASE=1 packaging/build-rpm.sh
EOF
}

TARGET=${TARGET:-all}
DNF_OFFLINE=${DNF_OFFLINE:-0}
DNF_CACHE_DIR=${DNF_CACHE_DIR:-$HOME/.cache/bayu-dnf}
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
      bayu|nabau|bayu-dm) ;;
      *) echo "ERROR: Target tidak valid: '$item' (pilihan: bayu, nabau, bayu-dm, all)" >&2; exit 1 ;;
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

log() { echo "[$(date '+%H:%M:%S')] $*"; }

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
log "      (tahap 'COMMIT bayu-builder' di akhir bisa memakan beberapa menit di WSL2)"
podman build --progress=plain -t bayu-builder \
  --build-arg DNF_OFFLINE="$DNF_OFFLINE" \
  -v "$DNF_CACHE_DIR":/var/cache/dnf:Z \
  -f "$build_context/Containerfile" "$build_context"

log "[2/4] Menjalankan packaging/rpmbuild.sh di dalam container bayu-builder (TARGET=$TARGET)..."
podman run --rm -e TARGET="$TARGET" \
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
