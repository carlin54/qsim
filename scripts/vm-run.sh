#!/usr/bin/env bash
# Boot the qsim debug kernel in a throwaway QEMU VM (virtme-ng) and run the
# test suite, or open a shell, inside it.
#
#   scripts/vm-run.sh test [pytest args...]
#   scripts/vm-run.sh plots     regenerate docs/img/ from the driver
#   scripts/vm-run.sh shell
#
# The VM sees the host filesystem read-only (plus this repository
# read-write), runs as root, and has its own kernel. If the driver
# crashes that kernel, the VM exits and the host is untouched.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
KVER="${KVER:-6.18.67}"
QSIM_VM_DIR="${QSIM_VM_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/qsim-vm}"
KERNEL="${QSIM_KERNEL:-$QSIM_VM_DIR/linux-$KVER/arch/x86/boot/bzImage}"
VM_MEMORY="${VM_MEMORY:-2G}"
VM_CPUS="${VM_CPUS:-2}"
VM_TIMEOUT="${VM_TIMEOUT:-3600}"

mode="${1:-test}"
shift || true

[[ -f "$KERNEL" ]] || { echo "no kernel at $KERNEL; run 'make kernel'" >&2; exit 1; }
[[ -f "$ROOT/qsim/qsim.ko" ]] || { echo "qsim.ko not built; run 'make test'" >&2; exit 1; }

# Python environment for the tests, created on the host and reused in the VM.
if [[ ! -x "$ROOT/.venv/bin/python" ]]; then
	python3 -m venv "$ROOT/.venv"
	"$ROOT/.venv/bin/pip" install -q -e "$ROOT[dev,examples]"
fi

kvm_args=()
if [[ ! -w /dev/kvm ]]; then
	echo "warning: /dev/kvm not writable, VM will be slow (add yourself to the kvm group)" >&2
	kvm_args=(--disable-kvm)
fi

# An oops in the guest kernel panics it, which ends the VM with an error,
# rather than leaving the remaining tests to hang on a wedged driver.
append=(--append "oops=panic" --append "panic=-1")

# Run a command line inside the VM, as root, in this repository.
run_in_vm() {
	local vng_cmd=(vng ${VNG_VERBOSE:+--verbose} --run "$KERNEL" --user root
		--memory "$VM_MEMORY" --cpus "$VM_CPUS" --rwdir "$ROOT" --cwd "$ROOT"
		"${kvm_args[@]}" "${append[@]}" --exec "$1")
	# virtme-ng wants a terminal; under CI or a pipe, give it a pseudo-terminal.
	if [[ -t 0 && -t 1 ]]; then
		exec timeout --foreground "$VM_TIMEOUT" "${vng_cmd[@]}"
	else
		exec timeout "$VM_TIMEOUT" script -qefc "$(printf '%q ' "${vng_cmd[@]}")" /dev/null </dev/null
	fi
}

case "$mode" in
test)
	cmd="$ROOT/scripts/in-vm.sh"
	(( $# )) && cmd+=" $(printf '%q ' "$@")"
	run_in_vm "$cmd"
	;;
plots)
	run_in_vm "QSIM_MODULE=$ROOT/qsim/qsim.ko $ROOT/.venv/bin/python $ROOT/examples/plots.py"
	;;
shell)
	exec vng --run "$KERNEL" --user root --memory "$VM_MEMORY" --cpus "$VM_CPUS" \
		--rwdir "$ROOT" --cwd "$ROOT" "${kvm_args[@]}" "${append[@]}"
	;;
*)
	echo "usage: $0 test [pytest args...] | plots | shell" >&2
	exit 2
	;;
esac
