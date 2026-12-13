"""The runtime world of the Datumesh Python sandbox component: one entry point, eval, and the `datumesh` module (datumesh.py).
Everything imported here is in the pre-initialised snapshot; at run time a sealed component has no site directory, so a
lazy import would fail. Hence every importable numpy and pandas submodule (tests and optional extras excluded) and a list
of standard-library modules are imported at build time."""
import builtins
import datetime
import decimal
import fractions
import importlib
import json
import os
import pkgutil
import random
import time

import numpy
import pandas
import wit_world
from componentize_py_types import Err

import datumesh

PREIMPORT = {"ok": 0, "failed": {}}
for _pkg in (numpy, pandas):
    for _m in pkgutil.walk_packages(_pkg.__path__, _pkg.__name__ + "."):
        if any(x in _m.name for x in (".tests", "conftest", "._pyinstaller", ".f2py", "_testing")):
            continue
        try:
            importlib.import_module(_m.name); PREIMPORT["ok"] += 1
        except Exception as _e:
            PREIMPORT["failed"][_m.name] = type(_e).__name__ + ": " + str(_e)[:80]
for _name in ("abc", "argparse", "array", "ast", "base64", "binascii", "bisect", "calendar", "cmath", "codecs", "collections",
              "collections.abc", "contextlib", "copy", "csv", "dataclasses", "datetime", "decimal", "difflib", "enum",
              "fractions", "functools", "gzip", "hashlib", "heapq", "html", "io", "itertools", "json", "locale", "logging",
              "math", "numbers", "operator", "os", "pathlib", "pprint", "queue", "random", "re", "secrets", "select",
              "shutil", "socket", "statistics", "string", "struct", "subprocess", "sys", "tarfile", "tempfile", "textwrap",
              "threading", "time", "typing", "unicodedata", "urllib.parse", "urllib.request", "uuid", "warnings", "weakref",
              "zipfile", "zlib", "zoneinfo"):
    try:
        importlib.import_module(_name)
    except Exception as _e:
        PREIMPORT["failed"][_name] = type(_e).__name__ + ": " + str(_e)[:80]


# --- determinism inside the guest -------------------------------------------------------------------------------------
# Clocks (time.time, datetime.now: the as-of time; monotonic: fixed) and the WASI random source come from the host.
# Here: sleeping returns at once, and the sources of true randomness refuse.
def _sleep(seconds):
    if seconds < 0:
        raise ValueError("sleep length must be non-negative")


def _no_entropy(*_a, **_k):
    raise NotImplementedError("no source of true randomness in the sandbox: random is a fixed stream (random.seed, numpy.random.seed)")


def _apply_determinism():
    time.sleep = _sleep
    os.urandom = _no_entropy
    random._urandom = _no_entropy
    random.seed(20250101)
    numpy.random.seed(0)


_apply_determinism()


# --- converting the answer ---------------------------------------------------------------------------------------------
class _ValueFail(Exception):
    pass


MAX_NUMBER_CHARS = 128
FRACTION_DIGITS = 34


def _plain(negative, digits, exp):
    """The canonical form of (-1)^negative * digits * 10^exp: no exponent, no trailing zeros, no "-0"."""
    if digits == 0:
        return "0"
    while digits % 10 == 0:
        digits //= 10
        exp += 1
    s = str(digits)
    if abs(exp) + len(s) > 1000:
        raise _ValueFail("number has more than %d characters" % MAX_NUMBER_CHARS)
    if exp >= 0:
        s += "0" * exp
    else:
        n = -exp
        s = "0." + "0" * (n - len(s)) + s if len(s) <= n else s[:-n] + "." + s[-n:]
    if negative:
        s = "-" + s
    if len(s) > MAX_NUMBER_CHARS:
        raise _ValueFail("number has more than %d characters (%d)" % (MAX_NUMBER_CHARS, len(s)))
    return s


def _int_string(v):
    v = int(v)
    if v.bit_length() > 600:
        raise _ValueFail("number has more than %d characters" % MAX_NUMBER_CHARS)
    return _plain(v < 0, abs(v), 0)


def _decimal_string(d):
    if not d.is_finite():
        raise _ValueFail("a Decimal must be finite, got " + str(d))
    sign, digits, exp = d.as_tuple()
    return _plain(bool(sign), int("".join(map(str, digits))) if digits else 0, exp)


def _fraction_string(fr):
    n, d = abs(fr.numerator), fr.denominator
    if n == 0:
        return "0"
    lo, hi = 10 ** (FRACTION_DIGITS - 1), 10 ** FRACTION_DIGITS
    s = FRACTION_DIGITS - int((n.bit_length() - d.bit_length()) * 0.30103)
    while True:
        num, den = (n * 10 ** s, d) if s >= 0 else (n, d * 10 ** (-s))
        q, r = divmod(num, den)
        if q < lo:
            s += 1
        elif q >= hi:
            s -= 1
        else:
            break
    if 2 * r > den or (2 * r == den and q % 2 == 1):      # half to even, once
        q += 1
    return _plain(fr.numerator < 0, q, -s)


def _cell(v, column, row):
    where = "column %r, row %d: " % (column, row)
    if isinstance(v, (bool, numpy.bool_)):
        return {"type": "bool", "value": bool(v)}
    if isinstance(v, (int, numpy.integer)):
        return {"type": "number", "value": _int_string(v)}
    if isinstance(v, (float, numpy.floating)):
        raise _ValueFail(where + "got a float (" + type(v).__name__ + "); floats come in a later version, return a Decimal")
    if isinstance(v, decimal.Decimal):
        return {"type": "number", "value": _guard(where, _decimal_string, v)}
    if isinstance(v, fractions.Fraction):
        return {"type": "number", "value": _guard(where, _fraction_string, v)}
    if isinstance(v, str):
        return {"type": "string", "value": str(v)}
    if isinstance(v, datetime.date) and not isinstance(v, datetime.datetime):
        return {"type": "date", "value": datetime.date.isoformat(v)}
    raise _ValueFail(where + "a value of type " + type(v).__name__ + " is not allowed; return int, Decimal, Fraction, str, bool or datetime.date")


def _guard(where, fn, v):
    try:
        return fn(v)
    except _ValueFail as e:
        raise _ValueFail(where + str(e)) from None


def _extra_cell(v, column, row):
    """A cell of a column the signature does not declare: passed through so that the host can refuse the column by
    name; a value that is not allowed in a cell does not hide the column, it travels as an empty string."""
    try:
        return _cell(v, column, row)
    except _ValueFail:
        return {"type": "string", "value": ""}


def _table(result, outputs):
    extra = []
    if isinstance(result, pandas.DataFrame):
        missing = [c for c in outputs if c not in result.columns]
        if missing:
            raise _ValueFail("the DataFrame lacks the output columns " + ", ".join(map(repr, missing)))
        extra = sorted({str(c) for c in result.columns if c not in outputs})
        cols = [result[c].tolist() for c in outputs]
        xcols = [next(result[c].tolist() for c in result.columns if str(c) == e) for e in extra]
        rows = [[cols[j][i] for j in range(len(outputs))] for i in range(len(result))]
        xrows = [[xcols[j][i] for j in range(len(extra))] for i in range(len(result))]
    elif isinstance(result, (list, tuple)):
        rows = []
        for i, r in enumerate(result):
            if not isinstance(r, dict):
                raise _ValueFail("row %d is a %s, not a dict" % (i, type(r).__name__))
            missing = [c for c in outputs if c not in r]
            if missing:
                raise _ValueFail("row %d lacks the output columns %s" % (i, ", ".join(map(repr, missing))))
            rows.append([r[c] for c in outputs])
        extra = sorted({str(k) for r in result for k in r if k not in outputs})
        xrows = [[next((v for k, v in r.items() if str(k) == c), "") for c in extra] for r in result]
    else:
        raise _ValueFail("f() must return a list of dicts or a DataFrame, not " + type(result).__name__)
    out = [[_cell(v, outputs[j], i) for j, v in enumerate(row)] + [_extra_cell(v, extra[j], i) for j, v in enumerate(xr)]
           for i, (row, xr) in enumerate(zip(rows, xrows))]
    return json.dumps({"columns": list(outputs) + extra, "rows": out}, separators=(",", ":"))


def _failure(code, detail):
    return Err(wit_world.Failure(code, detail))


class WitWorld(wit_world.WitWorld):
    def eval(self, body: str, shape: str, call_json: str) -> str:
        try:
            if shape != "columns":
                raise _failure("E_PY_VALUE", "unknown shape " + repr(shape))
            outputs = json.loads(call_json)["outputs"]
            _apply_determinism()
            scope = {"__name__": "datumesh_script", "__builtins__": builtins}
            exec(compile(body, "<script>", "exec"), scope)
            f = scope.get("f")
            if not callable(f):
                raise _ValueFail("the script defines no function f")
            return _table(f(), outputs)
        except Err:
            raise
        except datumesh.GateError as e:
            raise _failure(e.code, e.detail)
        except _ValueFail as e:
            raise _failure("E_PY_VALUE", str(e))
        except BaseException as e:
            raise _failure("E_PY_RAISED", type(e).__name__ + ": " + str(e))
