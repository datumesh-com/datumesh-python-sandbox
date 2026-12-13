import datetime
from decimal import Decimal


def f():
    return [
        {"i": 3, "d": Decimal("2.5"), "s": "h\u00e9llo \u65e5\u672c\u8a9e \U0001F600", "b": True, "dt": datetime.date(2026, 1, 31)},
        {"i": -7, "d": Decimal("-0.125"), "s": "", "b": False, "dt": datetime.date(2024, 2, 29)},
    ]
