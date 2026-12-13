import numpy as np
import pandas as pd


def f():
    s = pd.Series(range(10))
    df = pd.DataFrame({"g": ["a", "b", "a", "b", "a"], "v": [5, 1, 4, 2, 3]})
    return [
        {"what": "arange sum", "v": int(np.arange(1, 101).sum())},
        {"what": "sort", "v": ",".join(str(x) for x in pd.Series([3, 1, 2]).sort_values())},
        {"what": "rolling sum (C++)", "v": int(s.rolling(3).sum().iloc[-1])},
        {"what": "rolling max (C++)", "v": int(s.rolling(4).max().iloc[-1])},
        {"what": "groupby sum", "v": ",".join("%s=%d" % (k, v) for k, v in df.groupby("g")["v"].sum().items())},
        {"what": "unique", "v": ",".join(str(x) for x in np.unique(np.array([3, 1, 3, 2, 1])))},
        {"what": "merge", "v": len(df.merge(df, on="g"))},
    ]
