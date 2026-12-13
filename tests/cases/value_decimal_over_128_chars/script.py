from decimal import Decimal


def f():
    return [{"x": Decimal("1")}, {"x": Decimal("1." + "1" * 130)}]
