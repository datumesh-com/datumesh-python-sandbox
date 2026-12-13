from fractions import Fraction

T = 10 ** 34


def f():
    # 35 significant digits, the last one a 5: a tie at 34 digits
    return [{"x": Fraction(T + 5, T)},     # previous digit 0 (even): stays
            {"x": Fraction(T + 15, T)},    # previous digit 1 (odd): goes up
            {"x": Fraction(-(T + 5), T)},
            {"x": Fraction(-(T + 15), T)},
            {"x": Fraction(T + 4, T)},     # below the tie
            {"x": Fraction(T + 6, T)}]     # above the tie
