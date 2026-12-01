#!/bin/bash
# N2 step 3, inside n2-build:1 with no network: pandas 3.0.2 from its sdist, cross-compiled for wasm32-wasip2 against the
# CPython of step 1 and the numpy of step 2, with numpy's cross file (C++ with -fexceptions and the throw shim).
# At configure time meson's python (pywasi: native CPython 3.14 reading the wasi sysconfig) cannot import a wasm numpy, so a
# shim package answers numpy.get_include() with the wasi numpy's headers and carries its .pxd files for Cython.
set -euxo pipefail
W=/w; NPSITE=$W/numpy-src/wasi-build/install/usr/local/lib/python3.14/site-packages
cd $W
[ -d pandas-src ] || { tar xzf /dl/pandas-3.0.2.tar.gz && mv pandas-3.0.2 pandas-src; }
# patches for stdlib modules WASI CPython lacks (see NOTES.md), applied once
for p in /build/patches/pandas/*.patch; do (cd pandas-src && patch -p1 -N --dry-run < $p >/dev/null 2>&1 && patch -p1 -N < $p); done
[ -e venv/lib/python3.14/site-packages/versioneer.py ] || venv/bin/pip install -q --no-index /dl/versioneer-0.29-py3-none-any.whl
rm -rf npshim && mkdir -p npshim/numpy
cat > npshim/numpy/__init__.py <<EOP
# configure-time stand-in for the wasm numpy (see pandas.sh)
__version__ = "2.4.6"
def get_include():
    return "$NPSITE/numpy/_core/include"
EOP
cp $NPSITE/numpy/__init__.pxd $NPSITE/numpy/__init__.cython-30.pxd npshim/numpy/
source venv/bin/activate
export PYTHONPATH=$W/npshim
cd pandas-src
rm -rf wasi-build
python $W/venv/bin/meson setup $W/pandas-src $W/pandas-src/wasi-build -Dbuildtype=release -Db_ndebug=if-release \
  --cross-file=$W/cross.txt ${EXTRA_MESON:-} 2>&1 | tail -40
cd wasi-build
ninja -k 0 -j${JOBS:-6} 2>&1 | tail -${TAILN:-60}
python $W/venv/bin/meson install --destdir install > install.log 2>&1 && find install -name "*.so" | wc -l
