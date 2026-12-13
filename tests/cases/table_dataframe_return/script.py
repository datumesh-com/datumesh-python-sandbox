from decimal import Decimal
import pandas as pd


def f():
    df = pd.DataFrame({"k": ["b", "a"], "v": [Decimal("1.5"), Decimal("2")]})
    return df.sort_values("k")
