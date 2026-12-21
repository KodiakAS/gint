# 贡献指南

## 开发步骤

1. 从[文档导航](docs/README.md)查阅相关契约。保留工作区中与本次任务无关的改动。
2. 修复缺陷时先保留最小复现，加入能在旧实现上失败的回归测试。
   修改热路径前先按[基准测试](docs/BENCHMARKS.md#测量契约)采集基线。
3. 在 `src/gint/` 修改实现。格式化源码后运行 `make amalgamate` 重新生成 `include/gint/gint.h`。
   新增或移动内部头时，检查[模块依赖](docs/INTERNALS.md#模块角色与依赖)和[生成器约束](docs/INTERNALS.md#生成器输入与处理契约)。
4. 按下表验证改动。用户可见的变化同步更新相关文档和[变更记录](CHANGELOG.md)。
   如需用户调整代码或配置，补充[升级说明](docs/UPGRADING.md)。

运行主测试需要 CMake、兼容 C++11 的 GoogleTest 和 `fmt`，以及 Python 3.5+。
依赖已就绪时，可直接按[本地构建与测试](docs/VALIDATION_ENVIRONMENTS.md#本地构建与测试)运行。
将产物放在 `runs/<scope>/` 下，不同系统、架构或编译器各用独立构建目录。

## 按风险选择验证

所有变更都运行 `git diff --check`。按最终差异选择所有适用行，同一环境、同一份改动的相同检查只需执行一次。

| 变更 | 必需验证 |
| --- | --- |
| 仅文档 | 核对相对链接、章节锚点、路径和命令。修改可运行示例时验证示例，无需运行完整测试 |
| C++ | 按 `.clang-format` 格式化改动的源码，跳过生成头。先跑针对性测试，再运行 `make test` |
| 内部头 | `make internal-headers-check amalgamate-check` |
| 单头生成器 | [生成器单元测试](docs/VALIDATION_ENVIRONMENTS.md#单头生成器)、`make amalgamate-check` 和内部图与生成头的编译等价性测试 |
| 公共头内容变化（含重新生成）、CMake 或安装 | C++11 `-Wall -Wextra -Werror`、单头独立及重复包含、下游项目与安装包测试、[精确安装清单](docs/RELEASING.md#安装清单)。另用 CMake 3.13 验证最低版本 |
| 解析、除法、移位、浮点或有符号数边界（如符号扩展、最小值取负） | 在主测试外运行 [sanitizer 和独立差分测试](docs/VALIDATION_ENVIRONMENTS.md#数值边界验证)。当模糊测试入口能触达改动路径时，另跑 `scripts/run-fuzz.sh` |
| 热路径 | 在受影响架构上通过 [codegen contract](docs/BENCHMARKS.md#codegen-contract)，按[基准测试](docs/BENCHMARKS.md)在同一环境串行测量改动前后的性能 |
| 性能工具 | [Python 测试和代码生成检查](docs/BENCHMARKS.md#codegen-contract) |
| Shell | `bash -n`，可用时运行 `shellcheck` |
| GitHub Actions | 可用时运行 `actionlint`，并执行对应的冒烟测试 |

例如，修改除法内核并更新分发头时，适用 C++、内部头、公共头和数值边界四行。
若改动涉及热路径，还需在修改前测基线。

默认顶层配置的 `make test` 已覆盖编译等价性、头文件、下游项目、安装包和安装清单。
复用构建目录时，确认编译器正确且 `GINT_INSTALL=ON`，否则可能漏掉安装包测试。
检查范围见 [CMakeLists.txt](CMakeLists.txt) 和 [tests/cmake/](tests/cmake/)。
CMake 3.13 的检查步骤见 [CI](.github/workflows/ci.yml) 中的 `package contract (CMake 3.13)`。

跨平台改动和发布候选按[支持策略](docs/SUPPORT.md)和[发布流程](docs/RELEASING.md)扩展验证范围。
各环境单独报告结果，结论仅适用于实测组合。

## 测试职责与诊断

- 单元测试覆盖公共 API、类型分派、边界和具体回归。性能路径的随机样本集中在受影响位宽，其他位宽仍保留进位、借位与回绕用例。
- 系统性扫描由差分测试统一执行，包括除法的 limb 数和归一化移位。使用[独立参考算法](tests/differential/oracle.h)，避免在单元测试里重复实现。
- 循环用例失败时，按需输出位宽、符号、标量类型、样本和输入。差分测试还需输出种子和用例位置，以便复现。
- 精简重复样本时，保留各平台、Release、sanitizer、下游项目、安装包和生成头检查。

## Pull request

- 每个 PR 只处理一个主题。使用[对应模板](.github/PULL_REQUEST_TEMPLATE/)，通过 API 或 CLI 创建时也要套用模板并核对最终标题和正文。
- 标题以 `feat:`、`fix:`、`perf:`、`refactor:`、`docs:` 或 `break:` 开头，不添加 `[codex]`、`AI` 等标记。
- 正文说明问题、改动后的行为和验证结果。按需说明风险和迁移步骤，省略本地文件路径和执行流水账。
- 准备期间保持草稿状态。本地验证完成后标记为 Ready，触发自动评审。
- 合并前确认 CI 和评审通过，且本地提交、远端 PR 的最新提交与验证对象一致。
