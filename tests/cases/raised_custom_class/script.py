class PricingError(Exception):
    pass


def f():
    raise PricingError('no price for A1')
