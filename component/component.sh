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
cd /comp
componentize-py -d /comp/app.wit -w app componentize app -o /out/app.wasm -p /comp -p /out/site
ls -l /out/app.wasm
