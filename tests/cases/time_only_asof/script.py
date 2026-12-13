import datetime
import time

import pandas as pd

import datumesh


def f():
    t = time.time()
    return [
        {"check": "datumesh.asof()", "v": datumesh.asof()},
        {"check": "time.time() is the asof", "v": t == 1796126400.0},
        {"check": "time.time_ns()", "v": time.time_ns() == 1796126400 * 10 ** 9},
        {"check": "datetime.now(utc)", "v": datetime.datetime.now(datetime.timezone.utc).isoformat()},
        {"check": "datetime.utcnow", "v": datetime.datetime.utcnow().isoformat()},
        {"check": "date.today", "v": datetime.date.today()},
        {"check": "gmtime", "v": time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime())},
        {"check": "monotonic is fixed", "v": time.monotonic() == time.monotonic() and time.perf_counter() == time.perf_counter()},
        {"check": "pandas Timestamp.now", "v": pd.Timestamp.now().isoformat()},
    ]
