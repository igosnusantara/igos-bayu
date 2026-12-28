#!/usr/bin/env bash
# Builds the Bayu RPMs (one per component, bayu-desktop the metapackage that
# pulls them in, nabau) in the AlmaLinux 10 build container and publishes them
# as a dnf repository in out/repo, ready for builder/. Icons, themes and
# wallpapers are noarch.
set -Eeuo pipefail
ROOT=$(realpath "$(dirname "$0")/..")
cd "$ROOT"

log() { echo "[$(date '+%H:%M:%S')] $*"; }

log "[1/4] Build container image bayu-builder (tahap 'COMMIT bayu-builder' di akhir bisa memakan beberapa menit di WSL2)..."
podman build --progress=plain -t bayu-builder ${ALMA_MIRROR:+--build-arg ALMA_MIRROR=$ALMA_MIRROR} \
  ${EPEL_MIRROR:+--build-arg EPEL_MIRROR=$EPEL_MIRROR} -f packaging/Containerfile packaging

log "[2/4] Menjalankan packaging/rpmbuild.sh di dalam container bayu-builder..."
podman run --rm -v "$ROOT":/src:Z -w /src bayu-builder packaging/rpmbuild.sh

log "[3/4] Menyalin RPM ke out/repo/..."
mkdir -p out/repo && cp -v out/rpms/*.x86_64.rpm out/rpms/*.noarch.rpm out/repo/

log "[4/4] Memperbarui metadata repodata dengan createrepo_c..."
podman run --rm -v "$ROOT/out/repo":/repo:Z bayu-builder createrepo_c -v --update /repo

log "Selesai. Daftar RPM di out/repo/:"
ls -lh out/repo/*.rpm
