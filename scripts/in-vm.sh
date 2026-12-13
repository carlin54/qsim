#!/usr/bin/env bash
# Runs inside the test VM (as root): loads nothing itself -- the tests load
# and unload qsim per test -- just prepares the environment, runs pytest,
# and saves the kernel log.
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LOGS="$ROOT/.vm-logs"
mkdir -p "$LOGS"

mountpoint -q /sys/kernel/config || mount -t configfs none /sys/kernel/config

export QSIM_MODULE="$ROOT/qsim/qsim.ko"
export PYTHONDONTWRITEBYTECODE=1

echo ">> kernel: $(uname -r)"
# With no arguments run everything; otherwise run what was asked for.
(( $# )) || set -- "$ROOT/tests"
"$ROOT/.venv/bin/python" -m pytest -v -p no:cacheprovider \
	--junitxml="$LOGS/junit.xml" "$@"
status=$?

dmesg > "$LOGS/dmesg.log"
echo ">> kernel log saved to .vm-logs/dmesg.log"
exit $status
