#!/bin/bash
# N2 step 2, inside n2-build:1 with no network: numpy 2.4.6 from its sdist, cross-compiled for wasm32-wasip2 against the
# CPython of step 1, as shared modules componentize-py can link. Recipe adapted from dicej/wasi-wheels v0.0.3 (numpy/build.sh):
# CPython 3.14 instead of 3.15, wasip2 instead of wasip3, and wasi-sdk 33 without exception handling (componentize-py 0.25.1
# bundles libc++ from wasm32-wasip2/noeh), so C++ is compiled with -fexceptions without wasm EH and a throw aborts (shim/cxa_noeh.c).
set -euxo pipefail
W=/w; WASI_SDK=$W/wasi-sdk; CPY=$W/cpython/builddir/wasi/install; NATIVE=$W/cpython/builddir/build/install/bin/python3.14
cd $W
[ -d numpy-src ] || { tar xzf /dl/numpy-2.4.6.tar.gz && mv numpy-2.4.6 numpy-src; }
cd numpy-src
# patches, each with its reason, in /build/patches/numpy (applied once)
for p in /build/patches/numpy/*.patch; do [ -e "$p" ] || continue; patch -p1 -N --dry-run < $p >/dev/null 2>&1 && patch -p1 -N < $p; done
cd $W
cat > wasm-ld-wrapper.sh <<EOW
#!/bin/bash
args=("\$@")
for ((i=0; i<"\${#args[@]}"; ++i)); do case \${args[i]} in --start-group|--end-group) unset args[i];; esac; done
$WASI_SDK/bin/wasm-ld "\${args[@]}"
EOW
chmod +x wasm-ld-wrapper.sh
# numpy 2.4.6 vendors meson 1.9.2, which has no python.build_config option (wasi-wheels builds numpy main, whose meson has it).
# So meson's python is the native interpreter reading the wasi build's sysconfig data (the crossenv approach).
cat > pywasi <<EOP
#!/bin/bash
export _PYTHON_SYSCONFIGDATA_NAME=_sysconfigdata__wasi_wasm32-wasi _PYTHON_HOST_PLATFORM=wasi-wasm32
export PYTHONPATH=$W/cpython/builddir/wasi/build/lib.wasi-wasm32-3.14\${PYTHONPATH:+:\$PYTHONPATH}
exec $W/venv/bin/python "\$@"
EOP
chmod +x pywasi
# C++ throw without wasm EH (see shim/cxa_noeh.c)
$WASI_SDK/bin/clang --target=wasm32-wasip2 -fPIC -O2 -c /build/shim/cxa_noeh.c -o $W/cxa_noeh.o
cat > cross.txt <<EOC
[constants]
wasi_sdk = '$WASI_SDK'
cpython = '$CPY'
[built-in options]
c_args = ['--target=wasm32-wasip2', '-fPIC', '-I' + cpython + '/include/python3.14', '-D__EMSCRIPTEN__=1', '-DNPY_NO_SIGNAL'${EXTRA_C:-}]
cpp_args = ['--target=wasm32-wasip2', '-fPIC', '-I' + cpython + '/include/python3.14', '-D__EMSCRIPTEN__=1', '-DNPY_NO_SIGNAL', '-fexceptions'${EXTRA_CPP:-}]
c_link_args = ['--target=wasm32-wasip2', '-shared', cpython + '/lib/libpython3.14.so']
cpp_link_args = ['--target=wasm32-wasip2', '-shared', cpython + '/lib/libpython3.14.so', '$W/cxa_noeh.o']
[binaries]
c = wasi_sdk / 'bin/clang'
cpp = wasi_sdk / 'bin/clang++'
ar = wasi_sdk / 'bin/ar'
ld = '$W/wasm-ld-wrapper.sh'
python = '$W/pywasi'
c_ld = ld
cpp_ld = ld
[properties]
needs_exe_wrapper = true
longdouble_format = 'IEEE_QUAD_LE'
[host_machine]
system = 'wasi'
cpu_family = 'wasm32'
cpu = 'wasm'
endian = 'little'
EOC
jq -r '(.abi.extension_suffix |= ".cpython-314-wasm32-wasi.so")
   | (.suffixes.extensions |= [".cpython-314-wasm32-wasi.so", ".abi3.so", ".so"])
   | (.abi.stable_abi_suffix |= ".abi3.so")
   | (.libpython.dynamic |= "'"$CPY"'/lib/libpython3.14.so")
   | (.libpython.link_extensions |= true)' < $CPY/lib/python3.14/build-details.json > build-details.json
[ -d venv ] || { $NATIVE -m venv venv && venv/bin/pip install -q --no-index /dl/meson_python-0.22.1-py3-none-any.whl /dl/meson-1.12.1-py3-none-any.whl /dl/cython-3.3.2-py3-none-any.whl /dl/ninja-1.13.2-py3-none-manylinux2014_x86_64.manylinux_2_17_x86_64.whl /dl/pyproject_metadata-0.12.1-py3-none-any.whl /dl/packaging-26.4-py3-none-any.whl; }
source venv/bin/activate
cd numpy-src
rm -rf $W/numpy-src/wasi-build  # a reconfigure keeps the first cross-file options
python vendored-meson/meson/meson.py setup $W/numpy-src $W/numpy-src/wasi-build -Dbuildtype=release -Db_ndebug=if-release \
  --cross-file=$W/cross.txt -Dallow-noblas=true -Dblas=none -Dlapack=none \
  -Ddisable-threading=true -Ddisable-optimization=true ${EXTRA_MESON:-} 2>&1 | tail -30
cd wasi-build
ninja -j${JOBS:-6} 2>&1 | tail -${TAILN:-40}
python ../vendored-meson/meson/meson.py install --destdir install > install.log 2>&1 && find install -name "*.so" | wc -l
