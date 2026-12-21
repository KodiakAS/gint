# 验证环境

按[贡献指南](../CONTRIBUTING.md#按风险选择验证)确定要运行的检查。
编译器和平台的支持范围见[支持策略](SUPPORT.md)。

## 目录约定

用 `runs/<scope>/` 隔离各任务的产物。依赖源码、构建及安装放在 `deps/`，
编译器环境文件放在 `env/`。不同系统、架构或编译器各用独立构建目录，避免复用 CMake 缓存。

## 本地构建与测试

主测试需要 CMake、Python 3.5+ 和[兼容 C++11 的依赖](#c11-单元测试依赖)。
以下示例使用 Bash 和单配置生成器。在仓库根目录选择编译器并设置本次构建的目录。

```sh
export CXX=clang++
build_root="runs/local/$(uname -s)-$(uname -m)-clang"
export TEST_BUILD_DIR="$build_root/test"
export INTERNAL_HEADERS_BUILD_DIR="$build_root/headers"
export BENCH_BUILD_DIR="$build_root/bench"
export TMPDIR="$PWD/$build_root/tmp"
mkdir -p "$TMPDIR"
```

切换编译器或版本时，同时修改 `CXX` 和 `build_root`，重新执行各项 `export`。
CMake 会缓存首次配置的编译器。只改 `CXX` 容易沿用旧工具链。
下文的本地命令沿用同一终端中的变量。

依赖都在默认搜索路径中时，直接运行 `make test`。如需指定依赖路径或开启其他测试，
先在下面的配置命令中追加选项，再运行 `make test`。

```sh
cmake -S . -B "$TEST_BUILD_DIR" -DGINT_BUILD_TESTS=ON -DGINT_BUILD_BENCHMARKS=OFF
```

### 单头生成器

单独检查[生成器](../scripts/generate-amalgamation.py)的输入约束和已提交的分发头。

```sh
python3 -B -m unittest discover -s tests/perf -p 'test_generate_amalgamation.py'
make amalgamate-check
```

`make test` 中的 `generator.compiler_equivalence_0/1` 分别验证两个条件分支。
若只需复查已构建的用例，在测试目录中运行 `ctest -R '^generator\.' --output-on-failure`。

### 数值边界验证

先按[本地构建与测试](#本地构建与测试)设置 `CXX` 和 `build_root`。用独立目录运行 ASan 和 UBSan。
以下命令只构建插桩目标，保留主测试的构建结果。

```sh
cmake -S . -B "$build_root/sanitizers" \
  -DENABLE_SANITIZERS=ON -DGINT_BUILD_TESTS=ON \
  -DGINT_BUILD_TESTS_RELEASE=OFF -DGINT_BUILD_BENCHMARKS=OFF
cmake --build "$build_root/sanitizers" --target gint_sanitized_tests --parallel
(cd "$build_root/sanitizers" && ctest -L '^gint_sanitized$' --output-on-failure)
```

确定性差分测试可独立运行。它使用[参考算法](../tests/differential/oracle.h)核对结果。

```sh
GINT_DIFFERENTIAL_BUILD_DIR="$build_root/differential" scripts/run-differential.sh
```

若改动路径能由 `exercise_input` 的算术、解析或浮点转换分支触达，再用带 libFuzzer
运行库的 Clang 运行模糊测试。下例限时 30 秒，失败样本保存在 `$build_root/fuzz/artifacts/`。

```sh
GINT_FUZZ_BUILD_DIR="$build_root/fuzz" scripts/run-fuzz.sh 30
```

若 macOS 上的 Clang 缺少 libFuzzer，可换用含该运行库的 Clang 或
[CI 使用的 Linux 环境](../.github/workflows/fuzz.yml)。差分测试可以单独运行。

## C++11 单元测试依赖

- **严格标准校验**：Debug 和 Release 主测试会校验实际编译标准；若 GoogleTest 或 `fmt` 的传递依赖将目标提升到高于 C++11，编译会报错。
- **GoogleTest 来源差异**：Ubuntu/Debian 上，bootstrap 默认安装发行版 `libgtest-dev`；常规 CI 的 C++11 测试则用所选编译器构建固定的 GoogleTest 1.12.1；legacy 镜像使用 1.10.0。
- **本地指定版本**：可在[主测试配置](#本地构建与测试)中添加 `-DGTest_DIR=<prefix>/lib/cmake/GTest`，指向已安装的兼容版本。
- **可选 C++17 用例**：启用 `GINT_BUILD_TESTS_CXX17` 后，可用 `ctest -R '^cxx17\.'` 单独运行。
  同一 CI 任务还用 C++14 和固定的 fmt 11.0.0 头文件独立构建并运行 formatter 测试，弃用警告视为错误。
- **除零策略**：所有编译器都运行默认 unchecked 测试。Clang 和 AppleClang 另跑强制 GCC 路径的同组测试，GCC 默认已启用该路径。

## 准备性能测试环境

基准程序使用 C++17、`fmt` 和 Release 构建的 Google Benchmark，三方对比还需要 Boost 头文件。
发行版的 `libbenchmark-dev` 仅用于冒烟测试。只运行主测试时可以跳过本节。

[初始化脚本](../scripts/bootstrap-validation-env.sh)默认在 Ubuntu/Debian 上安装系统软件包。
已有系统依赖时使用 `--skip-packages`。下例在 Linux x86_64 上为可用的 `g++` 和 `clang++`
分别构建固定版本的 Google Benchmark。

```sh
scripts/bootstrap-validation-env.sh --scope linux-x86_64 --skip-packages
```

可多次传入 `--compiler` 指定编译器。切换 benchmark 版本时，需用 `--benchmark-sha256` 提供归档校验值。
按脚本输出的 `source` 命令选择工具链。以下示例假设编译器是 `/usr/bin/g++`。

```sh
source runs/linux-x86_64/env/usr_bin_gxx.env
build_root="runs/${GINT_VALIDATION_SCOPE}/${GINT_COMPILER_ID}"
export BENCH_BUILD_DIR="$build_root/bench"
```

环境文件设置 `CXX`、`CMAKE_CXX_COMPILER`，并将对应的 Google Benchmark 安装路径加入
`CMAKE_PREFIX_PATH`。接下来可[列出和运行用例](BENCHMARKS.md#发现与运行目标)。
若也要运行主测试，用新的 `build_root` 重新设置测试和临时目录。

## consumer 子构建的配置边界

下游项目和安装包测试独立配置 C++11 构建，使用隔离的安装前缀。

- 子构建继承 C++ 编译器、工具链、平台和 sysroot，保留通用及各配置的编译和链接选项、
  生成器和活动配置。多配置生成器使用 `ctest -C <配置>`。
- 自定义工具链通过 `CMAKE_TRY_COMPILE_PLATFORM_VARIABLES` 声明需要传递的变量，
  支持空值、布尔值和列表。工具链文件须能跨源码和构建目录复用。
- 不复制整个父构建缓存、项目选项、查找结果、目标属性或任意环境变量。

安装包和版本测试共用一个 CTest fixture。它在独立目录生成安装规则，通过
`DESTDIR` 暂存安装树并校验清单。每个下游项目在自己的构建目录读取同一份安装树。
使用绝对安装目录时，先校验导出路径，再从暂存目录编译。

## Linux/GCC 开发镜像

`make image` 构建 AlmaLinux 8 / GCC 8.5 开发镜像，可用于 C++11 测试和
benchmark。为兼容既有自动化，镜像标签保留为 `gint:centos8`。

## GCC 4.8.5 legacy 环境

最低编译器门禁使用固定的 CentOS 7.9 x86_64 镜像，包含 GCC/G++ 4.8.5、
CMake 3.13.5、fmt 9.1.0 与 GoogleTest 1.10.0：

```sh
docker build --platform linux/amd64 --file Dockerfile.gcc48 --tag gint:gcc48 .
docker run --rm --platform linux/amd64 \
  --volume "$PWD:/work" --workdir /work \
  gint:gcc48 scripts/run-gcc48-validation.sh
```

该 lane 运行 C++11 Debug、Release/O3、header/consumer/package contract 与
differential。它不构建 C++17 benchmark，不承担 sanitizer、现代 codegen 或
性能结论；这些证据由现代工具链环境提供。默认输出在 `runs/gcc48/`，可调参数以
[`scripts/run-gcc48-validation.sh`](../scripts/run-gcc48-validation.sh)为准。

## GCC 6.3 CI 环境

`gcc-6-3` 在 Ubuntu 24.04 宿主机准备固定版本的 CMake 3.13.5、独立 Python 3.11.12、
fmt 9.1.0 和 GoogleTest 1.10.0。固定 digest 的 GCC 6.3.0 x86_64 容器离线构建
静态依赖，并用默认 libstdc++ ABI 运行 C++11 Debug、Release/O3 和 consumer/package
测试。单独的 Debug 构建运行 ASan/UBSan 测试，关闭 LeakSanitizer。
依赖版本和校验值见 [CI workflow](../.github/workflows/ci.yml)。

## CI coverage 工具链

coverage lane 固定 Ubuntu 24.04，显式使用 GCC/G++ 13 与配套 `gcov-13`，
并在生成报告前校验编译器与 gcov 版本一致。lcov 使用该发行版的软件包；
不随 `ubuntu-latest` 的发行版迁移改变 coverage 工具组合。

coverage 执行完整的 Debug 测试，要求报告中公共头 `include/gint/gint.h` 至少有一行实际执行，再上传报告。
不以忽略新增错误类型或跳过报告生成掩盖工具链不兼容。实际命令见
[CI workflow](../.github/workflows/ci.yml)。

## CI 稳定工具链

常规 Linux x86_64/AArch64 lanes 使用 Ubuntu 24.04 与显式 GCC 13 / Clang 18；
Clang sanitizer、libFuzzer runtime 和 symbolizer 同属 LLVM 18，格式检查使用
clang-format 18。macOS arm64 lanes 固定 macOS 26 与 Xcode 26.6，通过
`DEVELOPER_DIR` 选择并验证 Xcode，不依赖 runner 默认版本。

GCC 4.8.5、GCC 8.5 开发镜像与 CMake 3.13 的独立兼容性门禁保持不变。
固定的是 runner 系列与工具链主版本（Xcode 固定到具体版本），允许同系列的
修复更新；不是冻结整张托管镜像。升级主版本作为显式变更，通过完整相关门禁
后再更新选择，不以自动追新代替兼容性验证。具体包名和选择以
[CI](../.github/workflows/ci.yml)、[fuzz](../.github/workflows/fuzz.yml)和
[performance](../.github/workflows/performance.yml)为准。
