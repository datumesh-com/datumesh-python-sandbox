import numpy as np
import pandas as pd


def f():
    return [{"x": int(np.arange(4).sum()), "y": int(pd.Series([1, 2]).sum())}]
