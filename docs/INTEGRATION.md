# 集成指南

本文只说明如何把 gint 接入项目。运算与边界语义见[技术规格](TECH_SPEC.md)，
编译器和平台承诺见[支持策略](SUPPORT.md)。

## 公共头文件

将 [`gint.h`](../include/gint/gint.h) 放在头文件搜索目录下的 `gint/` 子目录。
宽整数、字符串转换和流输出只需这一个文件。启用 [`fmt` 适配](#cmake-targets-与配置)时还需提供 `fmt`。

```cpp
#include <gint/gint.h>

using U256 = gint::integer<256, unsigned>;
U256 value = (U256(1) << 128) + 42;
```

## CMake

### 源码树消费

```cmake
add_subdirectory(path/to/gint)
target_link_libraries(my_target PRIVATE gint::gint)
```

`FetchContent` 获取源码后使用同一 target。作为子项目时，gint 默认不构建测试、
benchmark 或安装规则。

### 安装后消费

使用 CMake 3.13 或更高版本，在仓库根目录运行以下命令安装 gint。

```sh
cmake -S . -B runs/local/install \
  -DGINT_BUILD_TESTS=OFF \
  -DGINT_BUILD_BENCHMARKS=OFF \
  -DGINT_INSTALL=ON \
  -DCMAKE_INSTALL_PREFIX="$PWD/runs/local/prefix"
cmake --build runs/local/install --target install
```

在使用 gint 的项目中，将以下内容加入 `CMakeLists.txt`。

```cmake
find_package(gint 0.9 CONFIG REQUIRED)
target_link_libraries(my_target PRIVATE gint::gint)
```

配置项目时，将 `CMAKE_PREFIX_PATH` 指向安装前缀。以下命令在仓库根目录构建并运行
[示例项目](../tests/consumer/package)，验证刚才安装的 0.9 系列包。

```sh
cmake -S tests/consumer/package -B runs/local/consumer \
  -DCMAKE_PREFIX_PATH="$PWD/runs/local/prefix" -DGINT_FIND_VERSION=0.9
cmake --build runs/local/consumer
runs/local/consumer/gint_package_consumer
```

上例使用单配置生成器。`GINT_FIND_VERSION` 是示例项目传给 `find_package` 的版本号。
版本匹配规则见[支持策略](SUPPORT.md#0x-维护策略)，精确安装清单见
[发布流程](RELEASING.md)。

## CMake targets 与配置

| Target / 宏 | 用途 |
| --- | --- |
| `gint::gint` | 默认 header-only 接口 |
| `gint::checked` | 传递 `GINT_ENABLE_DIVZERO_CHECKS`，除零或模零进入错误路径 |
| `GINT_ENABLE_FMT` | 启用 `fmt::formatter`；消费者还需提供并链接 `fmt` |

直接使用宏时，应在首次包含相关 gint 头文件前定义。影响语义或代码生成的宏必须
在一个 target 内保持一致；跨翻译单元混用配置不属于支持用法。

启用 `fmt` 的典型配置：

```cmake
find_package(fmt CONFIG REQUIRED)
target_compile_definitions(my_target PRIVATE GINT_ENABLE_FMT)
target_link_libraries(my_target PRIVATE gint::gint fmt::fmt)
```

## 常用 API

解析、输出与同时求商余数的示例：

```cpp
gint::UInt256 value = gint::from_string<gint::UInt256>("0xffff", 0);
std::string decimal = gint::to_string(value);
gint::UInt256 divisor = 10;
gint::divmod_result<gint::UInt256> qr = gint::divmod(value, divisor);
```

完整运算符、转换、解析和错误语义由[技术规格](TECH_SPEC.md)定义。

### 128 位最小值归约

用 Clang 或 AppleClang 对非空的 `Int128` 或 `UInt128` 数组求最小值时，可以只在
找到更小的元素时更新累积值。下面的函数处理有符号数组。

```cpp
gint::Int128 minimum(const gint::Int128 * values, std::size_t count)
{
    gint::Int128 result = values[0];
    for (std::size_t i = 1; i < count; ++i)
        if (values[i] < result)
            result = values[i];
    return result;
}
```

`result = values[i] < result ? values[i] : result` 的两个分支都是左值。部分 Clang
版本会先选择地址，再逐轮把 16 字节复制到栈上。上述写法可让累积值留在寄存器中。
GCC 的结果随目标平台和符号类型变化，替换前可用[基准测试](BENCHMARKS.md)中的
`ReduceMin` 与 `ReduceMinUpdate` 在目标环境比较。

## 无异常构建

可使用 `-fno-exceptions`；错误路径的行为见
[技术规格](TECH_SPEC.md#8-错误路径)。
