# gint

[![CI](https://github.com/KodiakAS/gint/actions/workflows/ci.yml/badge.svg)](https://github.com/KodiakAS/gint/actions/workflows/ci.yml)
[![codecov](https://codecov.io/gh/KodiakAS/gint/branch/main/graph/badge.svg)](https://app.codecov.io/gh/KodiakAS/gint)
[![License](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)

`gint` is a single C++11 header for signed and unsigned 64-, 128-, 256-, 512-
and 1024-bit integers. A 256-bit integer occupies exactly 32 bytes. Arithmetic
wraps at the result width, including for signed values.

Co-maintained by me and **OpenAI Codex** — with a little inspiration from a hippo 🦛.

## Quick start

Copy [`include/gint/gint.h`](include/gint/gint.h) to `gint/gint.h` under a directory
on your include path. The header requires GCC, Clang or AppleClang with
`__int128` on a 64-bit little-endian target. There is no library to link.

This example splits a 256-bit value into its high and low 128-bit halves.
Dividing by 2¹²⁸ gives the high half as the quotient and the low half as the remainder.

```cpp
#include <gint/gint.h>
#include <iostream>

int main()
{
    using gint::UInt256;
    const UInt256 base = UInt256(1) << 128;
    const UInt256 value = base + gint::from_string<UInt256>("0x2a");
    const auto parts = gint::divmod(value, base);
    std::cout << parts.quotient << ' ' << parts.remainder << '\n';
}
```

To try it in a checkout, create `runs/example/` and save the code there as
`main.cpp`. Run these commands from the repository root. The program prints `1 42`.

```sh
c++ -std=c++11 -Iinclude runs/example/main.cpp -o runs/example/split
runs/example/split
```

## Choose a type

Use `gint::integer<Bits, signed>` or `gint::integer<Bits, unsigned>`.
The 128- and 256-bit types also have short names.

| Bits | Signed | Unsigned |
| --- | --- | --- |
| 64 | `gint::integer<64, signed>` | `gint::integer<64, unsigned>` |
| 128 | `gint::Int128` | `gint::UInt128` |
| 256 | `gint::Int256` | `gint::UInt256` |
| 512 | `gint::integer<512, signed>` | `gint::integer<512, unsigned>` |
| 1024 | `gint::integer<1024, signed>` | `gint::integer<1024, unsigned>` |

## Numeric behavior

| Operation | What to expect |
| --- | --- |
| Overflow | Results wrap modulo `2^Bits`. Adding one to the largest signed value gives the smallest signed value. |
| Mixed widths | `Int128 + Int256` returns `Int256`. For two gint values with different signedness, explicitly convert one first. |
| Division | The quotient rounds toward zero. `divmod` takes two values of the same gint type. |
| Division by zero | By default, `x / 0` gives zero and `x % 0` gives `x`. See below to enable checks. |
| Shifts | Negative counts leave the value unchanged. Right shifts of signed values preserve the sign. |
| Text | `from_string` detects base prefixes, including a leading zero for octal. Pass base `10` for decimal input with leading zeros. `to_string` returns decimal text. |

## CMake and optional features

With the [CMake package installed](docs/INTEGRATION.md#安装后消费), link your
target to `gint::gint`.

```cmake
find_package(gint 0.9 CONFIG REQUIRED)
target_link_libraries(my_target PRIVATE gint::gint)
```

To check division and remainder by zero, use `gint::checked` in place of
`gint::gint`. For a copied header, define `GINT_ENABLE_DIVZERO_CHECKS` before
the first include. Both options throw `std::domain_error` on zero divisors
or call `std::abort` with `-fno-exceptions`. Overflow still wraps.

Stream output is built in. For `fmt::format`, [enable the optional `fmt` adapter](docs/INTEGRATION.md#启用-fmt).

## Support and documentation

Supported platforms are Linux x86-64, Linux AArch64 and macOS arm64.
The [support policy](docs/SUPPORT.md) lists compiler requirements for each.
The [documentation index](docs/README.md) and detailed guides are in Chinese.

- [Integrate gint](docs/INTEGRATION.md) or [look up an edge case](docs/TECH_SPEC.md).
- [Review changes](CHANGELOG.md) and [upgrade an existing project](docs/UPGRADING.md).
- [Benchmark the architecture-specific arithmetic](docs/BENCHMARKS.md) or [contribute a change](CONTRIBUTING.md).

## License

Licensed under the [Apache License 2.0](LICENSE).
