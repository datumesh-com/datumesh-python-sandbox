#!/bin/bash
# N2 step 1, inside n2-build:1 with no network: CPython 3.14 (the commit componentize-py 0.25.1 embeds, dicej-cpython-0e13686)
# built natively (the build python) and for wasm32-wasip2 with wasi-sdk 33 (as componentize-py's release does), for headers,
# build-details.json and a libpython3.14.so to link extensions against. /dl read-only, /w work.
set -euxo pipefail
cd /w
[ -d /w/wasi-sdk ] || { tar xf /dl/wasi-sdk-33.0-x86_64-linux.tar.gz && mv wasi-sdk-33.0-x86_64-linux /w/wasi-sdk; }
[ -d /w/cpython ] || { tar xf /dl/cpython-v3.14.0-wasi-sdk-30.tar.gz && mv dicej-cpython-0e13686 /w/cpython; }
WASI_SDK=/w/wasi-sdk; C=/w/cpython
mkdir -p $C/builddir/build && cd $C/builddir/build
[ -x install/bin/python3.14 ] || { ../../configure --prefix=$PWD/install > configure.log 2>&1 && make -j${JOBS:-6} > make.log 2>&1 && make install > install.log 2>&1; }
mkdir -p $C/builddir/wasi && cd $C/builddir/wasi
if [ ! -e install/lib/libpython3.14.so ]; then
  WASI_SDK_PATH=$WASI_SDK CONFIG_SITE=../../Tools/wasm/wasi/config.site-wasm32-wasi CFLAGS="--target=wasm32-wasip2 -fPIC" LDFLAGS="--target=wasm32-wasip2" \
    ../../Tools/wasm/wasi-env ../../configure -C --host=wasm32-unknown-wasip2 --build=$(../../config.guess) \
    --with-build-python=$C/builddir/build/install/bin/python3.14 --prefix=$PWD/install --disable-test-modules --enable-ipv6 > configure.log 2>&1
  make -j${JOBS:-6} build_all > make.log 2>&1
  make install > install.log 2>&1 || true
  $WASI_SDK/bin/clang --target=wasm32-wasip2 -shared -o install/lib/libpython3.14.so -Wl,--whole-archive libpython3.14.a -Wl,--no-whole-archive \
    Modules/_hacl/libHacl_HMAC.a Modules/_hacl/libHacl_Hash_BLAKE2.a Modules/_hacl/libHacl_Hash_MD5.a Modules/_hacl/libHacl_Hash_SHA1.a \
    Modules/_hacl/libHacl_Hash_SHA2.a Modules/_hacl/libHacl_Hash_SHA3.a Modules/_decimal/libmpdec/libmpdec.a Modules/expat/libexpat.a \
    -lwasi-emulated-signal -lwasi-emulated-getpid -lwasi-emulated-process-clocks -ldl
fi
ls -la install/lib/libpython3.14.so install/include/python3.14/pyconfig.h; ls install/lib/python3.14/build-details.json
