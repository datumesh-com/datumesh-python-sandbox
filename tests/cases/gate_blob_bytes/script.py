import datumesh


def f():
    raw = datumesh.blob("notes")
    binary = datumesh.blob("binary")
    return [
        {"check": "bytes", "v": type(raw) is bytes},
        {"check": "length", "v": len(raw)},
        {"check": "first line", "v": raw.splitlines()[0].decode("utf-8")},
        {"check": "binary round trip", "v": binary == bytes(range(256))},
        {"check": "binary sum", "v": sum(binary)},
    ]
