import random

from decimal import Decimal


def f():
    first = [random.random() for _ in range(3)]
    return [{"i": i, "v": Decimal(repr(x))} for i, x in enumerate(first)] + [{"i": 9, "v": Decimal(random.getrandbits(32))}]
