import datumesh


def f():
    datumesh.read('known', k=1)
    datumesh.slice('secret', k='*')
    return []
