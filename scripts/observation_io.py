"""Bounded file sharing retries for diagnostic observations on Windows.

No retry for malformed JSON, missing files, or other I/O errors. Callers must
still check observation freshness and guest identity before acting on a sample.
"""
import json
import time


def sharing_retry(operation, *, timeout=.25, now=time.monotonic, sleep=time.sleep):
    if not 0 < timeout <= 1:
        raise ValueError('Observation sharing timeout must be in (0, 1] seconds')
    deadline = now() + timeout
    while True:
        try:
            return operation()
        except PermissionError:
            remaining = deadline - now()
            if remaining <= 0:
                raise
            sleep(min(.01, remaining))


def read_json(path, **retry_options):
    text = sharing_retry(lambda: path.read_text(encoding='utf-8'), **retry_options)
    return json.loads(text)


def publish_json(path, value, **retry_options):
    """Single-writer publication; retain the complete temporary file on failure."""
    temporary = path.with_suffix(path.suffix + '.tmp')
    temporary.write_text(json.dumps(value, allow_nan=False), encoding='utf-8')
    sharing_retry(lambda: temporary.replace(path), **retry_options)
