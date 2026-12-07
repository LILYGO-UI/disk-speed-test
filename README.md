# LILYGO Disk Speed Test

**English** | [简体中文](README.zh-CN.md)

LILYGO Disk Speed Test is a visual disk throughput benchmark for LILYGO UI.
It is built with C++17, [LILYGO UI AppKit](https://github.com/LILYGO-UI/cm0-appkit)
and LVGL 9.5. The app measures sequential and random reads and writes with four
independently runnable workloads, then displays the results in MB/s or IOPS.

The project provides an SDL2 desktop simulator, a CM0 ARM64 Linux build, and a
K230 RISC-V Debian build.

## Preview

<p>
  <img src="assets/previews/preview1.png" alt="Disk speed results in landscape" width="480">
  <img src="assets/previews/portrait.png" alt="Disk speed results in portrait" width="220">
  <img src="assets/previews/compact.png" alt="Disk speed results on a compact display" width="320">
</p>

## Features

- **Four workloads:** measure sequential 1 MiB, sequential 128 KiB, random 4 KiB
  with 16 issuing threads, and random 4 KiB with one issuing thread.
- **Read and write results:** each workload runs a read pass and a write pass,
  with completed values preserved in the results table.
- **Selectable test size:** test files are 16, 64, or 256 MiB. The default is
  64 MiB.
- **Target folder selection:** choose from the home directory, temporary
  directory, and writable mounted volumes discovered by the platform. Set
  `LILYGO_DISK_TEST_DIR` before launch to add a specific absolute path.
- **MB/s and IOPS:** switch the result table between decimal megabytes per
  second and operations per second. The live dials always use MB/s.
- **Stop and rerun:** stop an active run while keeping finished rows, or select
  one row to rerun that workload without changing the other results.
- **Cache mode reporting:** show whether the test opened the file with direct I/O,
  requested cache bypass, or used buffered I/O.
- **Responsive layouts:** support portrait, landscape, and compact `480 x 320`
  layouts through the same LVGL view.
- **Background execution:** perform file preparation and benchmark passes on a
  worker thread so the interface remains responsive.

## Run a benchmark

1. Select a volume in **Target folder**. The list includes the home directory,
   temporary directory, and writable mount points. It refreshes while the app
   is open, so a newly mounted USB drive becomes available without restarting.
   To use another directory, set `LILYGO_DISK_TEST_DIR` to its absolute path
   before launching the app.
2. Select **File size**. The 16 MiB option is useful for quick checks, while
   larger files reduce the effect of small caches on longer runs.
3. Select **Run all** to execute all four workloads. Select an individual result
   row to rerun only that workload. Select **Stop** while a run is active. A
   change to the target folder or file size clears the current table.
4. Use the unit control above the results table to switch between MB/s and IOPS.
   The two live dials continue to show MB/s.

### Choosing a USB drive listed by `lsusb`

On CM0 and K230, **Target folder** shows writable USB volumes with their actual mount path.
For a volume marked `not mounted`, select it and tap **Mount USB**. If the system asks for authentication,
follow the **Authorize USB mount** prompt on the board and tap **Continue**. Use **Cancel** to cancel the request.
Once the mounted path appears, tap **Run all**. If the app reports that the folder needs write access,
choose a writable directory on that volume. You can set `LILYGO_DISK_TEST_DIR` to that directory before launch.
If the reader reports no media, check the card. If it reports no mountable filesystem, inspect the device, filesystem,
read-only flag, and mount point with `lsblk -o NAME,TRAN,SIZE,FSTYPE,RO,MOUNTPOINTS`.

## Workloads

| Workload | Block size | Queue depth | Threads | Access pattern |
| --- | ---: | ---: | ---: | --- |
| `SEQ1M Q8T1` | 1 MiB | 8 | 1 | Sequential |
| `SEQ128K Q32T1` | 128 KiB | 32 | 1 | Sequential |
| `RND4K Q32T16` | 4 KiB | 32 | 16 | Random |
| `RND4K Q1T1` | 4 KiB | 1 | 1 | Random |

`Q` is the maximum number of outstanding requests per issuing thread. `T` is
the number of threads that submit I/O. The actual device concurrency also
depends on the kernel, file system, and storage medium.

The workload settings are based on common NVMe benchmark profiles. The app uses
a fixed-size, single-pass test. Keep the file size, workload, and cache mode
consistent when comparing different devices.

## Measurement method

- The app checks free space before each run and reserves an additional 8 MiB.
- It creates a private temporary file in the selected directory, unlinks the
  directory entry immediately, and keeps the open descriptor for the benchmark.
  Closing the descriptor releases the file. Existing files in the target folder
  are not used or modified.
- The file is filled and synchronized before the read pass. Preparation time is
  excluded from the reported read and write rates. The write rate includes the
  final `fsync` for that pass.
- Sequential workloads visit every aligned block in increasing order. Random
  workloads visit every aligned block once in a deterministic shuffled order,
  using a different order for reads and writes.
- Queue depth one uses positioned blocking I/O. Linux uses native AIO for deeper
  queues, while macOS uses POSIX AIO. Linux requests `O_DIRECT` when supported.
  macOS requests `F_NOCACHE` when available. The test falls back to buffered I/O
  when the platform cannot enable the requested mode.
- MB/s uses decimal megabytes, so one MB is 1,000,000 bytes. IOPS is derived
  from the measured MB/s and the workload block size.

## Development environment

Project identity, version, package metadata, and build target mappings come from
[`lpm.toml`](lpm.toml). [`CMakePresets.json`](CMakePresets.json) defines the
`host-simulator`, `cm0-cross`, `k230-cross`, and `k230-debian` configurations.
Run project commands from this repository root.

### Dependencies

The host simulator needs the following tools and libraries.

- CMake 3.21 or later with CTest and CPack
- Python 3.11 or later
- Git and a C++17 compiler
- `make`, `pkg-config`, SDL2, and FreeType
- LPM with the project metadata commands enabled

The pinned `third_party/cm0-appkit` submodule supplies the AppKit source and
LVGL sources. A separate AppKit installation is not needed for the simulator.
Initialize it once in an existing checkout:

```sh
git submodule update --init --recursive
```

On Debian 12 or Ubuntu 24.04 and later, install the host dependencies with:

```sh
sudo apt update
sudo apt install build-essential cmake git pkg-config patch libsdl2-dev \
  libfreetype6-dev python3 python3-venv python3-pip
```

On macOS, install the Xcode Command Line Tools and use Homebrew:

```sh
xcode-select --install
brew install git cmake pkg-config patch sdl2 freetype python
```

Install LPM in a project-local Python environment when it is not already
available:

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install "git+https://github.com/LILYGO-UI/lpm.git"
lpm --version
```

Reactivate the environment with `. .venv/bin/activate` in each new terminal.
CMake searches `.venv/bin` as well as `PATH`. Set
`-DLPM_EXECUTABLE=/absolute/path/to/lpm` when selecting a different LPM binary.
Check the host environment before building:

```sh
cmake --version
python --version
pkg-config --modversion sdl2 freetype2
lpm metadata --format cmake
```

## Build and test

Use LPM from the repository root after completing the environment setup.

### Desktop simulator

```sh
lpm start --foreground
```

To reuse an existing build, run:

```sh
lpm start --no-build --foreground
```

The simulator uses the `host-simulator` preset and writes its build products to
`build/host-simulator`. To test a specific mounted directory, launch it with:

```sh
LILYGO_DISK_TEST_DIR=/path/to/mount lpm start --no-build --foreground
```

### Tests

Configure, build, and run the host test suite with:

```sh
lpm test
```

| Test | Coverage |
| --- | --- |
| `disk-speed-test-core` | Workload order, queued writes, full-file coverage, cleanup, stopping, errors, and completed rates |
| `disk-speed-test-storage` | USB readers, partitions, whole-disk filesystems, and unavailable or read-only mounts |
| `disk-speed-test-view-model` | Selection, unit conversion, progress updates, stop behavior, and single-workload reruns |
| `disk-speed-test-render-portrait` | Rendering and interactions at `568 x 1232` |
| `disk-speed-test-render-landscape` | Rendering and interactions at `1232 x 568` |
| `disk-speed-test-render-compact` | Rendering and interactions at `480 x 320` |

Render tests write `disk-speed-test-portrait.ppm`,
`disk-speed-test-landscape.ppm`, and `disk-speed-test-compact.ppm` under
`build/host-simulator`. Inspect all three images after UI changes because test
assertions do not verify every visual layout detail. Follow the
[UI development guidelines](docs/01-user-interface.md) for layout, typography,
and interaction checks.

The equivalent CMake commands are:

```sh
cmake --preset host-simulator
cmake --build --preset host-simulator --parallel
ctest --preset host-simulator
```

## CM0 ARM64 package

The CM0 preset targets Raspberry Pi OS on AArch64, uses a Release build,
disables host tests, and installs the application under `/usr`. Install an
AArch64 Linux cross compiler on the development host. The toolchain expects:

```sh
aarch64-linux-gnu-gcc --version
aarch64-linux-gnu-g++ --version
```

On Debian or Ubuntu, install it with:

```sh
sudo apt install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu dpkg-dev
```

On Apple Silicon macOS, install the cross compiler with:

```sh
brew install aarch64-unknown-linux-gnu dpkg
```

Build the ARM64 Debian package with:

```sh
lpm pack --arch arm64
```

The first pack or `cmake --preset cm0-cross` downloads CM0 BSP `0.1.0`, verifies
its pinned SHA-256 checksum, and extracts the sysroot to
`.cache/cm0-bsp/0.1.0/sysroot`. Later configurations reuse this cache. To use a
different cache directory, pass
`-DCM0_BSP_CACHE_DIR=/absolute/path/to/cache` during configuration.

The released BSP `0.1.0` contains only `var/lib/dpkg/status`. On the first
ARM64 pack, CPack downloads matching runtime packages from Debian and Raspberry
Pi and verifies their SHA-256 hashes. AppKit uses their file lists and ABI
metadata to compute the minimum library versions in `Depends`. Later packs
reuse `build/cm0-cross/cm0-deb-cache/`. SDKs with complete dpkg metadata use
their own package database directly.

CPack writes the `lilygo-ui-disk-speed-test` ARM64 package to `dist/`. It replaces
the package with the old spelling and installs the executable, Launcher manifest
and icon, desktop entry, AppStream metadata, and shared-font license
notices. The target system must provide the dependencies declared by the
package, including `lilygo-ui-appkit-dev >= 0.1.0`.

The lower-level commands are:

```sh
cmake --preset cm0-cross
cmake --build --preset cm0-cross --parallel
cpack --config build/cm0-cross/CPackConfig.cmake -B dist
```

## K230 Debian package

The `k230-debian` preset targets the T-Display-K230 Debian riscv64 environment.
On Linux, install `gcc-riscv64-linux-gnu` and `g++-riscv64-linux-gnu`. On macOS,
install LLVM, LLD, and dpkg:

```sh
brew install llvm lld dpkg
```

Build the riscv64 Debian package with:

```sh
lpm pack --arch riscv64
```

The first `k230-debian` configuration downloads the pinned Debian BSP from the
`LILYGO-UI/canaan-gen` release, verifies its SHA-256 checksum, and stores the
archive and extracted `sysroot/` under
`.cache/k230-bsp/20261116T104343Z/`. Later builds reuse the cache, including
when `build/` is recreated. Packages appear in `dist/`.

Run this once to make K230 the default packaging target for later `lpm pack`
commands:

```sh
lpm set-target k230
lpm pack
```

To use a custom Debian sysroot, set `LILYGO_UI_DEBIAN_SYSROOT` before the first
configure or pass
`-DLILYGO_UI_DEBIAN_SYSROOT=/absolute/path/to/sysroot` to CMake. The pinned
`third_party/cm0-appkit` supplies the application SDK. Use
`-DLilyGoUI_DIR=/path/to/appkit` to select another compatible source SDK.

## Device acceptance

HIL installs packages with `apt-get --no-remove`. If a board still has the
package with the old spelling, an administrator must migrate it once before
running acceptance under the new name.

From the LILYGO UI workspace root, submit the current source for the registered
CM0 and K230 acceptance flow:

```sh
./agent-hil/hilctl accept LILYGO-UI/disk-speed-test \
  --source ./disk-speed-test
```

The acceptance flow builds the application for both boards and exercises the
16 MiB four-workload benchmark, single-workload reruns, result-unit switching,
and the English LVGL controls. The receipt records the board-side process
summary and measured MB/s values.

## Documentation

| Guide | Contents |
| --- | --- |
| [Architecture overview](docs/00-overview.md) | Module boundaries, worker-thread behavior, file lifecycle, and build workflow |
| [UI development guidelines](docs/01-user-interface.md) | Responsive layout, typography, ownership, and UI validation requirements |

## License

The application is released under the MIT license. The interface uses LILYGO UI
AppKit and [LVGL](https://lvgl.io/).
