"""Template for a sealed componentize-py component with numpy and pandas. Everything imported here is in the
pre-initialised snapshot; at run time a sealed component has no site directory, so a lazy import would fail. Hence every
importable numpy and pandas submodule (tests and optional extras excluded) is imported at build time."""
import json
import importlib
import pkgutil
import numpy
import pandas
import wit_world

PREIMPORT = {"ok": 0, "failed": {}}
for _pkg in (numpy, pandas):
    for _m in pkgutil.walk_packages(_pkg.__path__, _pkg.__name__ + "."):
        if any(x in _m.name for x in (".tests", "conftest", "._pyinstaller", ".f2py", "_testing")):
            continue
        try:
            importlib.import_module(_m.name); PREIMPORT["ok"] += 1
        except Exception as _e:
            PREIMPORT["failed"][_m.name] = type(_e).__name__ + ": " + str(_e)[:80]


class WitWorld(wit_world.WitWorld):
    def ready(self) -> str:
        return "numpy " + numpy.__version__ + " pandas " + pandas.__version__

    def preimport(self) -> str:
        return json.dumps(PREIMPORT)
