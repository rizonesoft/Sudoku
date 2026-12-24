"""Put a whole folder in the place of another in one step, so that a fault leaves the old one or the new one."""

import ctypes
import os


def publish(made, kept):
    """Put the whole folder `made` in the place of `kept` in one step. What was there is in `made` then."""
    if not kept.exists():
        os.rename(made, kept)
        return
    exchange = 2
    libc = ctypes.CDLL(None, use_errno=True)
    if libc.renameat2(-100, os.fsencode(made), -100, os.fsencode(kept), exchange):
        code = ctypes.get_errno()
        raise OSError(code, os.strerror(code), str(kept))
