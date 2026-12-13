import pandas as pd
import datumesh


def f():
    df = datumesh.slice("sales", region="*", product="*", exact=True)
    assert isinstance(df, pd.DataFrame), type(df)
    assert list(df.columns) == ["region", "product", "units", "price"], list(df.columns)
    df["revenue"] = [int(u) * p for u, p in zip(df["units"], df["price"])]
    totals = df.groupby("region")["revenue"].sum()
    return [{"region": r, "revenue": totals[r]} for r in sorted(totals.index)]
