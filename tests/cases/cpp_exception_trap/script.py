import numpy as np


def f():
    # A prime length, so pocketfft uses Bluestein's algorithm and allocates ~1 GiB of workspace: more than the harness's
    # memory limit (768 MiB). The failed allocation throws a C++ exception, which aborts: a trap, not a MemoryError.
    x = np.ones(16777213)
    y = np.fft.fft(x)
    return [{"x": int(y.shape[0])}]
