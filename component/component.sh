#!/bin/bash
# Step 4, inside python:3.13-slim (pinned in PINS.md) with no network: assemble the site directory from the builds of steps 2
# and 3 plus pandas' pure-Python dependencies, and build the sealed component. Mounts: /dl (pins, read-only), /w (the work
# directory of steps 1-3), /comp (this folder, read-only), /out (output).
set -euxo pipefail
SP=usr/local/lib/python3.14/site-packages
rm -rf /out/site && mkdir -p /out/site
cp -a /w/numpy-src/wasi-build/install/$SP/numpy /out/site/
cp -a /w/pandas-src/wasi-build/install/$SP/pandas /out/site/
find /out/site/numpy /out/site/pandas -type d -name tests -prune -exec rm -rf {} +     # as Pyodide ships them
cd /out/site
for w in python_dateutil-2.9.0.post0-py2.py3-none-any.whl six-1.17.0-py2.py3-none-any.whl tzdata-2025.2-py2.py3-none-any.whl; do
  python3 -m zipfile -e /dl/$w .
done
pip install -q --root-user-action ignore --no-index /dl/componentize_py-0.25.1-cp39-abi3-manylinux_2_28_x86_64.whl
# Reproducible snapshot: the guest's import system records file and directory times (bytecode headers, finder caches),
# and they differ between builds (extraction and build times, the checkout time of /comp). Every file and directory
# the snapshot reads gets the one time SOURCE_DATE_EPOCH, and no bytecode is written into the site.
: "${SOURCE_DATE_EPOCH:?}"
export PYTHONDONTWRITEBYTECODE=1
rm -rf /tmp/comp && cp -a /comp /tmp/comp
find /out/site /tmp/comp -name __pycache__ -prune -exec rm -rf {} +
# The guest writes no bytecode during the snapshot (a write stamps its directory with the real time, which the import
# system caches): every module is compiled here first by step 1's native CPython 3.14 (the guest's magic number), in
# unchecked-hash mode, which records no time. Then every file and directory gets SOURCE_DATE_EPOCH.
/w/cpython/builddir/build/install/bin/python3.14 -m compileall -q -j 1 --invalidation-mode unchecked-hash /out/site /tmp/comp
find /out/site /tmp/comp -exec touch -h -d "@$SOURCE_DATE_EPOCH" {} +
# componentize-py runs unprivileged, so the frozen (read-only) directories stay unwritten: the site and the template
# are frozen here, the directories componentize-py unpacks under its own TMPDIR by the shim (REPRO_FREEZE_UNDER).
find /out/site /tmp/comp -type d -exec chmod 0555 {} + ; find /out/site /tmp/comp -type f -exec chmod 0444 {} +
find /out/site /tmp/comp -exec touch -h -d "@$SOURCE_DATE_EPOCH" {} +
chmod 0777 /out; mkdir -p /tmp/cpy && chown 65534:65534 /tmp/cpy
cd /tmp/comp
# build/shim/reproducible.c: fixed randomness, clocks, file times and file identities, and sorted directories, for the pre-initialisation.
setpriv --reuid=65534 --regid=65534 --clear-groups env HOME=/tmp/cpy TMPDIR=/tmp/cpy REPRO_FREEZE_UNDER=/tmp/cpy SOURCE_DATE_EPOCH=$SOURCE_DATE_EPOCH \
  LD_PRELOAD=/w/reproducible.so componentize-py -d /tmp/comp/app.wit -w app componentize app -o /out/app.wasm -p /tmp/comp -p /out/site
chmod -R u+w /out/site; ls -l /out/app.wasm
