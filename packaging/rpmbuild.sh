#!/usr/bin/env bash
# Builds the Bayu .src.rpm and .rpms from this checkout into out/rpms: one
# per component, bayu-desktop (the metapackage) and nabau; the icons, themes
# and wallpapers are noarch.
# Runs on AlmaLinux 10 with the BuildRequires installed (dnf builddep), as
# packaging/build-rpm.sh and .github/workflows/rpm.yml do.
# Version: a vX.Y.Z tag on HEAD gives X.Y.Z-1; otherwise the last tag (or
# 0.1.0) with a 0.<date>git<sha> snapshot release. BAYU_VERSION and
# BAYU_RELEASE override them, e.g. to test the upgrade from the last release,
# which a snapshot of its tag sorts below.
set -Eeuo pipefail
ROOT=$(realpath "$(dirname "$0")/..")
# shellcheck source=builder/lib.sh
source "$ROOT/builder/lib.sh"
cd "$ROOT"

usage() {
  cat <<'EOF'
Penggunaan:
  packaging/rpmbuild.sh [OPSI]

Deskripsi:
  Membangun .src.rpm dan .rpm Bayu dari HEAD ke out/rpms/.
  Biasanya dijalankan di dalam container AlmaLinux 10 (packaging/build-rpm.sh).

Opsi:
  --target TARGET  Target build: all, bayu, nabau, bayu-dm, bayu-compositor, atau daftar koma
  -h, --help     Tampilkan bantuan ini dan keluar

Variabel lingkungan:
  TARGET         Target build (default: all); contoh: bayu,nabau
  BAYU_VERSION   Override versi RPM (default: dari git tag / snapshot)
  BAYU_RELEASE   Override release RPM
  USE_WORKTREE   1: arsipkan working tree lokal; 0: arsipkan HEAD (default: 0)
EOF
}

TARGET=${TARGET:-all}
USE_WORKTREE=${USE_WORKTREE:-0}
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

case "$USE_WORKTREE" in
  0|1) ;;
  *) echo "ERROR: USE_WORKTREE harus 0 atau 1 (nilai: '$USE_WORKTREE')" >&2; exit 1 ;;
esac

TARGET=${TARGET//[[:space:]]/}
if [[ $TARGET == all ]]; then
  BAYU_TARGET=all
  HAS_BAYU=1
else
  HAS_BAYU=0
  HAS_NABAU=0
  HAS_DM=0
  HAS_COMPOSITOR=0
  HAS_APPLETS=0
  IFS=, read -r -a target_items <<< "$TARGET"
  for item in "${target_items[@]}"; do
    case "$item" in
      bayu) HAS_BAYU=1; HAS_DM=1 ;;
      nabau) HAS_NABAU=1 ;;
      bayu-dm) HAS_DM=1 ;;
      bayu-compositor) HAS_COMPOSITOR=1 ;;
      bayu-applets) HAS_APPLETS=1 ;;
      *) echo "ERROR: Target tidak valid: '$item' (pilihan: bayu, bayu-applets, bayu-compositor, nabau, bayu-dm, all)" >&2; exit 1 ;;
    esac
  done
  ((${#target_items[@]} > 0)) || { echo "ERROR: TARGET tidak boleh kosong" >&2; exit 1; }
  if ((HAS_COMPOSITOR && (HAS_BAYU || HAS_NABAU || HAS_DM || HAS_APPLETS))); then
    echo "ERROR: bayu-compositor harus dibangun sebagai target tunggal" >&2; exit 1
  elif ((HAS_COMPOSITOR)); then BAYU_TARGET=bayu-compositor
  elif ((HAS_APPLETS && (HAS_BAYU || HAS_NABAU || HAS_DM))); then
    echo "ERROR: bayu-applets harus dibangun sebagai target tunggal" >&2; exit 1
  elif ((HAS_APPLETS)); then BAYU_TARGET=bayu-applets
  elif ((HAS_BAYU && HAS_NABAU)); then BAYU_TARGET=all
  elif ((HAS_BAYU)); then BAYU_TARGET=bayu
  elif ((HAS_NABAU && HAS_DM)); then BAYU_TARGET=bayu-dm-nabau
  elif ((HAS_NABAU)); then BAYU_TARGET=nabau
  elif ((HAS_DM)); then BAYU_TARGET=bayu-dm
  else echo "ERROR: TARGET tidak boleh kosong" >&2; exit 1
  fi
fi

if ! is_native || [[ $(stat -c %u "$ROOT" 2>/dev/null || echo -1) != "$EUID" ]]; then
  git config --global --add safe.directory "$ROOT"
fi

if tag=$(git describe --tags --exact-match --match 'v[0-9]*' 2>/dev/null); then
  version=${tag#v}; release=1
else
  last=$(git describe --tags --abbrev=0 --match 'v[0-9]*' 2>/dev/null || echo v0.1.0)
  version=${last#v}; release=0.$(date -u +%Y%m%d%H%M)git$(git rev-parse --short HEAD)
fi
version=${BAYU_VERSION:-$version}
release=${BAYU_RELEASE:-$release}

log() { echo "[$(date '+%H:%M:%S')] $*"; }

log "Versi target: bayu-$version-$release (TARGET=$TARGET)"
if [[ -n ${RPM_TOPDIR:-} ]]; then
  top=$RPM_TOPDIR
  cleanup_top=0
else
  top=$(mktemp -d)
  cleanup_top=1
fi
mkdir -p "$top"/{BUILD,RPMS,SOURCES,SPECS,SRPMS}
if [[ ${USE_CCACHE:-1} != 0 ]] && command -v ccache >/dev/null 2>&1; then
  export CCACHE_NOHASHDIR=${CCACHE_NOHASHDIR:-1}
  export CCACHE_BASEDIR=${CCACHE_BASEDIR:-$top}
fi
if [[ $USE_WORKTREE == 1 ]]; then
  log "==> Source archive: working tree (USE_WORKTREE=1)"
  archive_files=$(mktemp "$top/SOURCES/worktree-files.XXXXXX")
  while IFS= read -r -d '' path; do
    case "/$path/" in
      */build/*|*/_build/*|*/_stage/*|*/__pycache__/*|*/CMakeFiles/*|*/.cache/*|*/target/*) continue ;;
    esac
    case "$path" in
      build/*|out/*|RPMS/*|*.log|*.iso|*.rpm|*.o|*.d|*.pyc|*.tar|*.tar.gz|*.tar.xz|*.tar.bz2|*.tar.zst|*.tgz|*/CMakeCache.txt|*/build.ninja|*/.ninja_log|*/.ninja_deps|*/cmake_install.cmake)
        continue
        ;;
    esac
    [[ -e $path || -L $path ]] || continue
    printf '%s\0' "$path" >> "$archive_files"
  done < <(git ls-files --cached --others --exclude-standard -z)
  tar --create --gzip -C "$ROOT" --null --files-from="$archive_files" \
    --transform="s|^|bayu-$version/|" \
    --format=gnu --file="$top/SOURCES/bayu-$version.tar.gz"
  rm -f "$archive_files"
else
  log "==> Source archive: git archive HEAD"
  git archive --format=tar.gz --prefix="bayu-$version/" -o "$top/SOURCES/bayu-$version.tar.gz" HEAD
fi
skia=components/bayu-toolkit/third_party
if [[ ! -d $skia/skia ]]; then
  log "Skia belum ada, menjalankan fetch-skia.sh..."
  components/bayu-toolkit/scripts/fetch-skia.sh
fi
log "Mengemas Skia ke SOURCES/skia.tar.gz..."
tar -C "$skia" --exclude=.git -czf "$top/SOURCES/skia.tar.gz" skia
# bayu-computer-use's crates, with the Cargo.lock that pins them, so the
# .src.rpm builds offline. Its .cargo/config.toml is for Debian's packages.
if ((HAS_BAYU)) || [[ $BAYU_TARGET == all ]]; then
  log "Melakukan cargo vendor untuk bayu-computer-use..."
  cu=$(mktemp -d)
  cp -a components/bayu-computer-use/. "$cu"
  rm -rf "$cu/.cargo" "$cu/target"
  (cd "$cu" && cargo vendor vendor >/dev/null)
  tar -C "$cu" -czf "$top/SOURCES/computer-use-vendor.tar.gz" vendor Cargo.lock
  rm -rf "$cu"
else
  log "Melewati cargo vendor bayu-computer-use (TARGET=$TARGET)"
fi

log "Menjalankan rpmbuild -ba packaging/bayu-desktop.spec (bayu_target=$BAYU_TARGET)..."
rpmbuild -ba packaging/bayu-desktop.spec --define "_topdir $top" \
  --define "bayu_version $version" --define "bayu_release $release" \
  --define "bayu_target $BAYU_TARGET"
log "Menyalin hasil SRPM/RPM ke out/rpms/..."
shopt -s nullglob
built_srpms=("$top"/SRPMS/bayu-desktop-"$version"-"$release"*.src.rpm)
built_rpms=("$top"/RPMS/*/*-"$version"-"$release"*.rpm)
((${#built_srpms[@]} > 0 && ${#built_rpms[@]} > 0)) || {
  echo "ERROR: Tidak ditemukan SRPM/RPM untuk bayu-$version-$release di $top" >&2
  exit 1
}
mkdir -p out/rpms
rm -f out/rpms/bayu-desktop-*.src.rpm
if [[ $BAYU_TARGET == all ]]; then
  # The full target replaces every Bayu package from earlier builds.
  rm -f out/rpms/bayu-*.rpm out/rpms/nabau-*.rpm out/rpms/xdg-desktop-portal-bayu-*.rpm
else
  # Every supported partial target builds bayu-toolkit too.
  rm -f out/rpms/bayu-toolkit-*.rpm
  if [[ $BAYU_TARGET == nabau || $BAYU_TARGET == bayu-dm-nabau ]]; then
    rm -f out/rpms/nabau-*.rpm
  fi
fi
cp -v "${built_srpms[@]}" "${built_rpms[@]}" out/rpms/
if ((cleanup_top)); then
  rm -rf "$top"
fi
ls -lh out/rpms
