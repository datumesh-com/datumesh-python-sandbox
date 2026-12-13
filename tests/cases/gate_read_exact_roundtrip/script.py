import datumesh


def f():
    return [{'v': datumesh.read('rate', year=2025, exact=True) * 2}]
