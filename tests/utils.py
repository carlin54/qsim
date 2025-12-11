import subprocess
from contextlib import contextmanager
from typing import List


def _read_dmesg_lines() -> List[str]:
    out = subprocess.check_output(
        ["sudo", "dmesg", "--ctime"],
        text=True,
        stderr=subprocess.STDOUT,
    )
    return out.splitlines()


@contextmanager
def capture_qsim_dmesg():
    before = set(_read_dmesg_lines())
    try:
        yield
    finally:
        after = _read_dmesg_lines()
        new_lines = [ln for ln in after if ln not in before]
        if new_lines:
            print("\n".join(new_lines))
