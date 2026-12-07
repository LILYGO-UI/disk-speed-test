# LILYGO Disk Speed Test

[English](README.md) | **简体中文**

LILYGO Disk Speed Test 是面向 LILYGO UI 的可视化磁盘吞吐量测试应用，基于 C++17、
[LILYGO UI AppKit](https://github.com/LILYGO-UI/cm0-appkit) 和 LVGL 9.5 构建。
应用通过四种可独立运行的负载测试顺序和随机读写，并以 MB/s 或 IOPS 显示结果。

项目提供 SDL2 桌面模拟器、CM0 ARM64 Linux 构建和 K230 RISC-V Debian 构建。

## 预览

<p>
  <img src="assets/previews/preview1.png" alt="横屏磁盘测速结果" width="480">
  <img src="assets/previews/portrait.png" alt="竖屏磁盘测速结果" width="220">
  <img src="assets/previews/compact.png" alt="480 x 320 小屏磁盘测速结果" width="320">
</p>

## 功能

- **四种负载：** 测试 1 MiB 顺序读写、128 KiB 顺序读写、16 个提交线程的
  4 KiB 随机读写，以及单提交线程的 4 KiB 随机读写。
- **读写结果：** 每种负载分别执行一次读和写，已完成的结果保留在表格中。
- **可选测试文件：** 支持 16、64 和 256 MiB，默认使用 64 MiB。
- **目标目录选择：** 从平台发现的用户主目录、临时目录和可写挂载卷中选择目标。
  启动前设置 `LILYGO_DISK_TEST_DIR` 可以加入指定的绝对路径。
- **MB/s 和 IOPS：** 在表格中切换十进制 MB/s 与每秒操作数，实时表盘始终显示 MB/s。
- **停止和单项重测：** 测试过程中可以停止并保留已完成的行，也可以只重测某一行，
  其他结果不会改变。
- **缓存模式提示：** 显示本次测试使用了直接 I/O、请求绕过缓存，还是缓冲 I/O。
- **响应式布局：** 使用同一套 LVGL 页面支持竖屏、横屏和 `480 x 320` 小屏布局。
- **后台执行：** 文件准备和测速过程运行在工作线程中，界面保持响应。

## 测量一次磁盘速度

1. 在 **Target folder** 中选择卷。列表包含用户主目录、临时目录和可写挂载点，并会在应用
   运行期间自动刷新。插入并挂载 U 盘后，无需重启应用即可选择 U 盘目录。要使用其他目录，
   在启动应用前将 `LILYGO_DISK_TEST_DIR` 设置为绝对路径。
2. 在 **File size** 中选择测试文件大小。16 MiB 适合快速检查，更大的文件可以减少小容量
   缓存对较长测试的影响。
3. 点击 **Run all** 运行四种负载。点击某一行可以只重测该项。测试运行时点击 **Stop**
   停止。切换目标目录或文件大小会清空当前表格。
4. 使用结果表格上方的单位控件在 MB/s 和 IOPS 之间切换，两个实时表盘继续显示 MB/s。

### 已经能在 `lsusb` 看到 U 盘，怎样选择？

在 CM0 或 K230 上打开 **Target folder**。如果系统已经挂载可写卷，选择带 `USB` 和实际目录的项目。
如果卷显示 `not mounted`，选中它并点 **Mount USB**。系统要求授权时，在板上的 **Authorize USB mount** 窗口按提示选择账号，输入该账号的密码并点 **Continue**。点 **Cancel** 可以取消本次请求。挂载成功后同一项目会显示目录，再点 **Run all** 开始测速。

若状态显示 **Mounted at … Your account needs write access to this folder**，说明挂载已完成。请选用该账号在 U 盘上有写权限的目录。启动前可用 `LILYGO_DISK_TEST_DIR` 指定这个目录。
如果设备显示 `No media in reader`，检查读卡器中的卡。如果显示 `No mountable filesystem detected`，先用下面的只读命令查看介质、分区、文件系统和挂载点。卷必须有系统可识别的文件系统，并且当前用户有写入权限。

```sh
lsblk -o NAME,TRAN,SIZE,FSTYPE,RO,MOUNTPOINTS
```

## 测试负载

| 负载 | 块大小 | 队列深度 | 线程数 | 访问方式 |
| --- | ---: | ---: | ---: | --- |
| `SEQ1M Q8T1` | 1 MiB | 8 | 1 | 顺序 |
| `SEQ128K Q32T1` | 128 KiB | 32 | 1 | 顺序 |
| `RND4K Q32T16` | 4 KiB | 32 | 16 | 随机 |
| `RND4K Q1T1` | 4 KiB | 1 | 1 | 随机 |

`Q` 表示每个提交线程最多允许的在途请求数，`T` 表示提交 I/O 的线程数。设备实际并发
还取决于内核、文件系统和存储介质。

这些负载参数参考常见的 NVMe 基准配置。应用使用固定大小的单遍测试。比较不同设备时，
应保持文件大小、负载和缓存模式一致。

## 测量方式

- 每次测试前检查可用空间，并额外预留 8 MiB。
- 在选定目录中新建私有临时文件，创建后立即移除目录项，再使用打开的文件描述符完成测试。
  关闭文件描述符后文件会释放。目标目录中的已有文件不会被读取或修改。
- 读测试前先填满并同步整个文件。文件准备时间不计入读写速率，写速率包含该遍结束时的
  `fsync`。
- 顺序负载按递增地址访问全部对齐块。随机负载将全部对齐块各访问一次，并为读写使用不同的
  确定性打乱顺序。
- 队列深度为 1 时使用定位阻塞 I/O。Linux 的深队列使用原生 AIO，macOS 使用 POSIX AIO。
  Linux 在支持时请求 `O_DIRECT`，macOS 在可用时请求 `F_NOCACHE`。平台无法启用请求的模式时，
  测试回退到缓冲 I/O。
- MB/s 使用十进制兆字节，1 MB 等于 1,000,000 字节。IOPS 根据测得的 MB/s 和负载块大小换算。

## 开发环境

项目标识、版本、软件包元数据和构建目标映射由 [`lpm.toml`](lpm.toml) 提供。
[`CMakePresets.json`](CMakePresets.json) 定义了 `host-simulator`、`cm0-cross`、
`k230-cross` 和 `k230-debian` 配置。项目命令均在本仓库根目录执行。

### 依赖

桌面模拟器需要以下工具和库：

- CMake 3.21 或更高版本，包含 CTest 和 CPack
- Python 3.11 或更高版本
- Git 和支持 C++17 的编译器
- `make`、`pkg-config`、SDL2 和 FreeType
- 支持项目元数据命令的 LPM

锁定的 `third_party/cm0-appkit` 子模块提供 AppKit 源码和 LVGL 源码，模拟器不需要单独安装
AppKit。在已有检出目录中执行以下命令初始化子模块：

```sh
git submodule update --init --recursive
```

Debian 12 或 Ubuntu 24.04 及更高版本可以安装主机依赖：

```sh
sudo apt update
sudo apt install build-essential cmake git pkg-config patch libsdl2-dev \
  libfreetype6-dev python3 python3-venv python3-pip
```

macOS 先安装 Xcode Command Line Tools，再通过 Homebrew 安装依赖：

```sh
xcode-select --install
brew install git cmake pkg-config patch sdl2 freetype python
```

没有可用的 LPM 时，可以在项目虚拟环境中安装：

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install "git+https://github.com/LILYGO-UI/lpm.git"
lpm --version
```

每次打开新终端后，先执行 `. .venv/bin/activate`。CMake 会同时搜索 `.venv/bin` 和 `PATH`。
如需指定其他 LPM，可在配置时传入 `-DLPM_EXECUTABLE=/absolute/path/to/lpm`。
构建前检查主机环境：

```sh
cmake --version
python --version
pkg-config --modversion sdl2 freetype2
lpm metadata --format cmake
```

## 构建和测试

完成环境配置后，在项目根目录使用 LPM。

### 桌面模拟器

```sh
lpm start --foreground
```

如需复用已有构建产物，执行：

```sh
lpm start --no-build --foreground
```

模拟器使用 `host-simulator` 预设，构建产物位于 `build/host-simulator`。
如需测试指定挂载目录，可以执行：

```sh
LILYGO_DISK_TEST_DIR=/path/to/mount lpm start --no-build --foreground
```

### 测试

配置、构建并运行主机测试套件：

```sh
lpm test
```

| 测试 | 覆盖内容 |
| --- | --- |
| `disk-speed-test-core` | 负载顺序、队列写入、完整文件覆盖、清理、停止、错误和已完成速率 |
| `disk-speed-test-storage` | USB 读卡器、分区、整盘文件系统和只读或失效的挂载点 |
| `disk-speed-test-view-model` | 选择、单位换算、进度更新、停止行为和单项重测 |
| `disk-speed-test-render-portrait` | `568 x 1232` 竖屏渲染和交互 |
| `disk-speed-test-render-landscape` | `1232 x 568` 横屏渲染和交互 |
| `disk-speed-test-render-compact` | `480 x 320` 小屏渲染和交互 |

渲染测试会在 `build/host-simulator` 下生成 `disk-speed-test-portrait.ppm`、
`disk-speed-test-landscape.ppm` 和 `disk-speed-test-compact.ppm`。修改 UI 后应检查三张图，
因为测试断言不能覆盖所有视觉布局细节。布局、字体和交互检查要求见
[UI 开发规范](docs/01-user-interface.md)。

对应的 CMake 命令如下：

```sh
cmake --preset host-simulator
cmake --build --preset host-simulator --parallel
ctest --preset host-simulator
```

## CM0 ARM64 软件包

CM0 预设面向 AArch64 架构的 Raspberry Pi OS，使用 Release 构建，禁用主机测试，并将应用安装到
`/usr`。开发机需要安装 AArch64 Linux 交叉编译器，工具链要求以下命令可用：

```sh
aarch64-linux-gnu-gcc --version
aarch64-linux-gnu-g++ --version
```

Debian 或 Ubuntu 可以安装：

```sh
sudo apt install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu dpkg-dev
```

Apple Silicon macOS 可以安装：

```sh
brew install aarch64-unknown-linux-gnu dpkg
```

构建 ARM64 Debian 软件包：

```sh
lpm pack --arch arm64
```

首次执行打包命令或 `cmake --preset cm0-cross` 时，工具链会下载 CM0 BSP `0.1.0`，校验锁定的
SHA-256，并将 sysroot 解压到 `.cache/cm0-bsp/0.1.0/sysroot`。之后的配置会复用该缓存。
如需修改缓存位置，可在配置时传入 `-DCM0_BSP_CACHE_DIR=/absolute/path/to/cache`。

发布版 BSP `0.1.0` 的 dpkg 数据库只有 `var/lib/dpkg/status`。首次为 ARM64 打包时，
CPack 从 Debian 和 Raspberry Pi 下载与 BSP 匹配的运行库包并校验 SHA-256，AppKit 根据
包内的文件清单和 ABI 元数据计算 `Depends` 中的最低库版本。后续打包复用
`build/cm0-cross/cm0-deb-cache/`。使用自带完整 dpkg 元数据的 SDK 时，直接读取其包数据库。

CPack 将 `lilygo-ui-disk-speed-test` 软件包写入 `dist/`。安装时会替换使用旧拼写的包。
软件包包含可执行文件、Launcher manifest 和图标、desktop 条目、AppStream 元数据及共享字体许可文件。目标系统需要提供软件包
声明的依赖，包括 `lilygo-ui-appkit-dev >= 0.1.0`。

底层命令如下：

```sh
cmake --preset cm0-cross
cmake --build --preset cm0-cross --parallel
cpack --config build/cm0-cross/CPackConfig.cmake -B dist
```

## K230 Debian 软件包

`k230-debian` 预设面向 T-Display-K230 Debian riscv64 环境。Linux 主机安装
`gcc-riscv64-linux-gnu` 和 `g++-riscv64-linux-gnu`。macOS 主机安装 LLVM、LLD 和 dpkg：

```sh
brew install llvm lld dpkg
```

构建 riscv64 Debian 软件包：

```sh
lpm pack --arch riscv64
```

首次配置 `k230-debian` 时，预设会从 `LILYGO-UI/canaan-gen` Release 下载固定版本的 Debian BSP，
校验 SHA-256，并将压缩包和解压后的 `sysroot/` 保存在
`.cache/k230-bsp/20261116T104343Z/`。后续构建会复用缓存，即使重新生成 `build/` 也可以继续使用。
生成的软件包位于 `dist/`。

执行一次以下命令后，后续可以直接使用 `lpm pack`：

```sh
lpm set-target k230
lpm pack
```

如需使用自定义 Debian sysroot，在首次配置前设置 `LILYGO_UI_DEBIAN_SYSROOT`，或向 CMake 传入
`-DLILYGO_UI_DEBIAN_SYSROOT=/absolute/path/to/sysroot`。固定版本的
`third_party/cm0-appkit` 提供应用 SDK。使用 `-DLilyGoUI_DIR=/path/to/appkit` 可以选择其他兼容的源码 SDK。

## 真机验收

HIL 使用 `apt-get --no-remove` 安装软件包。如果板上仍装有旧拼写的包，需由管理员先完成一次包名迁移，再用新名称运行验收。

在 LILYGO UI 工作区根目录提交当前源码，运行已登记的 CM0 和 K230 双板验收流程：

```sh
./agent-hil/hilctl accept LILYGO-UI/disk-speed-test \
  --source ./disk-speed-test
```

验收流程会分别构建两个板卡版本，并运行 16 MiB 四项测速、单项重测、结果单位切换和英文 LVGL
控件检查。回执会记录板上进程摘要和测得的 MB/s 数值。

## 文档

| 指南 | 内容 |
| --- | --- |
| [工程总览](docs/00-overview.md) | 模块边界、工作线程、文件生命周期和构建流程 |
| [UI 开发规范](docs/01-user-interface.md) | 响应式布局、字体、所有权和 UI 验证要求 |

## 许可证

应用使用 MIT 许可证发布。界面使用 LILYGO UI AppKit 和 [LVGL](https://lvgl.io/)。
