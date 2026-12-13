import numpy as np


def f():
    # Second trigger, the same mechanism: inverse transform of a complex prime-length input (Bluestein workspace over the limit).
    x = np.ones(16777213, dtype=np.complex128)
    return [{"x": int(np.fft.ifft(x).shape[0])}]
