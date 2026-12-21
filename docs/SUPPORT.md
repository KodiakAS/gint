# 支持策略

本文定义 gint 的工具链、平台和版本支持范围。维护者对[正式支持的平台](#平台矩阵)
持续运行测试并处理回归。其他组合即使能编译，也可能缺少持续验证。

## 基础要求

| 项目 | 要求 |
| --- | --- |
| C++ | 公共 API 最低 C++11。使用更高标准时仍保留 C++11 兼容性测试 |
| CMake | 使用 CMake 时最低为 3.13。直接复制头文件无需 CMake |
| 编译器 | GCC、使用 GNU 兼容驱动的 LLVM Clang、AppleClang。排除 MSVC 和 `clang-cl` |
| 目标平台 | 64 位小端，支持 `__int128` 和 GCC/Clang 内建函数 |

## 平台矩阵

| 平台 | 编译器 | 支持状态 |
| --- | --- | --- |
| Linux x86_64 | GCC 4.8.5+、LLVM Clang | 正式支持 |
| Linux AArch64 | GCC、LLVM Clang | 正式支持，GCC 兼容基线单独维护 |
| macOS arm64 | AppleClang | 正式支持 |
| Windows、32 位平台、大端平台 | 任意 | 不支持 |
| 其余 64 位小端平台 | GCC/Clang | 尽力兼容，不纳入发布前的必测范围 |

GCC 4.8.5 的最低版本承诺仅适用于 Linux x86_64。三个正式平台分别验证和报告。

## 支持承诺与验证快照

上表列出长期支持范围。CI 使用经过验证的运行环境和指定版本的编译器，工具链升级单独验证。
当前版本选择和旧版编译器的复现方法见[验证环境](VALIDATION_ENVIRONMENTS.md)。
核对某次构建时，以该次 CI 产物或[发布记录](RELEASING.md#发布候选检查)中的实际版本为准。

## 产品边界

gint 以单头文件分发。直接复制 `include/gint/gint.h` 是正式支持的接入方式。
头文件始终包含字符串和标准流接口，`fmt` 适配按需启用。
CMake 只导出 `gint::gint` 与 `gint::checked` 两个 `INTERFACE_LIBRARY`，
安装产物不包含静态库或动态库。

具体集成方法见[集成指南](INTEGRATION.md)，精确安装清单由
[发布流程](RELEASING.md)维护。

## 0.x 维护策略

- 当前开发版本线为 `0.9.x`；正式发布状态以 Git tag 为准，版本内容见
  [变更记录](../CHANGELOG.md)。
- 同一次版本内的补丁版本保持源码兼容。CMake 包使用 `SameMinorVersion` 匹配。
- 跨次版本升级可能涉及源码或行为变化。升级前请阅读
  [变更记录](../CHANGELOG.md)与[升级指南](UPGRADING.md)。
- 正式发布后只维护当前次版本，不承诺同时向旧版本回补修复。
