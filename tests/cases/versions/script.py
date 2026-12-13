import sys

import numpy
import pandas


def f():
    return [{"what": "numpy", "v": numpy.__version__}, {"what": "pandas", "v": pandas.__version__},
            {"what": "python", "v": "%d.%d" % sys.version_info[:2]}]
