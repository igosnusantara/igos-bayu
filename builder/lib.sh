# Shared build-mode helpers (sourced by builder/ and packaging/ scripts).
# Native mode is opt-in via IGN_BUILD_MODE=native or NATIVE=1.
# Default stays podman so WSL2 Mini PC and GitHub Actions CI are unchanged.

is_native() {
  [[ ${IGN_BUILD_MODE:-} == native || ${NATIVE:-0} == 1 ]]
}

# Run a command with sudo when not already root (used only for privileged
# operations in native mode).
as_root() {
  if [[ $EUID -eq 0 ]]; then
    "$@"
  else
    sudo "$@"
  fi
}
