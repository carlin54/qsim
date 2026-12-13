"""Loading the qsim module and creating instances through configfs.

These helpers need root. They call ``sudo`` when not already root, which
is how they run on a developer machine; inside the test VM they run as
root directly.

Set ``QSIM_MODULE=/path/to/qsim.ko`` to load a freshly built module with
``insmod`` instead of an installed one with ``modprobe``.
"""

from __future__ import annotations

import contextlib
import logging
import os
import subprocess
import time
from collections.abc import Iterator
from pathlib import Path

from .device import Backend, QSim, _find_iio_device

logger = logging.getLogger("pyqsim")

CONFIGFS = Path("/sys/kernel/config")
QSIM_CONFIGFS = CONFIGFS / "iio" / "devices" / "qsim"

# Kernel modules qsim depends on, when IIO is not built into the kernel.
_DEPENDENCIES = (
    "industrialio",
    "industrialio-configfs",
    "industrialio-sw-device",
    "kfifo_buf",
    "industrialio-triggered-buffer",
)


def _run(*cmd: str, check: bool = True) -> subprocess.CompletedProcess[str]:
    if os.geteuid() != 0:
        cmd = ("sudo", *cmd)
    return subprocess.run(cmd, check=check, capture_output=True, text=True)


def _wait_for(predicate, timeout: float = 3.0, what: str = "condition") -> None:
    deadline = time.monotonic() + timeout
    while not predicate():
        if time.monotonic() > deadline:
            raise TimeoutError(f"timed out waiting for {what}")
        time.sleep(0.02)


def module_loaded() -> bool:
    return Path("/sys/module/qsim").is_dir()


def _ensure_configfs() -> None:
    if not (CONFIGFS / "iio").exists():
        _run("mount", "-t", "configfs", "none", str(CONFIGFS), check=False)


def load_module(backend: Backend = Backend.KFIFO) -> None:
    """Load qsim with the given buffer backend (reloading it if needed)."""
    if module_loaded():
        unload_module()
    for dep in _DEPENDENCIES:
        _run("modprobe", "-q", dep, check=False)  # no-op when built in

    module = os.environ.get("QSIM_MODULE")
    param = f"backend={int(backend)}"
    try:
        if module:
            _run("insmod", module, param)
        else:
            _run("modprobe", "qsim", param)
    except subprocess.CalledProcessError as exc:
        raise RuntimeError(f"loading qsim failed: {exc.stderr.strip()}") from exc

    _ensure_configfs()
    _wait_for(QSIM_CONFIGFS.is_dir, what=f"{QSIM_CONFIGFS} to appear")


def remove_instances() -> None:
    """Remove every qsim instance (rmdir of its configfs directory)."""
    if QSIM_CONFIGFS.is_dir():
        for inst in QSIM_CONFIGFS.iterdir():
            if inst.is_dir():
                _run("rmdir", str(inst), check=False)


def unload_module() -> None:
    remove_instances()
    if module_loaded():
        _run("rmmod", "qsim", check=False)
        _wait_for(lambda: not module_loaded(), what="qsim to unload")


def create_instance(name: str = "qsim0") -> None:
    """mkdir the configfs directory that instantiates a qsim device."""
    if not QSIM_CONFIGFS.is_dir():
        raise RuntimeError("qsim is not loaded (or CONFIG_IIO_CONFIGFS is missing)")
    if not (QSIM_CONFIGFS / name).exists():
        _run("mkdir", str(QSIM_CONFIGFS / name))
    _wait_for(lambda: _find_iio_device(name) is not None, what=f"IIO device {name}")


@contextlib.contextmanager
def session(backend: Backend = Backend.KFIFO, name: str = "qsim0") -> Iterator[QSim]:
    """Load qsim, create one instance, yield it, then tear everything down."""
    load_module(backend)
    try:
        create_instance(name)
        yield QSim(name, backend=backend)
    finally:
        unload_module()
