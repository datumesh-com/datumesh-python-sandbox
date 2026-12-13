import pandas as pd


def f():
    pd.Series([1, 0]).apply(lambda v: 1 // v)
    return []
