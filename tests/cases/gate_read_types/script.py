import datetime
import decimal
import datumesh


def f():
    exact = datumesh.read("rate", year=2025, exact=True)
    plain = datumesh.read("rate", year=2025)
    count = datumesh.read("count", region="north")
    start = datumesh.read("start", plan="basic")
    label = datumesh.read("label", code="A")
    flag = datumesh.read("flag", code="A")
    return [
        {"check": "exact is Decimal", "ok": type(exact) is decimal.Decimal and exact == decimal.Decimal("0.25")},
        {"check": "default number is float", "ok": type(plain) is float and plain == 0.25},
        {"check": "integer is int", "ok": type(count) is int and count == 42},
        {"check": "date is date", "ok": type(start) is datetime.date and start == datetime.date(2026, 3, 1)},
        {"check": "string is str", "ok": type(label) is str and label == "caf\u00e9"},
        {"check": "bool is bool", "ok": flag is True},
    ]
