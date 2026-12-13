"""Fixtures for tests that drive the real qsim kernel module.

These run inside the test VM (``make test``). Anywhere else they are
skipped, unless QSIM_REQUIRE_DEVICE=1 is set, in which case a missing
module is an error rather than a skip.

Every test is also guarded by the kernel log: if a test makes the kernel
print a BUG, WARNING, KASAN, UBSAN or lockdep report, the test fails with
that report, even if its own assertions passed.
"""

from __future__ import annotations

import os
import re
import subprocess
from collections.abc import Iterator
from pathlib import Path

import pytest

import pyqsim
from pyqsim import Backend, QSim

KERNEL_SPLAT = re.compile(
    r"BUG:|WARNING:|KASAN|UBSAN|Oops|general protection|"
    r"possible (recursive|circular) locking|inconsistent lock state|"
    r"sleeping function called from invalid context|scheduling while atomic|"
    r"INFO: task .* blocked|refcount_t:|list_(add|del) corruption|"
    r"kmemleak|Unable to handle"
)


def _device_unavailable() -> str | None:
    if os.geteuid() != 0:
        return "needs root (run the suite with 'make test')"
    if not os.environ.get("QSIM_MODULE") and not Path("/sys/module/qsim").exists():
        probe = subprocess.run(["modinfo", "qsim"], capture_output=True)
        if probe.returncode != 0:
            return "qsim module not available (run the suite with 'make test')"
    return None


def pytest_collection_modifyitems(config: pytest.Config, items: list[pytest.Item]) -> None:
    reason = _device_unavailable()
    if reason is None:
        return
    if os.environ.get("QSIM_REQUIRE_DEVICE") == "1":
        raise pytest.UsageError(f"QSIM_REQUIRE_DEVICE=1 but {reason}")
    here = Path(__file__).parent
    for item in items:
        if here in Path(item.fspath).parents:
            item.add_marker(pytest.mark.skip(reason=reason))


def _kernel_log() -> list[str]:
    return subprocess.run(["dmesg"], capture_output=True, text=True).stdout.splitlines()


@pytest.fixture(autouse=True)
def kernel_log_guard() -> Iterator[None]:
    before = len(_kernel_log())
    yield
    new = _kernel_log()[before:]
    splats = [i for i, line in enumerate(new) if KERNEL_SPLAT.search(line)]
    if splats:
        start = max(splats[0] - 2, 0)
        report = "\n".join(new[start : start + 60])
        pytest.fail(f"kernel reported a problem during this test:\n{report}", pytrace=False)


@pytest.fixture(params=[Backend.NONE, Backend.KFIFO], ids=["backend=none", "backend=kfifo"])
def dev(request: pytest.FixtureRequest) -> Iterator[QSim]:
    """A fresh qsim instance, once per buffer backend."""
    with pyqsim.session(backend=request.param) as device:
        yield device


@pytest.fixture
def kfifo_dev() -> Iterator[QSim]:
    """A fresh qsim instance with the triggered kfifo buffer."""
    with pyqsim.session(backend=Backend.KFIFO) as device:
        yield device


@pytest.fixture
def transparent(dev: QSim) -> QSim:
    """``dev`` configured so that ADC == loopback == DAC."""
    dev.set_driver_mode(pyqsim.DriverMode.SINGLE)
    dev.configure_transparent()
    return dev
