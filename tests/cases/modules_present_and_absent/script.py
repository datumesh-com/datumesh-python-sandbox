import importlib


def f():
    rows = []
    for name in ["zlib", "gzip", "zipfile", "tarfile", "uuid", "decimal", "fractions", "zoneinfo", "datetime", "json", "csv", "io",
                 "bz2", "lzma", "mmap", "ctypes", "fcntl", "resource"]:
        try:
            importlib.import_module(name)
            rows.append({"module": name, "present": True})
        except ImportError:
            rows.append({"module": name, "present": False})
    return rows
