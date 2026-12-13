import datetime
import decimal
import pandas as pd
import datumesh


def f():
    all_rows = datumesh.slice("sales", region="*", product="*")
    gadgets = datumesh.slice("sales", region="*", product="gadget")
    one = datumesh.slice("sales", region="south", product="widget")
    none = datumesh.slice("sales", region="nowhere", product="*")
    ev = datumesh.slice("events", day="*")
    return [
        {"check": "all rows", "ok": len(all_rows) == 5},
        {"check": "filter on one open arg", "ok": len(gadgets) == 2 and set(gadgets["region"]) == {"north", "east"}},
        {"check": "filter on two args", "ok": len(one) == 2},
        {"check": "empty slice keeps columns", "ok": len(none) == 0 and list(none.columns) == ["region", "product", "units", "price"]},
        {"check": "integer column is int64", "ok": str(all_rows["units"].dtype) == "int64"},
        {"check": "number column is Decimal objects", "ok": str(all_rows["price"].dtype) == "object" and all(type(x) is decimal.Decimal for x in all_rows["price"])},
        {"check": "bool column is bool", "ok": str(ev["ok"].dtype) == "bool"},
        {"check": "date cells are date", "ok": type(ev["day"].iloc[0]) is datetime.date},
        {"check": "string cells are str", "ok": type(ev["note"].iloc[0]) is str},
    ]
