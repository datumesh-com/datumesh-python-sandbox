# datumesh-python-sandbox

This repository builds the **Python sandbox component** of Datumesh: CPython 3.14 with **numpy 2.4.6** and **pandas 3.0.2**, as one WebAssembly component (WASI preview 2, built with componentize-py 0.25.1).
- The build uses only pinned sources: every input file has its SHA-256 in `PINS.sha256`.
- The build is **reproducible**. CI builds it twice, on two independent runners, and fails unless the two outputs are byte-identical.

**How Datumesh uses it:**
- A Datumesh function written in Python names this component by its SHA-256, and that checksum is part of the function's identity. A new build of the packages is a new function.
- The `datumesh` command downloads the component by checksum the first time a Python function is used, and checks it before use. The component is never inside the command's binary.

## Status

- **Not released yet.** The build makes the **runtime world** (`component/app.wit`): `eval(body, shape, call-json)` and the gate imports `read`, `slice`, `blob`, `asof`, wrapped by the Python module `datumesh` (`read`, `slice`, `file`, `asof`). `tests/` holds the host harness and 80 cases. An instance serves one `eval`: start a fresh one from the snapshot for every call.
- **The first release, v0.1.0,** replaces the probe world with the runtime world. That world has one evaluation entry point and the input gate (`datumesh.read`, `datumesh.slice`, `datumesh.asof`).
- That release comes with step 4.5 of the Datumesh engine, Python as a runtime. The rules the runtime follows are below.
- A release is never replaced. A new build gets a new version and a new checksum.

## Build it

```sh
tools/fetch.sh dl                  # downloads every input in SOURCES and checks it against PINS.sha256
./run-all.sh dl work out           # about 17 minutes on 6 CPUs; work/ grows to about 6 GB
cat out/app.wasm.sha256
```

You need Docker and about 10 GB of disk.
- Step 0 builds the image `img/Dockerfile`, a Debian trixie-slim base at a pinned digest with native compilers. This is the only step that uses the network.
- Every later step runs in a container with `--network none`.

| Step | Script | What it does |
|---|---|---|
| 1 | `build/cpython.sh` | CPython 3.14: the commit componentize-py 0.25.1 embeds. It is built natively (the build Python), then for `wasm32-wasip2` with wasi-sdk 33, and linked into `libpython3.14.so`. |
| 2 | `build/numpy.sh` | numpy, cross-compiled with meson. No BLAS or LAPACK (numpy's lapack-lite), no threads, no SIMD dispatch, IEEE quad `long double`. |
| 3 | `build/pandas.sh` | pandas, cross-compiled with meson against step 2's numpy. 45 extension modules, the C++ window aggregations among them. |
| 4 | `component/component.sh` | Assembles the site directory (numpy and pandas without their tests; dateutil, six and tzdata), then builds the sealed component. `component/app.py` imports every numpy and pandas submodule at build time, so they are all in the snapshot. |
| 4 | `build/shim/reproducible.c` | Preloaded into componentize-py only, which pre-initialises the guest with the host's real random source, clocks and file metadata, and all of it would be in the snapshot. The shim gives: one fixed random stream per thread (Python's hash and random seeds); a deterministic clock per thread, starting at `SOURCE_DATE_EPOCH` (modules record times at import); directory listings sorted by name (componentize-py links the extension modules in the order it meets them); `SOURCE_DATE_EPOCH` as every file time, and componentize-py's unpacked temporary directories frozen read-only (the import system caches file and directory times; `component.sh` precompiles the bytecode with step 1's CPython in unchecked-hash mode and runs componentize-py unprivileged, so the guest writes nothing); and fixed file identities: the guest's device and inode numbers are a hash of the host's (wasmtime's metadata-hash) and land in the snapshot (wasi-libc's buffers, Python ints), so the stat-family syscalls, which wasmtime makes as raw syscalls, are trapped with a seccomp filter and answered with device 42, an inode hashed from the path, directory size 0 and a birth time even where the filesystem has none (wasmtime takes the guest's ctime from it); `getdents64` is trapped too, so the guest also lists directories sorted by name, whatever the filesystem's own order. It also shows the process 4 CPUs on any machine: the host's thread count otherwise reached the snapshot (2 bytes between a 6-CPU and a 4-CPU machine). |
| 5 | `run-all.sh` | Writes `app.wasm.sha256`, plus `site.manifest` (the SHA-256 of every file in the site directory). |

**What the build has given** (measured while the recipe was made):
- **Start:** an instance restores with numpy and pandas loaded in 0.06 s and 37 MB (wasmtime 50.0.1, precompiled).
- **Size:** the component is 77 MB, and 134 MB precompiled.
- **Correctness:** numerical results are bit-identical to native numpy and pandas on x86_64 and arm64.

## What the sandbox lacks

The component has no clock, network or file access of its own. In Datumesh the time a function sees is the as-of time of the evaluation. These are also missing:

- **Memory mapping (`mmap`):** `read_csv(memory_map=True)` is unavailable.
- **Foreign calls (`ctypes`, `cffi`):** the DataFrame interchange protocol and the clipboard are unavailable.
- **`bz2` and `lzma` (xz):** bz2 and xz compression are unavailable.
- **`fcntl` and `resource`.**
- **Threads:** numpy is built without threading.
- **SIMD dispatch, BLAS and LAPACK:** large linear algebra is slower than in a BLAS build.
- **The pandas extras numba, pyarrow, jinja2 and matplotlib:** not installed.

These do import: zlib, gzip, zipfile, tarfile, uuid, decimal, zoneinfo (with tzdata), threading and select.

**A C++ exception traps the component.** componentize-py 0.25.1 links the C++ runtime without exception handling. So numpy's C++ code (pocketfft, `unique`) is compiled with `-fexceptions` but without WebAssembly exception handling, and `build/shim/cxa_noeh.c` turns a throw into a message and an abort.
- numpy's Python layer already rejects the inputs that would throw (for example a zero-length FFT).
- A failed allocation inside pocketfft traps rather than raising `MemoryError`.
- In Datumesh a trap is a typed failure. The instance is discarded and a fresh one restored from the snapshot.

## The patches

| Patch | Why |
|---|---|
| `build/patches/numpy/01-temp-elide.patch` | numpy's temporary elision probes the C stack with `backtrace()` and `dladdr()`, which WASI lacks. It is turned off under `__wasi__`, as in dicej/wasi-wheels. |
| `build/patches/pandas/01-errors-lazy-ctypes.patch` | `pandas.errors` imports `ctypes` only for a Windows error. The import is moved into that function. |
| `build/patches/pandas/02-optional-mmap-ctypes.patch` | `mmap` and `ctypes` become optional where pandas imports them at module level. |

**Other build fixes, in the scripts:**
- numpy 2.4.6's vendored meson has no `python.build_config`, so meson's `python` is the native build Python reading the WASI build's sysconfig data (the crossenv approach).
- Every meson configure starts from an empty build directory, because a reconfigure silently keeps the first cross-file options.
- pandas' configure step gets a stand-in `numpy` package that points at the WASI numpy's headers and `.pxd` files.

## Open

- **WebAssembly exception handling** would make C++ throws raise again. It needs a componentize-py that links libc++ and libunwind from wasi-sdk's `eh` sysroot.
- **The CPython source** is a fork at a tag, with no published digest. It is pinned by its SHA-256 here. Moving to a newer componentize-py means rebuilding step 1 at the commit it embeds.
- **The image's apt packages aren't version-pinned.** They provide only the native compilers and tools; the WebAssembly toolchain (wasi-sdk) is pinned. CI compares two builds made from the same inputs on the same day.

## Licence

Apache-2.0 for this repository. The component carries the licences listed in `NOTICE`.
