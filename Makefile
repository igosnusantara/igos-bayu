# Bayu's build entry points: each target runs the script that does the work
# (the same ones, in the same order, as .github/workflows/release.yml).
# docs/building.md explains them. `make` alone lists the targets.

STAGE      ?= out/stage
COMPONENTS ?=

# What packaging/kernel/build-kernel.sh and packaging/wl/build-wl.sh build,
# for test-kernel.sh to find in their caches.
KERNEL_BUILD = $(shell sed -n 's/^KERNEL=$${KERNEL:-\(.*\)}$$/\1/p' packaging/kernel/build-kernel.sh).$(shell sed -n 's/^BUILD=$${BUILD:-\(.*\)}$$/\1/p' packaging/kernel/build-kernel.sh)
WL_RELEASE   = $(shell sed -n 's/^WL=$${WL:-\(.*\)}$$/\1/p' packaging/wl/build-wl.sh).$(shell sed -n 's/^WL_BUILD=$${WL_BUILD:-\(.*\)}$$/\1/p' packaging/wl/build-wl.sh)

.PHONY: help all desktop rpm kernel kernel-test lapis packages sign serve clean

help:
	@echo "Bayu build targets (docs/building.md):"
	@echo "  make desktop       components into STAGE=$(STAGE), for development (COMPONENTS=\"...\")"
	@echo "  make rpm           Bayu RPMs (per component) into out/repo"
	@echo "  make kernel        Bayu kernel, wl and usb_modeswitch into out/repo"
	@echo "  make kernel-test   test the kernel build (config, drivers, boot in QEMU)"
	@echo "  make lapis         lapis's latest release into out/repo"
	@echo "  make packages      rpm, kernel, kernel-test and lapis"
	@echo "  make sign          sign out/repo with the IGOS key (BAYU_REPO_GPG_KEY)"
	@echo "  make all           packages"
	@echo "  make serve         serve out/repo to running systems"
	@echo "  make clean         remove build/ and out/"

all: packages

desktop:
	STAGE=$(STAGE) $(if $(COMPONENTS),COMPONENTS="$(COMPONENTS)") ./build.sh

rpm:
	packaging/build-rpm.sh

kernel:
	packaging/kernel/build-kernel.sh
	packaging/wl/build-wl.sh
	packaging/usb-modeswitch/build-usb-modeswitch.sh

# A pass is kept with the build, so a kernel is tested once, as in releases.
kernel-test:
	@stamp=$(HOME)/.cache/bayu-kernel/$(KERNEL_BUILD)/tested-wl-$(WL_RELEASE); \
	if [ -f "$$stamp" ]; then echo "$(KERNEL_BUILD) with wl $(WL_RELEASE) passed before"; \
	else packaging/kernel/test-kernel.sh $(HOME)/.cache/bayu-kernel/$(KERNEL_BUILD) \
	  $(HOME)/.cache/bayu-wl/$(WL_RELEASE) && touch "$$stamp"; fi

lapis:
	packaging/fetch-lapis.sh

packages: rpm kernel kernel-test lapis

sign:
	builder/sign-rpms.sh

serve:
	packaging/serve-repo.sh

# Clean build artifacts; stay on this file system.
clean:
	rm -rf --one-file-system build out
