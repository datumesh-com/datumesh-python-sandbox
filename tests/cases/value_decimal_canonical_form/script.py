from decimal import Decimal


def f():
    return [{"x": Decimal("1.50")}, {"x": Decimal("1E+2")}, {"x": Decimal("0E-10")}, {"x": Decimal("2.5E-3")},
            {"x": Decimal("1." + "0123456789" * 4)}]    # 41 significant digits: a Decimal is never rounded
