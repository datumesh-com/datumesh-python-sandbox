import datumesh


def f():
    datumesh.read('known', k=1)
    datumesh.read('secret', k=1)
    return []
