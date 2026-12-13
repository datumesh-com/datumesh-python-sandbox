import numpy as np
import pandas as pd


def f():
    return [{"x": np.int64(5)}, {"x": np.int32(-3)}, {"x": np.uint8(200)}, {"x": pd.Series([1, 2, 3]).sum()},
            {"x": np.arange(4).max()}]
