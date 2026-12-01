#!/bin/bash
# The whole build: fetch-checked inputs, the image, CPython, numpy, pandas, the component, and its manifest.
#   run-all.sh DL WORK OUT
#   DL   a directory holding every file in PINS.sha256 (tools/fetch.sh fills it; checked again here)
#   WORK an empty work directory (build trees end up here, about 6 GB)
#   OUT  where the site directory, app.wasm, app.wasm.sha256 and site.manifest are written
# Every build step after the image runs with no network.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); DL=$(realpath "$1"); WORK=$(realpath "$2"); OUT=$(realpath "$3"); JOBS=${JOBS:-6}
(cd "$DL" && sha256sum -c --quiet "$HERE/PINS.sha256")
docker build -t datumesh-sandbox-build:1 "$HERE/img"                                       # step 0: the image (apt)
RUN="docker run --rm --network none -e JOBS=$JOBS -v $DL:/dl:ro -v $WORK:/w -v $HERE/build:/build:ro datumesh-sandbox-build:1 bash"
$RUN /build/cpython.sh                                                                     # step 1: CPython 3.14
$RUN /build/numpy.sh                                                                       # step 2: numpy 2.4.6
$RUN /build/pandas.sh                                                                      # step 3: pandas 3.0.2
$RUN -c "gcc -O2 -shared -fPIC -o /w/reproducible.so /build/shim/reproducible.c -lpthread -ldl"  # the step-4 shim: fixed randomness, clocks, file times and identities, sorted directories
docker run --rm --network none -e HOME=/tmp -e SOURCE_DATE_EPOCH=1764547200 \
  -v $DL:/dl:ro -v $WORK:/w:ro -v $HERE/component:/comp:ro -v $OUT:/out \
  python:3.13-slim@sha256:e48f59cdba69a3cbd9ed2cf0f348d90d45a8d350d98134cf1070bc106ee9ed90 bash /comp/component.sh   # step 4
# step 5: what the build made, as checksums (compared across independent builds in CI)
(cd "$OUT" && sha256sum app.wasm > app.wasm.sha256 && find site -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum > site.manifest)
cat "$OUT/app.wasm.sha256"; echo "site: $(wc -l < "$OUT/site.manifest") files, manifest $(sha256sum "$OUT/site.manifest" | cut -c1-16)"
