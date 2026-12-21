# 集成指南

根据项目的依赖管理方式选择一种接入方法。三种方法都使用 `#include <gint/gint.h>`。
支持的编译器和平台见[支持策略](SUPPORT.md#平台矩阵)。

| 你的项目 | 接入方法 |
| --- | --- |
| 直接分发头文件 | [复制单头](#公共头文件)，无需 CMake 或链接 gint 库 |
| 源码树里已有 gint | [用 CMake 加入子项目](#源码树消费) |
| 多个项目共用同一份安装 | [安装后用 `find_package` 查找](#安装后消费) |

## 公共头文件

将 [`gint.h`](../include/gint/gint.h) 放在头文件搜索目录的 `gint/` 子目录中。
例如编译选项为 `-Ivendor/include` 时，文件路径应是 `vendor/include/gint/gint.h`。

下面的程序将十六进制数转换为十进制，并同时求出商和余数。输出为 `65535 = 6553 * 10 + 5`。

```cpp
#include <gint/gint.h>
#include <iostream>

int main()
{
    using gint::UInt256;
    const auto value = gint::from_string<UInt256>("0xffff");
    const auto qr = gint::divmod(value, UInt256(10));
    std::cout << gint::to_string(value) << " = " << qr.quotient
              << " * 10 + " << qr.remainder << '\n';
}
```

`divmod` 要求两个参数类型完全相同，所以这里把除数写成 `UInt256(10)`。
如果只需要商或余数，直接写 `value / 10` 或 `value % 10` 即可。
读取带前导零的十进制编号时，请[显式指定进制](TECH_SPEC.md#字符串转换)。

## CMake

以下示例需要 CMake 3.13 或更高版本。将 `my_target` 换成项目中已经创建的目标名。

### 源码树消费

假设 gint 源码位于项目的 `vendor/gint` 目录。

```cmake
add_subdirectory(vendor/gint)
target_link_libraries(my_target PRIVATE gint::gint)
```

`FetchContent` 获取源码后使用同一目标。作为子项目时，gint 默认关闭测试、基准测试和安装规则。

### 安装后消费

在 gint 仓库根目录执行以下命令。示例使用单配置生成器，将文件安装到仓库内的独立目录。
切换平台或编译器时，请换一个 `root` 目录。

```sh
root="$PWD/runs/local/package"
cmake -S . -B "$root/install" \
  -DGINT_BUILD_TESTS=OFF \
  -DGINT_BUILD_BENCHMARKS=OFF \
  -DGINT_INSTALL=ON \
  -DCMAKE_INSTALL_PREFIX="$root/prefix"
cmake --build "$root/install" --target install
```

在使用 gint 的项目中，将以下内容加入 `CMakeLists.txt`。

```cmake
find_package(gint 0.9 CONFIG REQUIRED)
target_link_libraries(my_target PRIVATE gint::gint)
```

配置下游项目时，将 `CMAKE_PREFIX_PATH` 指向安装前缀。可以先在同一终端、同一目录中
构建仓库的[示例项目](../tests/consumer/package)来检查安装。程序成功时退出码为零。

```sh
cmake -S tests/consumer/package -B "$root/consumer" \
  -DCMAKE_PREFIX_PATH="$root/prefix" -DGINT_FIND_VERSION=0.9
cmake --build "$root/consumer"
"$root/consumer/gint_package_consumer"
```

`GINT_FIND_VERSION` 是示例项目传给 `find_package` 的版本号，自己的项目无需设置。
版本匹配规则见[支持策略](SUPPORT.md#0x-维护策略)，安装清单见[发布流程](RELEASING.md#安装清单)。

## CMake targets 与配置

| 需要的行为 | CMake 用法 | 直接使用单头 |
| --- | --- | --- |
| 默认除零行为 | 链接 `gint::gint` | 不定义除零检查宏 |
| 检查除零和模零 | 将 `gint::gint` 换成 `gint::checked` | 定义 `GINT_ENABLE_DIVZERO_CHECKS` |
| 增加 `fmt` 格式化 | [配置 `fmt`](#启用-fmt)，可搭配以上任一目标 | 定义 `GINT_ENABLE_FMT` 并提供 `fmt` |

**这两个宏只检查是否已定义。** 例如 `-DGINT_ENABLE_DIVZERO_CHECKS=0` 仍会开启检查。
要关闭功能，请移除对应的宏定义。所有宏都应在首次包含 gint 前设置，同一目标的各个
翻译单元必须使用一致的配置。

### 除零检查与无异常构建

默认情况下，整数除以零得到零，模零得到原被除数。开启检查后，两者都会抛出
`std::domain_error`。检查只针对零除数，算术溢出仍按固定位宽回绕。

使用 `-fno-exceptions` 时，原本会抛出解析或定义域异常的路径改为调用 `std::abort`。
详见[错误路径](TECH_SPEC.md#8-错误路径)。

### 启用 `fmt`

字符串转换和标准流输出都内置于单头。若要使用 `fmt::format`，在引入 gint 后添加以下配置。
示例使用默认除零行为。

```cmake
find_package(fmt CONFIG REQUIRED)
target_compile_definitions(my_target PRIVATE GINT_ENABLE_FMT)
target_link_libraries(my_target PRIVATE gint::gint fmt::fmt)
```

例如，`fmt::format("{:x}", gint::Int128(-42))` 返回 `"-2a"`。
对负数使用 `std::hex` 会得到固定位宽的补码，详见[输出格式对照](TECH_SPEC.md#负数的输出格式)。
