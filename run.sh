#!/usr/bin/env bash
set -euo pipefail
sudo rmdir /sys/kernel/config/iio/devices/qsim/qsim0 || true
sudo modprobe -r qsim || true
sudo rm -rf ./logs ./build
sudo dmesg -C

MODULE_NAME="qsim"
LOG_DIR="./logs"
BUILD_DIR="./build"

mkdir -p "${LOG_DIR}" "${BUILD_DIR}"
LOG_FILE="${LOG_DIR}/${MODULE_NAME}_$(date +%Y%m%d_%H%M%S).log"

make clean 2>&1 | tee -a "${LOG_FILE}" || true
if ! make 2>&1 | tee -a "${LOG_FILE}"; then
    echo "== [$(date)] Build failed! Stopping. ==" | tee -a "${LOG_FILE}"
    exit 1
fi

cp -a ./*.ko ./*.o ./*.mod.c Module.symvers "${BUILD_DIR}/" 2>/dev/null || true

if lsmod | grep -q "^${MODULE_NAME} "; then
    sudo modprobe -r "${MODULE_NAME}" 2>&1 | tee -a "${LOG_FILE}" || true
fi

sudo make install 2>&1 | tee -a "${LOG_FILE}"

sudo modprobe kfifo_buf 2>&1 | tee -a "${LOG_FILE}"

if lsmod | grep -q "^${MODULE_NAME} "; then
    sudo modprobe -r "${MODULE_NAME}" 2>&1 | tee -a "${LOG_FILE}" || true
fi

#dmesg | grep -i qsim | tail -n 50 | tee -a "${LOG_FILE}"

if [ -d ./tests ]; then
    #DMSG_LOG="${LOG_DIR}/${MODULE_NAME}_dmesg_$(date +%Y%m%d_%H%M%S).log"

    # Tail only lines containing "qsim"
    #sudo dmesg -wH | grep --line-buffered "qsim" | tee -a "${DMSG_LOG}" &
    #DMSG_PID=$!

    # Run all Python tests in the tests/ directory (verbose: print all tests and their result)
    # Add current directory to PYTHONPATH so tests can import from python package
    PYTHONPATH="$(pwd):${PYTHONPATH:-}" sudo -E ./venv/bin/python3 -m pytest -vv -rA ./tests/ 2>&1 | tee -a "${LOG_FILE}"

    # Stop dmesg tail
    #sudo kill "${DMSG_PID}" 2>/dev/null || true
    #echo "== filtered dmesg log written to ${DMSG_LOG} ==" | tee -a "${LOG_FILE}"
fi

