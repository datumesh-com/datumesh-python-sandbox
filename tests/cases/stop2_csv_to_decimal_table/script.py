"""Stop 2: one CSV file in (the invoice ledger), a table of Decimals out (what each customer owes)."""
import datetime
import io
from decimal import Decimal, ROUND_HALF_EVEN
from fractions import Fraction

import pandas as pd

import datumesh

CENT = Decimal("0.01")
VAT_RATE = Decimal("0.20")
COLUMNS = ["invoice", "customer", "issued", "qty", "unit_price"]


def money(x):
    """Round to the cent, half to even (the ledger's rule)."""
    return x.quantize(CENT, rounding=ROUND_HALF_EVEN)


def load_ledger():
    raw = datumesh.file("ledger")
    # Everything is read as text: the numbers are turned into Decimals ourselves, so no float is ever made.
    df = pd.read_csv(io.BytesIO(raw), dtype=str, keep_default_na=False)
    missing = [c for c in COLUMNS if c not in df.columns]
    if missing:
        raise ValueError("ledger lacks columns: " + ", ".join(missing))
    if df.empty:
        raise ValueError("ledger has no rows")
    df["qty"] = [int(x) for x in df["qty"]]
    df["unit_price"] = [Decimal(x) for x in df["unit_price"]]
    df["issued"] = [datetime.date.fromisoformat(x) for x in df["issued"]]
    for q, p in zip(df["qty"], df["unit_price"]):
        if q <= 0 or p < 0:
            raise ValueError("bad line: qty %d price %s" % (q, p))
    df["net"] = [q * p for q, p in zip(df["qty"], df["unit_price"])]
    return df


def per_customer(df):
    rows = []
    for customer, g in df.groupby("customer", sort=True):
        net = sum(g["net"], Decimal(0))
        vat = money(net * VAT_RATE)
        rows.append({
            "customer": customer,
            "invoices": int(g["invoice"].nunique()),
            "first_issued": min(g["issued"]),
            "net": net,
            "vat": vat,
            "gross": net + vat,
        })
    return rows


def add_shares(rows):
    total = sum((r["net"] for r in rows), Decimal(0))
    for r in rows:
        # An exact share of the grand total; the boundary rounds it to 34 significant digits.
        r["share"] = Fraction(r["net"]) / Fraction(total)
    return rows


def f():
    df = load_ledger()
    rows = add_shares(per_customer(df))
    # Self-check before answering: the shares add up to one, exactly.
    assert sum(r["share"] for r in rows) == 1, "shares do not add up"
    return rows
