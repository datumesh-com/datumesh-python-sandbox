import time


def f():
    before = time.monotonic()
    time.sleep(1)
    time.sleep(0)
    return [{"returned": True, "clock_unchanged": time.monotonic() == before}]
