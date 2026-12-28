# Catatan Pemisahan `igos-bayu`

Dokumen ini mencatat kondisi awal (baseline) repositori `igos-bayu` hasil clone/fork dari [`igos-nusantara/bayu`](https://github.com/igos-nusantara/bayu) sebelum pembersihan file build/compose ISO (yang sudah dipisahkan ke [`igosnusantara/igos-builder`](https://github.com/igosnusantara/igos-builder)).

Fokus `igos-bayu` setelah pemisahan: packaging dan build RPM `nabau`, `bayu-desktop`, serta dependensi terkait (target publish ke `https://r2.igos-nusantara.or.id/26/bayu/`).

## Baseline Awal (Sebelum Pembersihan)

- **Tanggal pencatatan**: 2026-12-28
- **Branch**: `main` (mengikuti `upstream/main`, working tree bersih)
- **Ukuran total (`du -sh .`)**: `140M`
- **Rincian ukuran per direktori/file**:
  - `components/`: `101M`
  - `.git/`: `35M`
  - `docs/`: `2.2M`
  - `packaging/`: `1.4M`
  - `builder/`: `660K`
  - `.github/`: `60K`
  - `tests/`: `44K`
  - File root (`LICENSE`, `README.md`, `Makefile`, `build.sh`, `LICENSE.cutefish`, `FORK.md`, `.gitignore`): `~64K`
- **Jumlah file (tanpa `.git`)**: `13,812`
- **Jumlah file (termasuk `.git`)**: `13,847`

## Status & Perubahan Setelah Pembersihan

- **Tanggal eksekusi**: 2026-12-28
- **Status Git**: perubahan masih *staged* / belum di-commit & belum di-push.

### Perbandingan Kapasitas & Jumlah File

| Metrik | Sebelum | Sesudah | Selisih |
|---|---:|---:|---:|
| Ukuran total (`du -sh .`) | `140M` | `140M` | `~700K` lebih kecil (termasuk `.git` 35M & `components` 101M) |
| `builder/` | `660K` | `20K` | `-640K` |
| `.github/` | `60K` | `52K` | `-8K` |
| `tests/` | `44K` | *(dihapus)* | `-44K` |
| `README.md` | `16K` | `12K` | `-4K` |
| Jumlah file (tanpa `.git`) | `13,812` | `13,774` | `-38` (`39` entri dihapus via `git rm` termasuk 1 symlink `builder/profiles/almalinux/rootfs`, `+1` file baru `README-igos-bayu.md`) |
| Jumlah file (termasuk `.git`) | `13,847` | `13,809` | `-38` |

### File/Direktori yang Dihapus (`git rm`)

- `builder/build-iso.sh`
- `builder/build-image.sh`
- `builder/lib.sh`
- `builder/run-vm.sh`
- `builder/publish-nightly.sh`
- `builder/mirror-android.sh`
- `builder/patches/anaconda-rsync-failures.patch`
- `builder/profiles/` (seluruh `almalinux/` dan `igos/`, termasuk `profile.conf`, `repos.d/`, `rootfs/`, dan symlink `builder/profiles/almalinux/rootfs`)
- `.github/workflows/prune-nightly.yml`
- `.github/workflows/android-mirror.yml`
- `tests/installer/` (`README.md`, `e2e.py`, `mkdisk.sh`)

### File yang Diedit

- `Makefile`: menghapus variabel `PROFILE`, `NAME`, `ISO`, `IMAGE`, `SCENARIOS` serta target `iso`, `image`, `vm`, `iso-vm`, `e2e`; mengubah `all: packages iso` → `all: packages`.
- `.github/workflows/release.yml`: menghapus step `Build ISO` & `Publish ISO`, memindahkan `packaging/fetch-lapis.sh` dan `builder/sign-rpms.sh` ke step `Fetch lapis and sign RPMs`, serta memperbarui komentar header.
- `README.md`: menghapus dokumentasi build ISO/image/VM, `Profiles`, nightly ISO, dan referensi `mirror-android.sh`; menambahkan rujukan ke [`igosnusantara/igos-builder`](https://github.com/igosnusantara/igos-builder/).
- `docs/building.md`: menghapus entri output/target/variabel terkait ISO, image, VM, dan e2e serta dokumentasi publish ISO nightly.

### Verifikasi

- Pemeriksaan `grep` untuk referensi tertinggal (`build-iso`, `build-image`, `run-vm`, `publish-nightly`, `prune-nightly`, `mirror-android`, `android-mirror`, `builder/lib.sh`, `builder/profiles`, `anaconda-rsync-failures`, `tests/installer`) di luar `.git`, `components/`, dan file catatan ini: **bersih (0 temuan)**.
- `make help`: berjalan normal tanpa error dan hanya menampilkan target RPM, kernel, lapis, sign, serve, dan clean.
- Skrip helper RPM yang dipertahankan di `builder/`: `sign-rpms.sh`, `publish-repo.sh`, `rclone.sh`, `mkindex.py`.
