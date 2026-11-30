"""Nonblocking deletion of a trigger polled by a Windows native process."""


def release_trigger(path):
    """Return False only for a transient Windows sharing/lock violation.

    The caller must enforce a retry deadline. Other failures remain errors.
    """
    try:
        path.unlink(missing_ok=True)
    except OSError as error:
        if getattr(error, 'winerror', None) in (32, 33):
            return False
        raise
    return True
