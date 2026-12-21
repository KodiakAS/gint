# 基准测试

第一次运行时先[准备性能测试环境](VALIDATION_ENVIRONMENTS.md#准备性能测试环境)。
实现选择见[性能维护](INTERNALS.md#性能维护)。

| 任务 | 步骤 |
| --- | --- |
| 找到某个操作对应的用例 | [列出用例并设置过滤器](#发现与运行目标) |
| 修改热路径 | 修改前按[测量契约](#测量契约)采集基线，修改后用[相同参数采样](#结论采样)并检查 [codegen contract](#codegen-contract) |
| 判断某项是否变慢 | [比较两份结果](#单项回退与布局诊断)，对可疑项[交错复测](#复测单项回退)并[定位原因](#定位原因) |
| 准备发布 | [与固定版本对比](#三级覆盖和锚点)，[记录结果和取舍](#结果记录) |

## 三类证据

- **Benchmark**：只运行 gint，用于同环境回归比较。
- **Comparison**：用相同场景比较 gint、ClickHouse wide integers 与
  Boost.Multiprecision，或单独比较 128 位 gint 与原生 `__int128`。
- **Codegen contract**：检查关键探针的内联、调用、循环和指令预算，作为 PR 上
  的确定性结构门禁。

wall-clock 数字不能替代 correctness 测试，codegen contract 也不能证明实际
吞吐量。

## 测量契约

有效的前后结论必须保持以下条件一致：

- 同一机器、OS、架构和编译器；
- 相同构建选项、源码口径、位宽、过滤器和 benchmark 参数；
- baseline 与 result 串行采集，避免同一主机上的并行负载互相污染；
- 使用[验证环境](VALIDATION_ENVIRONMENTS.md)固化的 Release Google Benchmark，
  不用发行版 Debug 构建；
- 修改 hot path 前建立 baseline；比较多次重复的中位数（median），同时检查
  变异系数（CV）和异常值。

`DivMod/SimilarMagnitude` 中 gint 调用 `gint::divmod`，竞品分别调用 `/` 与 `%`，
两种模式均消费商和余数。启用竞品宏不得改变 gint 的被测 API。

Comparison 的 bit-pattern 场景统一使用 unsigned 固定位宽类型，使三方输入表示
同一非负数学值。各库保留自身对象布局；结果衡量 operator 吞吐，不代表内存
布局已归一化。

三方对比与 gint-only 均提供 `Add/U64PlusWide`，使用与 `Add/WidePlusU64` 相同的
确定性输入。`--gint_full` 下的三个标量加减链场景按 `propagate` 标记进位或借位
传播过的 limb 数，覆盖低 limb 终止、传播过低 limb、在中段终止和传播到位宽之外。
`scalar_case` 的 0、1、2 分别对应 0、1、`UINT64_MAX`。标量零只测零传播。
`AddAssign/U64` 和 `SubAssign/U64` 分别对同一个累积值不断执行复合赋值，测量依赖链。

这些用例通常使用热、小数据集，主要反映 in-cache 独立操作吞吐，不等同于冷
数据、依赖链延迟或端到端业务性能。单机、仿真或虚拟化结果应注明 CPU、虚拟化
方式和适用范围，不得直接外推到其他微架构；跨架构选型与特化准入原则见
[实现说明](INTERNALS.md#性能维护)。

## 发现与运行目标

先列出用例，再按名称选取要运行的场景。以下命令会先构建对应的二进制。
切换编译器前，按[环境指南](VALIDATION_ENVIRONMENTS.md#准备性能测试环境)设置独立的 `BENCH_BUILD_DIR`。

```sh
make bench-full BENCH_ARGS='--benchmark_list_tests'
make bench-compare-full BENCH_ARGS='--benchmark_list_tests'
make bench-full BENCH_ARGS='--benchmark_filter=^Add/NoCarry/'
```

`make bench` 只测 gint，`make bench-compare` 运行三方对比。目标名加 `-full` 时启用
`--gint_full` 扩展用例。默认位宽是 256，可用 `BENCH_BITS=128`、`256`、`512` 或 `1024`
切换，例如 `make BENCH_BITS=512 bench-full`。

### 与原生 128 位整数对比

启用 `GINT_BUILD_BENCHMARKS` 后，支持 `__int128` 和 `-fwrapv` 的工具链还提供
独立目标 `perf_compare_int128_builtin`。该目标用确定性输入逐项校验 gint 与原生
`__int128` 的结果，可用 `--benchmark_list_tests` 列出 gint 场景及其原生
对照。原生有符号算术通过 `-fwrapv` 保持回绕语义。按每项输出的 `CASE` 记录
选择语义匹配的对照，用 `batch_items` 将批耗时换算为单项耗时。

动态双 limb 除数中，`WideSweep` 循环覆盖 65–126 位非幂除数，`Large126` 的随机
值则集中在 126 位附近。前者补足长商，后者保留短商分布。与旧结果比较时，将共同用例、
`WideSweep` 和下述 `ReduceMinUpdate` 分组报告。

`ReduceMin` 保留两个左值之间的条件表达式。`ReduceMinUpdate` 在发现更小的元素时
才赋值。两种写法均在相同的有符号和无符号输入上运行，分别对照同写法的原生实现。
比较库版本时使用同名场景，单独报告调用写法带来的差异。

### 128 位最小值归约

用 Clang 或 AppleClang 对非空的 `Int128` 或 `UInt128` 数组求最小值时，可以只在
找到更小的元素时更新累积值。下面的函数处理有符号数组。

```cpp
#include <gint/gint.h>
#include <cstddef>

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
GCC 的结果随目标平台和符号类型变化。替换前可在目标环境比较 `ReduceMin` 与 `ReduceMinUpdate`。

### 过滤器与用例分布

以下三个过滤器分别选择一类操作、两个指定场景和一组解析用例。

```text
^Add/
^(Add/NoCarry|Add/FullCarry)(/|$)
^FromString(CStr)?/(Short)?Base(2|8|10|16)/gint$
```

第三个过滤器需配合 `--gint_full`，分别用于 256-bit 和
1024-bit benchmark binary，以覆盖 String/CStr、满位宽/短输入和
Base2/8/10/16 parser 组合。

`--gint_full` 在 gint-only 中还提供原生除数、标量复合乘法、有符号与分 limb 除模，
以及文本和浮点转换用例。复合乘法分别覆盖单 limb 和稠密输入，浮点转换分别覆盖
低 limb 精确值和满宽需舍入值。配对的 `DivMod/*` 用例共享确定性数据，分别使用
`gint::divmod` 和 `/` 加 `%`，均消费商和余数。
512 位和 1024 位还覆盖归一化的 5 limb 和 9 limb 长除数。

`--gint_full` 的相等比较区分差异位置和输入分布。`Equal/MidDifferent` 只改变
从低位起编号为 `Bits / 2` 的一位（最低位编号为 0）。`Equal/RandomDifferent`
使用随机且不相等的数对。
`Equal/Mixed50Random` 和 `Equal/Mixed50Sparse` 各打乱 32768 对输入，其中一半
相等，另一半分别是随机不同或仅一位不同。比较提前返回与按位归并时应分别报告
这些场景，避免只测总能在第一个字结束的输入。

`Latency/*Chain` 将每次运算的结果传入下一次运算，左移链按批重置以保持非零输入。
`Shift/*Const1` 和 `Shift/*Limb64` 衡量独立输入的固定位移。`CompareFloat/*`
覆盖不同指数、同指数不同有效位、完全相等，以及仅低位不同。`Fmt/FormatToDec`
在启用 fmt 时复用输出缓冲区，`Hash/StdHash` 测量标准库哈希入口。

两个 benchmark 二进制都会拒绝无法识别的参数。过滤器无匹配或正则无效时，
采样、`--benchmark_list_tests` 和 `--benchmark_dry_run` 均以非零状态退出。
`--help` 仍可用于查看当前 Google Benchmark 版本支持的选项。

## 结论采样

推荐参数：

```sh
make bench-full \
  BENCH_ARGS='--benchmark_min_time=0.2s --benchmark_repetitions=7 --benchmark_enable_random_interleaving=true'
```

需要保存证据时再增加：

```text
--benchmark_display_aggregates_only=true
--benchmark_out_format=json
--benchmark_out=<path-under-runs>
```

`--benchmark_display_aggregates_only=true` 只折叠终端输出，JSON 仍保留逐次样本。需要复核异常值或完成次数时使用逐次记录。

怀疑频率、代码布局或虚拟化噪声时，应交错重复 baseline/result，并结合
cycles、instructions 和汇编解释，不能只报告一次百分比。

### 单项回退与布局诊断

[比较脚本](../scripts/compare_benchmarks.py)读取两份原始 JSON 的逐次样本。
正式对比为每份结果附上环境文件（`*.meta.json`），除 `commit` 外的所有字段都要一致。

| 字段 | 要求 |
| --- | --- |
| `commit`、`suite`、`host`、`cpu`、`virtualization`、`os`、`arch`、`compiler`、`harness`、`filter` | 非空字符串 |
| `bits` | 正整数 |
| `flags`、`sampling` | 非空字符串、数组或对象。`sampling` 的数组或对象也不能为空 |

```sh
python3 -B scripts/compare_benchmarks.py \
  --baseline runs/perf/A.json --result runs/perf/B.json \
  --baseline-meta runs/perf/A.meta.json --result-meta runs/perf/B.meta.json \
  --markdown runs/perf/diff.md --json runs/perf/diff.json --fail-on-regression
```

默认按墙钟时间判定，同时报告 CPU 时间。用 `--metric cpu_time` 切换主指标。
阈值见脚本 `--help`，调整参数时随报告保存。短采可省略环境文件和
`--fail-on-regression`，报告会标记环境未核实。

任一侧的采样次数少于 `--min-repetitions` 时，即使耗时持平或下降，该项也会标为
`retest`。仅生成报告时仍可查看统计结果。启用 `--fail-on-regression` 后按退出码判断结果。

| 退出码 | 含义 |
| --- | --- |
| `0` | 通过 |
| `1` | 检测到单项回退 |
| `2` | 输入、覆盖或环境校验失败，或仍有待复测项。此状态优先于 `1` |

#### 复测单项回退

即使几何均值改善，也要登记全部超线项。在同一主机上按 A/B/B/A
采样，分别对比第一对 A/B 和第二对 B/A。两对都超线且 CPU 时间同向才确认回退。
秩检验只能提示分布变化，全矩阵筛查可能误报，同进程重复也可能受布局和时间相关性影响。
未确认项保留测得范围和不确定性。

#### 定位原因

检查最终链接二进制中的热点、内联调用者和循环。记录入口及分支目标
地址对 32 取模的结果、`instructions/op` 和 `cycles/op`。

- 指令序列或辅助函数发生变化时，单独对该改动做 A/B 验证。
- 指令相同但地址变化时，对两端施加相同的链接顺序或填充扰动，也可分别试验
  `-falign-functions=32` 和 `-falign-loops=32`。前者影响函数入口与体积，
  后者还会改变循环填充和取指。记录工具链支持情况和最终地址。
  [对齐选项](https://gcc.gnu.org/onlinedocs/gcc/Optimize-Options.html)仅用于双边诊断，
  保持默认 benchmark 和 `INTERFACE` 编译选项不变。
- 若耗时随布局变化而动态工作量近似稳定，记为“布局敏感”，保留默认构建的实际代价。
  缺少计数器或复测矛盾时记为“未归因”。

## Codegen contract

在仓库根目录运行。以下命令优先使用已选择的 `CXX` 和 `BENCH_BUILD_DIR`。

```sh
output="${BENCH_BUILD_DIR:-runs/local/build-bench}/codegen"
mkdir -p "$output/tmp"
TMPDIR="$(cd "$output/tmp" && pwd)" python3 -B -m unittest discover -s tests/perf -p 'test_*.py'
bash scripts/check-codegen-contract.sh "${CXX:-c++}" "$output"
```

机器可读阈值的唯一来源是
[`tests/perf/codegen_contract.json`](../tests/perf/codegen_contract.json)，探针源码是
[`tests/perf/codegen_contract.cpp`](../tests/perf/codegen_contract.cpp)。本文不复制
指令预算，避免门禁参数与说明漂移。
`max_instruction_matches` 按架构对探针函数体内匹配正则表达式的指令计数。
例如，128 位短商探针分别限制窄除法的次数和宽除法的使用。

256/512/1024 位的三种标量加减入口各有赋值与按值返回探针，两类探针均限制
调用和回边。审查汇编时另检查标量结果是否通过栈做整对象中转。

contract 失败后应先检查生成汇编，并在同编译器上运行受影响用例的前后采样。
展开循环或消除调用可能增加静态指令数。确认实测收益并评估其他位宽和架构的
代价后，可单独调整受影响探针的预算，保留对意外调用、回边和操作数宽度的检查。

## 自动化

[`Performance` workflow](../.github/workflows/performance.yml) 在 PR 上运行现代
GCC/Clang/AppleClang codegen contract；定时和手工任务保存 gint-only、256/512-bit 三方
comparison、128-bit 除模、512-bit 热点、1024-bit parser 与定向热点的原始及规范化 JSON。
增删用例时，用对应的 `--gint_full --benchmark_list_tests` 和 workflow 中的过滤器核对
各组用例数，同步更新 `--expected-median-count`。

共享 runner 的绝对时间不阻断 PR。自动化样本用于发现趋势；真正的性能回归结论
必须回到固定主机复测。GCC 4.8.5 lane 只验证 correctness/integration，不构建
Google Benchmark，也不用于性能宣传。

### 三级覆盖和锚点

1. PR 运行确定性的 codegen contract。
2. 固定主机先窄测目标，再用 `--gint_full` 对 128/256/512/1024 位各做一次短采，
   以 `--benchmark_list_tests` 核对覆盖，超线项转入定向 ABBA。
3. 定时任务持续观察趋势。发布前或一组 hot path 重构后，用固定 harness 重编最近
   发布 tag 或上次确认的里程碑和当前头，比较相邻版本以及锚点到当前，记录共同用例、
   缺项和环境。锚点跨 PR 保持固定，以发现累积退化。长期证据需保存可重建的 commit、
   输入、参数与原始结果。

## 结果记录

性能数字随报告或发布证据保存，至少记录：

- commit、日期、机器、OS、架构和编译器完整版本；
- Google Benchmark 版本、构建选项、位宽、过滤器和全部参数；
- 每个用例的 median、重复次数和 CV；
- baseline/result 是否来自同一环境，以及 comparison 的值域定义。

不同工具链分别呈现。没有同环境前后证据时，只能描述代码形态或历史样本，不能
声称性能提升或退化。

### 取舍字段

对每项退化记录受损的主机、位宽与编译器、绝对与相对成本、收益场景、ABBA 和
汇编证据，以及接受现有实现或重新设计的理由。显著退化需由维护者明确接受，
未归因项保留待查。
