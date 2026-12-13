#!/usr/bin/env bash
# Build the small debug kernel the qsim tests run on.
#
# Downloads a Linux LTS release (once), configures it with virtme-ng's
# minimal VM config plus scripts/qsim-vm.config (IIO + KASAN/lockdep),
# and builds it in the source tree under $QSIM_VM_DIR.
#
# Environment:
#   KVER         kernel version to build        (default 6.18.67)
#   QSIM_VM_DIR  cache directory                 (default ~/.cache/qsim-vm)
#   KSRC         use an existing kernel source tree instead of downloading
#   JOBS         parallel make jobs              (default: bounded by free RAM)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
KVER="${KVER:-6.18.67}"
QSIM_VM_DIR="${QSIM_VM_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/qsim-vm}"
KSRC="${KSRC:-$QSIM_VM_DIR/linux-$KVER}"

# A kernel build with -j$(nproc) can use several GB of RAM. Size the job
# count from available memory (~1 GB per job) so the build can't push the
# host, or the WSL VM it runs in, into an out-of-memory state.
if [[ -z "${JOBS:-}" ]]; then
	avail_gb=$(awk '/MemAvailable/ {print int($2 / 1048576)}' /proc/meminfo)
	JOBS=$(( avail_gb < 2 ? 2 : avail_gb ))
	(( JOBS > $(nproc) )) && JOBS=$(nproc)
fi

mkdir -p "$QSIM_VM_DIR"

if [[ ! -f "$KSRC/Makefile" ]]; then
	major="${KVER%%.*}"
	url="https://cdn.kernel.org/pub/linux/kernel/v${major}.x"
	echo ">> downloading linux-$KVER"
	(
		cd "$QSIM_VM_DIR"
		curl -sSfLO "$url/linux-$KVER.tar.xz"
		curl -sSfLO "$url/sha256sums.asc"
		grep " linux-$KVER.tar.xz\$" sha256sums.asc | sha256sum -c -
		tar xf "linux-$KVER.tar.xz"
		rm -f "linux-$KVER.tar.xz"
	)
fi

cd "$KSRC"
if [[ ! -f .config || "$ROOT/scripts/qsim-vm.config" -nt .config ]]; then
	echo ">> configuring kernel"
	vng --kconfig >/dev/null
	scripts/kconfig/merge_config.sh -m .config "$ROOT/scripts/qsim-vm.config" >/dev/null
	make olddefconfig >/dev/null
	# Fail early if a required option was silently dropped by Kconfig.
	for opt in CONFIG_IIO_CONFIGFS CONFIG_IIO_SW_DEVICE CONFIG_IIO_TRIGGERED_BUFFER \
		   CONFIG_KASAN CONFIG_PROVE_LOCKING CONFIG_MODULES; do
		grep -q "^$opt=y" .config || { echo "error: $opt not enabled" >&2; exit 1; }
	done
fi

echo ">> building kernel with -j$JOBS in $KSRC"
make -j"$JOBS" bzImage modules
echo ">> kernel ready: $KSRC/arch/x86/boot/bzImage"
