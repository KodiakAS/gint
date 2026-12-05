# 验证环境

本文只负责依赖固化、compiler env 和输出目录。测试范围由变更风险决定，见
[贡献指南](../CONTRIBUTING.md)；正式支持边界见[支持策略](SUPPORT.md)。

## 目录约定

所有构建、依赖源码、依赖安装、日志和 benchmark 结果都位于 `runs/`：

```text
runs/<scope>/deps/   # 固定版本依赖的源码、构建和安装
runs/<scope>/env/    # 可 source 的 compiler env
runs/<scope>/...     # 当前任务的构建与结果
```

`make` 验证目标会检查 CMake cache 的宿主和编译器。切换工具链时使用新的构建目录，
例如 `make test CXX=clang++ TEST_BUILD_DIR=runs/local/clang-build`。

## 初始化当前环境

```sh
scripts/bootstrap-validation-env.sh --scope linux-x86_64
```

脚本会：

1. 在 Ubuntu/Debian 安装基础依赖；其他系统可传 `--skip-packages`；
2. 在 scope 下为所选编译器构建固定版本的 Release Google Benchmark；
3. 生成包含 `CMAKE_CXX_COMPILER`、`CMAKE_PREFIX_PATH` 和
   `GINT_COMPILER_ID` 的 env 文件。

包清单和参数以
[`scripts/bootstrap-validation-env.sh`](../scripts/bootstrap-validation-env.sh)
为准，不在文档复制。覆盖默认 benchmark 版本时还必须提供与下载归档匹配的
`--benchmark-sha256`。

不要使用发行版 `libbenchmark-dev` 产出性能结论。Google Benchmark 本身使用
C++17 构建，不改变 gint 公共 API 和 correctness 测试的 C++11 契约。

## 使用 compiler env

env 文件名由编译器绝对路径安全化生成，例如 `/usr/bin/g++` 对应
`usr_bin_gxx.env`。脚本结束时会打印实际文件和 `source` 示例。

```sh
source runs/linux-x86_64/env/usr_bin_gxx.env
cmake -S . \
  -B "runs/linux-x86_64/build-${GINT_COMPILER_ID}" \
  -DGINT_BUILD_TESTS=ON \
  -DGINT_BUILD_BENCHMARKS=OFF \
  -DCMAKE_CXX_COMPILER="$CMAKE_CXX_COMPILER"
```

benchmark 目标和采样参数见[基准测试](BENCHMARKS.md)。

## C++11 单元测试依赖

- **严格标准校验**：Debug 和 Release 主测试会校验实际编译标准；若 GoogleTest 或 `fmt` 的传递依赖将目标提升到高于 C++11，编译会报错。
- **GoogleTest 来源差异**：Ubuntu/Debian 上，bootstrap 默认安装发行版 `libgtest-dev`；常规 CI 的 C++11 测试则用所选编译器构建固定的 GoogleTest 1.12.1；legacy 镜像使用 1.10.0。
- **本地指定版本**：可在上述 `cmake` 配置命令中添加 `-DGTest_DIR=<prefix>/lib/cmake/GTest`，指向已安装的兼容版本。
- **可选 C++17 用例**：启用 `GINT_BUILD_TESTS_CXX17` 后，可用 `ctest -R '^cxx17\.'` 单独运行。

## consumer 子构建的配置边界

自定义工具链通过 `CMAKE_TRY_COMPILE_PLATFORM_VARIABLES` 声明需传递的变量。
工具链文件须能在不同源码与构建目录间复用。多配置生成器使用 `ctest -C <配置>`。
[工具链传递检查](../tests/cmake/check_consumer_toolchain.cmake) ·
[安装暂存契约](../tests/cmake/stage_package.cmake)。

## Linux/GCC 开发镜像

`make image` 构建 AlmaLinux 8 / GCC 8.5 开发镜像。为兼容既有自动化，本地 tag
仍为 `gint:centos8`，但基础系统不是已停止维护的 CentOS 8。该镜像用于日常
Linux/GCC C++11 测试和固定工具链 benchmark，与下一节最低编译器镜像职责不同。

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

## CI 工具链与覆盖范围

CI 固定 runner 系列和工具链版本，升级时按受影响门禁验证。稳定与 legacy 工具链、
coverage 配对、sanitizer、fuzz 和 codegen 的机器配置分别见
[CI](../.github/workflows/ci.yml)、[fuzz](../.github/workflows/fuzz.yml)和
[performance](../.github/workflows/performance.yml)。长期承诺见[支持策略](SUPPORT.md)。
