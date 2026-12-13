"""The `datumesh` module a script imports: the input gate over the host's WIT imports.

    read(name, **args)   one cell: Decimal (number), int (integer), str, bool, datetime.date
    slice(name, **args)  a pandas DataFrame; "*" is an open argument; number columns are object columns of Decimal
    blob(name, **args)   bytes
    asof()               the evaluation's as-of time, as the host's string

A failure the host returns (an undeclared input, a missing cell, ...) is raised as GateError, which carries the failure's
code and detail. If the script does not catch it, eval returns that failure as it is. The module keeps no state."""
import datetime
import decimal
import json

import pandas
import wit_world
from componentize_py_types import Err

__all__ = ["read", "slice", "blob", "asof", "GateError"]


class GateError(Exception):
    def __init__(self, code, detail):
        super().__init__(code + ": " + detail)
        self.code = code
        self.detail = detail


def _args(args):
    out = {}
    for k, v in args.items():
        if isinstance(v, float):
            raise ValueError("argument " + repr(k) + " is a float: floats come in a later version; pass a Decimal, an int or a str")
        if isinstance(v, (bool, int, str)) or v is None:
            out[k] = v
        elif isinstance(v, (decimal.Decimal, datetime.date)):
            out[k] = str(v) if isinstance(v, decimal.Decimal) else v.isoformat()
        else:
            raise TypeError("argument " + repr(k) + " has type " + type(v).__name__)
    return json.dumps(out, sort_keys=True, separators=(",", ":"))


def _call(fn, name, args):
    try:
        return fn(name, _args(args))
    except Err as e:
        raise GateError(e.value.code, e.value.detail) from None


def _cell(c):
    t, v = c["type"], c["value"]
    if t == "number":
        return decimal.Decimal(v)
    if t == "integer":
        return int(v)
    if t == "string":
        return v
    if t == "bool":
        return bool(v)
    if t == "date":
        return datetime.date.fromisoformat(v)
    raise ValueError("unknown cell type " + repr(t))


def read(name, /, **args):
    return _cell(json.loads(_call(wit_world.read, name, args)))


def slice(name, /, **args):
    table = json.loads(_call(wit_world.slice, name, args))
    columns = table["columns"]
    cells = [[_cell(c) for c in row] for row in table["rows"]]
    data = {}
    for i, col in enumerate(columns):
        values = [row[i] for row in cells]
        types = {row[i]["type"] for row in table["rows"]}
        if types == {"integer"}:
            data[col] = pandas.Series(values, dtype="int64")
        elif types == {"bool"}:
            data[col] = pandas.Series(values, dtype="bool")
        else:
            data[col] = pandas.Series(values, dtype=object)
    return pandas.DataFrame(data, columns=columns)


def blob(name, /, **args):
    return bytes(_call(wit_world.blob, name, args))


def asof():
    return wit_world.asof()
