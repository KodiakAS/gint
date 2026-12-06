# 升级指南

本文只记录消费者在版本迁移时需要采取的动作。通用接入方法见
[集成指南](INTEGRATION.md)，兼容策略见[支持策略](SUPPORT.md)，具体变化见
[变更记录](../CHANGELOG.md)。

## 升级 gint 的 CMake package 版本

按[版本策略](SUPPORT.md#0x-维护策略)，升级 minor 时需要显式修改 package 请求：

```cmake
find_package(gint 0.9 CONFIG REQUIRED)
target_link_libraries(my_target PRIVATE gint::gint)
```

已安装的 `0.9.0` 可以满足 `0.9` 或 `0.9.0 EXACT`，不能满足更新的 patch 请求，
也不被视为其他 minor 的兼容版本。

## 直接分发头文件

- 项目只需分发并更新 `include/gint/gint.h`。
- 更新后全量重编译所有包含 gint 的翻译单元；header-only 实现不会通过运行时
  动态库升级生效。
- 可用 `GINT_VERSION_MAJOR/MINOR/PATCH` 与 `GINT_VERSION` 做编译期版本检查。

## 升级到 0.9.x

### ARM64 上的 128 位 ABI

`Int128` 和 `UInt128` 的对齐从 8 字节提高到 16 字节。普通结构
`struct { char prefix; gint::Int128 value; };` 中，`value` 的偏移从 8 变为 16，
结构体大小从 24 变为 32。替换头文件后，请全量重编包含这些类型的翻译单元及
使用其按值接口的库，并同步更新 FFI 声明、嵌入结构体布局和自定义分配器的对齐。
持久化格式应使用约定字节序或文本。

### 从未版本化的旧 checkout 升级

- **64 位与 128 位标量混算**：有符号 64 位 gint 与有符号 `__int128`，以及无符号 64 位 gint 与原生 128 位标量（含负值）混合比较或除模时，均保留双方完整数值而不再提前截断标量。若旧代码依赖先截断，可先显式构造 `gint::integer<64, signed>(scalar)` 或 `gint::integer<64, unsigned>(scalar)` 再运算。
- **接入方式**：原有 `#include <gint/gint.h>` 和单头文件方式继续有效；CMake 消费者可使用版本化 package、`gint::gint` 与 `gint::checked`。
- **工具链边界**：compiler frontend、平台和最低版本以当前[支持策略](SUPPORT.md)为准，旧工具链不应通过关闭 tuned path 绕过能力门禁。
