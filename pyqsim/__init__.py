"""Python bindings for the qsim IIO driver.

Typical use (as root, or with sudo available)::

    import pyqsim

    with pyqsim.session(backend=pyqsim.Backend.KFIFO) as dev:
        dev.set_loopback_gain_milli(1500)
        dev.write_dac([100, 200, 300, 400])
        dev.trigger_process_scan()
        print(dev.read_adc())

:mod:`pyqsim.model` is a pure-Python reference model of the same signal
chain, used by the test suite to check the driver bit-for-bit.
"""

from .device import (
    Backend,
    DriverMode,
    Mode,
    QSim,
    QSimError,
)
from .session import (
    create_instance,
    load_module,
    module_loaded,
    remove_instances,
    session,
    unload_module,
)

# Names used by the original bindings, kept so older scripts still run.
QSimBackend = Backend
QSimDriverMode = DriverMode
QSimMode = Mode

__all__ = [
    "Backend",
    "DriverMode",
    "Mode",
    "QSim",
    "QSimBackend",
    "QSimDriverMode",
    "QSimError",
    "QSimMode",
    "create_instance",
    "load_module",
    "module_loaded",
    "remove_instances",
    "session",
    "unload_module",
]
