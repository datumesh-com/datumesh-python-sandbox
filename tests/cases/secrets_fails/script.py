import secrets


def f():
    return [{'x': secrets.token_hex(8)}]
