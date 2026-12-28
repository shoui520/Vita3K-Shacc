# Vita3K-Shacc

## Automated setup on macOS and Linux

Download the matching **Build Shacc** artifact from GitHub Actions
(`vita3k-shacc-macOS-ARM64` for Apple Silicon,
`vita3k-shacc-macOS-X64` for Intel Macs, or `vita3k-shacc-Linux-X64`
for Ubuntu 24.04 x86-64). Unzip the artifact and extract the tarball to
preserve executable permissions. From the extracted directory, run

```sh
python3 setup-shacc.py --root "$PWD/shacc-root" --libshacccg /path/to/libshacccg.suprx
./vita3k-shacc --config "$PWD/shacc-root/shacc.conf" -profile sce_vp_psp2 -o mesh.gxp mesh.cg
```

Supply your own compiler module. The bundle includes the matching service
VPK. Keep the extracted bundle in place because setup records its absolute
path. Use a dedicated root per concurrent job.

Setup requires Python 3 and curl. It downloads three Vita 3.74 PUPs from
Sony over HTTP, verifies their sizes and pinned SHA-256 hashes, and runs
the installer without reading stdin. It exits nonzero on failure.
Only verified downloads are reused. Set `--cache DIR` to override
`~/.cache/vita3k-shacc/pups` or add `--offline` to require a populated cache.
Rerunning setup reinstalls from the cache. For a source build, pass
`--host PATH --service-vpk PATH` to `tools/shacc-host/setup-shacc.py`.

### GitHub Actions example

Store a verified bundle tarball in your project's tool cache or checkout.
Provision the compiler module privately on the runner. This example assumes
the tarball is in `tools/` and the module is in the runner's temporary
directory. Use a trusted job for private inputs. Cache only the PUP directory
where redistribution terms permit.

```yaml
- uses: actions/checkout@v4
- uses: actions/cache@v4
  with:
    path: ~/.cache/vita3k-shacc/pups
    key: shacc-pups-3.74-v1
- name: Install Shacc and compile
  shell: bash
  run: |
    bundle="$RUNNER_TEMP/shacc"
    root="$RUNNER_TEMP/vita-root"
    mkdir -p "$bundle" build
    tar -xzf "tools/vita3k-shacc-$RUNNER_OS-$RUNNER_ARCH.tar.gz" -C "$bundle"
    python3 "$bundle/setup-shacc.py" --root "$root" --libshacccg "$RUNNER_TEMP/libshacccg.suprx"
    "$bundle/vita3k-shacc" --config "$root/shacc.conf" -profile sce_vp_psp2 -o build/mesh.gxp shaders/mesh_v.cg
```

## Manual setup

Have these files ready:

- A pre-installation PUP.
- A firmware PUP.
- A font PUP.
- `libshacccg.suprx`.
- `vita3k-shacc-service.vpk`.

Choose an empty directory for Vita3K-Shacc's isolated Vita filesystem, then
run:

```text
vita3k-shacc --config /absolute/path/shacc.conf --setup
```

Setup asks for the isolated directory and the five files listed above. It
installs the PUPs, compiler module, and service, then creates `shacc.conf` at
the path passed to `--config`. You do not need to create or edit the config
file yourself.

The generated config file contains:

```text
schema=1
root=/absolute/path/to/isolated-vita-root
service-vpk=/absolute/path/to/vita3k-shacc-service.vpk
```

Pass the same config path to every later compiler invocation.

For non-interactive setup, supply every path on the command line:

```text
vita3k-shacc --config /absolute/path/shacc.conf --setup \
  --root /absolute/path/isolated-vita-root \
  --pre-pup /absolute/path/pre.PUP \
  --firmware-pup /absolute/path/firmware.PUP \
  --font-pup /absolute/path/font.PUP \
  --libshacccg /absolute/path/libshacccg.suprx \
  --service-vpk /absolute/path/vita3k-shacc-service.vpk
```

## Usage

```text
Usage: vita3k-shacc --config <file> [options] -profile <name> input.cg
```

Basic flags:

```text
  -h, --help                 Print usage information.
  --config <file>            Use the config created by --setup.
  -profile <profile>         Select the target profile.
  -o <filename>              Set the output GXP filename.
  -entry <function>          Select the entry function. Default: main
```

Compiler flags:

```text
  -O<level>                  Optimization level, 0 through 3. Default: 1
  -W<level>                  Warning level, 0 through 4. Default: 1
  -fastmath                  Enable fast-math optimizations.
  -fastprecision             Enable optimizations that may reduce precision.
  -fastint                   Enable faster float-to-integer conversion.
  --pedantic                 Warn when language extensions are used.
  --performance-warnings     Warn about potential performance hazards.
  --no-extensions            Disable language extensions.
  --timeout <seconds>        Stop a compiler invocation after a time limit.
  --trace-imports            Print guest import diagnostics.
```

Supported profiles:

```text
  sce_vp_psp2                PlayStation Vita vertex program
  sce_fp_psp2                PlayStation Vita fragment program
```

If `-o` is omitted, the input filename is given a `.gxp` extension. One
self-contained Cg source file is accepted per invocation. `#include` files are
not currently supported.

Compile a vertex program:

```text
vita3k-shacc --config ./shacc.conf \
  -profile sce_vp_psp2 -entry main -O3 -W1 \
  -o ./build/mesh_v.gxp ./shaders/mesh_v.cg
```

Compile a fragment program:

```text
vita3k-shacc --config ./shacc.conf \
  -profile sce_fp_psp2 -entry main -O3 -W1 \
  -o ./build/mesh_f.gxp ./shaders/mesh_f.cg
```

Compile a performance-oriented vertex program:

```text
vita3k-shacc --config ./shacc.conf \
  -profile sce_vp_psp2 -entry main -O3 -W2 \
  -fastmath -fastprecision -fastint \
  -o ./build/particles_v.gxp ./shaders/particles_v.cg
```
