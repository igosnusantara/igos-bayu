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
cd "$ROOT"

usage() {
  cat <<'EOF'
Penggunaan:
  packaging/rpmbuild.sh [OPSI]

Deskripsi:
  Membangun .src.rpm dan .rpm Bayu dari HEAD ke out/rpms/.
  Biasanya dijalankan di dalam container AlmaLinux 10 (packaging/build-rpm.sh).

Opsi:
  --only MODE    Target build subset: all (default), nabau, bayu-dm, bayu
  -h, --help     Tampilkan bantuan ini dan keluar

Variabel lingkungan:
  ONLY           Sama dengan --only (default: all)
  BAYU_VERSION   Override versi RPM (default: dari git tag / snapshot)
  BAYU_RELEASE   Override release RPM
EOF
}

ONLY=${ONLY:-all}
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

git config --global --add safe.directory "$ROOT"

if tag=$(git describe --tags --exact-match --match 'v[0-9]*' 2>/dev/null); then
  version=${tag#v}; release=1
else
  last=$(git describe --tags --abbrev=0 --match 'v[0-9]*' 2>/dev/null || echo v0.1.0)
  version=${last#v}; release=0.$(date -u +%Y%m%d%H%M)git$(git rev-parse --short HEAD)
fi
version=${BAYU_VERSION:-$version}
release=${BAYU_RELEASE:-$release}

log() { echo "[$(date '+%H:%M:%S')] $*"; }

log "Versi target: bayu-$version-$release (ONLY=$ONLY)"
top=$(mktemp -d)
mkdir -p "$top/SOURCES"
log "Membuat tarball source dari HEAD (git archive)..."
git archive --format=tar.gz --prefix="bayu-$version/" -o "$top/SOURCES/bayu-$version.tar.gz" HEAD
skia=components/bayu-toolkit/third_party
if [[ ! -d $skia/skia ]]; then
  log "Skia belum ada, menjalankan fetch-skia.sh..."
  components/bayu-toolkit/scripts/fetch-skia.sh
fi
log "Mengemas Skia ke SOURCES/skia.tar.gz..."
tar -C "$skia" --exclude=.git -czf "$top/SOURCES/skia.tar.gz" skia
# bayu-computer-use's crates, with the Cargo.lock that pins them, so the
# .src.rpm builds offline. Its .cargo/config.toml is for Debian's packages.
if [[ $ONLY == all || $ONLY == bayu ]]; then
  log "Melakukan cargo vendor untuk bayu-computer-use..."
  cu=$(mktemp -d)
  cp -a components/bayu-computer-use/. "$cu"
  rm -rf "$cu/.cargo" "$cu/target"
  (cd "$cu" && cargo vendor vendor >/dev/null)
  tar -C "$cu" -czf "$top/SOURCES/computer-use-vendor.tar.gz" vendor Cargo.lock
  rm -rf "$cu"
else
  log "Melewati cargo vendor bayu-computer-use (ONLY=$ONLY)"
fi

log "Menjalankan rpmbuild -ba packaging/bayu-desktop.spec (bayu_only=$ONLY)..."
rpmbuild -ba packaging/bayu-desktop.spec --define "_topdir $top" \
  --define "bayu_version $version" --define "bayu_release $release" \
  --define "bayu_only $ONLY"
log "Menyalin hasil SRPM/RPM ke out/rpms/..."
mkdir -p out/rpms
cp -v "$top"/SRPMS/*.src.rpm "$top"/RPMS/*/*.rpm out/rpms/
rm -rf "$top"
ls -lh out/rpms
