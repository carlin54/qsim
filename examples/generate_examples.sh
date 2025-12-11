#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
NOTEBOOK="${ROOT_DIR}/examples/qsim_overview.ipynb"
OUT_DIR="${ROOT_DIR}/examples/rendered"
BACKEND="${QSIM_BACKEND:-0}"
DEVICE="${QSIM_DEVICE:-qsim0}"

mkdir -p "${OUT_DIR}"
export PYTHONPATH="${ROOT_DIR}:${PYTHONPATH:-}"

sudo rmdir /sys/kernel/config/iio/devices/qsim/${DEVICE} 2>/dev/null || true
sudo modprobe -r qsim 2>/dev/null || true
sudo modprobe kfifo_buf 2>/dev/null || true
sudo modprobe qsim "backend=${BACKEND}"
sudo mkdir -p /sys/kernel/config/iio/devices/qsim/${DEVICE}

sleep 1

sudo ${ROOT_DIR}/venv/bin/python3 -m jupyter nbconvert \
  --to markdown \
  --execute "${NOTEBOOK}" \
  --ExecutePreprocessor.timeout=180 \
  --output "README" \
  --output-dir "${OUT_DIR}"

echo "Done! Output: ${OUT_DIR}/README.md"
