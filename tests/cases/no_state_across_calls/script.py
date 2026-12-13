import builtins

import numpy as np
import pandas as pd


def f():
    n = getattr(builtins, "datumesh_counter", 0) + 1
    builtins.datumesh_counter = n
    np.datumesh_leak = n
    old = pd.get_option("display.max_rows")
    pd.set_option("display.max_rows", 3)
    return [{"counter": n, "numpy leak seen": hasattr(np, "datumesh_leak") and np.datumesh_leak != n, "max_rows before": old}]
