# Pins

The build's inputs, each with its source and SHA-256. `PINS.sha256` is the same list for `sha256sum -c`, and `SOURCES` gives the download address `tools/fetch.sh` uses.

Downloads run on the host; every build step after the image runs with no network.

| file | sha256 | source | digest check | used for |
|---|---|---|---|---|
| wasi-sdk-33.0-x86_64-linux.tar.gz | `0ba8b5bfaeb2adf3f29bab5841d76cf5318ab8e1642ea195f88baba1abd47bce` | https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-33/wasi-sdk-33.0-x86_64-linux.tar.gz | equal to the digest published with the release | the C/C++ toolchain and sysroot |
| cpython-v3.14.0-wasi-sdk-30.tar.gz | `2e1112705277f63fa2e5fb5978016b68cd59488aec0186eba23356ad42c90459` | https://github.com/dicej/cpython/tarball/v3.14.0-wasi-sdk-30 | no published digest; the tarball's base directory `dicej-cpython-0e13686` is the commit componentize-py 0.25.1 embeds | CPython for headers, sysconfig and libpython3.14.so |
| componentize_py-0.25.1-cp39-abi3-manylinux_2_28_x86_64.whl | `8623cd8cab8453cb0cd8bf03f3c7103420d06f2f3d360186a280a70a1ca5e89f` | https://files.pythonhosted.org/packages/ed/c6/ad1431751ff1969a132323f6e2797ec38ccdf9d0a53aabb45d79221092a4/componentize_py-0.25.1-cp39-abi3-manylinux_2_28_x86_64.whl | equal to PyPI's digest | builds the component (step 4) |
| cython-3.3.2-py3-none-any.whl | `93ebae3f7d1cd0ce5e49cdc8df2e83c54596fe2f1971767738efb78f43e4032b` | https://files.pythonhosted.org/packages/27/c1/b51acd1bb1f807c6a8b7ac3b2f1cd9b65bdea8a54daa4423e4bd4060c66d/cython-3.3.2-py3-none-any.whl | equal to PyPI's digest | build tool (venv of step 2) |
| meson-1.12.1-py3-none-any.whl | `930bc7542cbd9f57009e182fd014eba48cf1a0180a7b9006d2d32d8f168d8b02` | https://files.pythonhosted.org/packages/57/99/36cd25f9598eef70db97577440a70a360af505f6f01c2338a18d1556079c/meson-1.12.1-py3-none-any.whl | equal to PyPI's digest | build tool (venv of step 2) |
| meson_python-0.22.1-py3-none-any.whl | `258fde948cf45aab5df23fcc9e17a9050ee73d4e1002fe6cf86519f61c414778` | https://files.pythonhosted.org/packages/96/62/0c1cf20fe158b0e623e78acbf5fb6de5f1410a408f65f727e4090497627b/meson_python-0.22.1-py3-none-any.whl | equal to PyPI's digest | build tool (venv of step 2) |
| ninja-1.13.2-py3-none-manylinux2014_x86_64.manylinux_2_17_x86_64.whl | `65a24341b5ac09fcadcc37082660be40a94174e51a937fabf6e2cae26225fa2c` | https://files.pythonhosted.org/packages/6e/53/ebfed7b689c338dd8ebeec9c0730c8d56821292f14e2536e5f3ef1a05744/ninja-1.13.2-py3-none-manylinux2014_x86_64.manylinux_2_17_x86_64.whl | equal to PyPI's digest | build tool (venv of step 2) |
| numpy-2.4.6.tar.gz | `f3a3570c4a2a16746ac2c31a7c7c7b0c186b95ce902e33db6f28094ed7387dda` | https://files.pythonhosted.org/packages/d0/ad/fed0499ce6a338d2a03ebae59cd15093910c8875328855781952abf6c2fe/numpy-2.4.6.tar.gz | equal to PyPI's digest | numpy source |
| packaging-26.4-py3-none-any.whl | `81383611a09c1bc0b08b76e0fd5829d7c6824c65b27a6aee339da133f4233ea2` | https://files.pythonhosted.org/packages/ba/7b/5504f91c9c2733f693d7759e50ede5d27119d4da7e5836c46d3b5ff81d56/packaging-26.4-py3-none-any.whl | equal to PyPI's digest | build tool (venv of step 2) |
| pandas-3.0.2.tar.gz | `f4753e73e34c8d83221ba58f232433fca2748be8b18dbca02d242ed153945043` | https://files.pythonhosted.org/packages/da/99/b342345300f13440fe9fe385c3c481e2d9a595ee3bab4d3219247ac94e9a/pandas-3.0.2.tar.gz | equal to PyPI's digest | pandas source |
| pyproject_metadata-0.12.1-py3-none-any.whl | `f7162d580a96386a8eb096da06215f981f547d1490f03055ef99e323bc2da427` | https://files.pythonhosted.org/packages/b9/8e/d883718e872abc214ba053f60f7e6edc2abd5ffbd1544beb01a9c92ddd3c/pyproject_metadata-0.12.1-py3-none-any.whl | equal to PyPI's digest | build tool (venv of step 2) |
| python_dateutil-2.9.0.post0-py2.py3-none-any.whl | `a8b2bc7bffae282281c8140a97d3aa9c14da0b136dfe83f850eea9a5f7470427` | https://files.pythonhosted.org/packages/ec/57/56b9bcc3c9c6a792fcbaf139543cee77261f3651ca9da0c93f5c1221264b/python_dateutil-2.9.0.post0-py2.py3-none-any.whl | equal to PyPI's digest | pandas runtime dependency, in the site |
| six-1.17.0-py2.py3-none-any.whl | `4721f391ed90541fddacab5acf947aa0d3dc7d27b2e1e8eda2be8970586c3274` | https://files.pythonhosted.org/packages/b7/ce/149a00dd41f10bc29e5921b496af8b574d8413afcd5e30dfa0ed46c2cc5e/six-1.17.0-py2.py3-none-any.whl | equal to PyPI's digest | dateutil's dependency, in the site |
| tzdata-2025.2-py2.py3-none-any.whl | `1a403fada01ff9221ca8044d701868fa132215d84beb92242d9acd2147f667a8` | https://files.pythonhosted.org/packages/5c/23/c7abc0ca0a1526a0774eca151daeb8de62ec457e77262b66b359c3c7679e/tzdata-2025.2-py2.py3-none-any.whl | equal to PyPI's digest | time zones for pandas, in the site |
| versioneer-0.29-py3-none-any.whl | `0f1a137bb5d6811e96a79bb0486798aeae9b9c6efc24b389659cebb0ee396cb9` | https://files.pythonhosted.org/packages/b0/79/f0f1ca286b78f6f33c521a36b5cbd5bd697c0d66217d8856f443aeb9dd77/versioneer-0.29-py3-none-any.whl | equal to PyPI's digest | pandas' configure step imports it |

**Images:**
- `debian:trixie-slim@sha256:62bd423aeee912639ca8ee681c2b762cb3e25137e0a92b20be455898a9f034ad`, the base of `img/Dockerfile`. The apt packages aren't version-pinned, so a later image build can differ in package versions; it was built 2026-11-30.
- `python:3.13-slim@sha256:e48f59cdba69a3cbd9ed2cf0f348d90d45a8d350d98134cf1070bc106ee9ed90` runs componentize-py (step 4).

**To run a component** (not part of the build): wasmtime 50.0.1.
- `wasmtime-v50.0.1-x86_64-linux.tar.xz`, sha256 `685466455dd42a14774a86c36c8f2e45cbb9bd6d92a850139315df60a75498a5`;
- `wasmtime-v50.0.1-aarch64-linux.tar.xz`, sha256 `d737e077416d78fbfb0a008229ec27d6a0fd5a4924874b8c38b293c850cf4094`;
- both from https://github.com/bytecodealliance/wasmtime/releases/tag/v50.0.1.
