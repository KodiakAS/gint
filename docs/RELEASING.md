# 发布流程

本文是维护者发布 0.9.x 的检查清单。支持矩阵、环境准备和性能方法分别由
[支持策略](SUPPORT.md)、[验证环境](VALIDATION_ENVIRONMENTS.md)和
[基准测试](BENCHMARKS.md)定义，本文件不复制其参数。

## 版本同步

- 在[公共版本宏](../src/gint/prelude.hpp)更新版本后执行 `make amalgamate`。
  CMake package 从同一来源取得版本，consumer 测试校验交付头。
- 发布 tag 使用 `vMAJOR.MINOR.PATCH`。package 兼容规则见
  [版本策略](SUPPORT.md#0x-维护策略)。

## 发布候选检查

1. 更新版本、整理 [CHANGELOG](../CHANGELOG.md) 的本次版本内容，运行
   `make amalgamate && make internal-headers-check amalgamate-check`，并更新需要的
   [升级说明](UPGRADING.md)。
2. 在[正式支持矩阵](SUPPORT.md#平台矩阵)上完成 C++11 Debug、Release/O3 和
   consumer 验证，并记录每个环境的实际 OS、架构和编译器版本。
3. 运行 AlmaLinux 8/GCC 8.5 完整 C++11 矩阵和固定的 Linux x86_64/GCC 4.8.5
   lane；同时在适用的现代 GCC、Clang 或 AppleClang lane 上保留 sanitizer、
   differential/fuzz 与 codegen 证据。
4. 验证 CMake 3.13 package contract，以及 `gint.h` 独立和重复包含。
5. 若修改 hot path，按[基准测试](BENCHMARKS.md)完成受影响架构的 codegen
   contract 和同环境前后采样；未经解释的退化不能进入发布。
6. 通过[安装清单检查](#安装清单)。
7. 将本次 CHANGELOG 条目的 `Unreleased` 替换为发布日期 `YYYY-MM-DD`；等待这个
   最终发布提交的全部 CI 与 review 通过，并确认本地提交、PR head 和验证对象一致。

手工验证安装使用[集成指南](INTEGRATION.md#安装后消费)中的 CMake 3.13 兼容命令。

## 安装清单

`consumer.package.stage` 校验 [GNUInstallDirs 安装清单](../tests/cmake/package_install_layout.cmake)。
安装只交付单头、CMake package 文件和许可证。`gint::gint` 与 `gint::checked`
均为 `INTERFACE_LIBRARY`。[安装契约](../tests/cmake/stage_package.cmake) ·
[消费项目](../tests/consumer/package)。

## Tag 与 GitHub Release

1. 从上述版本和发布日期均已确定、且通过门禁的最终发布提交创建 annotated tag
   `vMAJOR.MINOR.PATCH`。
2. 推送 tag，确认远端 tag 仍指向同一提交。
3. 基于已推送的该 tag 创建 GitHub Release，摘要列出 correctness、performance、
   integration 和 compatibility 变化，并链接升级说明。
4. 使用 GitHub source archive 或额外源码归档交付。源码归档须随 benchmark 的
   ClickHouse 宽整数源码附带
   [Boost Software License 1.0 全文](../third_party/wide_integer/LICENSE_1_0.txt)。
   header-only 边界未改变时不附加预编译库。
5. 发布后在新的开发提交中建立下一版本的 `Unreleased` 条目，并在需要时更新开发
   版本；不得移动或重建已经发布的 tag。
