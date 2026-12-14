# 贡献指南

## 开发步骤

1. 从[文档导航](docs/README.md)查阅相关契约。保留工作区中与本次任务无关的改动。
2. 修改热路径前先按[基准测试](docs/BENCHMARKS.md)采集基线。
3. 在 `src/gint/` 修改实现，运行 `make amalgamate` 重新生成 `include/gint/gint.h`。
   新增或移动内部头时，检查[模块依赖](docs/INTERNALS.md#模块角色与依赖)和[生成器约束](docs/INTERNALS.md#生成器输入与处理契约)。
4. 按下表验证改动。用户可见的变化同步更新相关文档和[变更记录](CHANGELOG.md)。
   如需用户调整代码或配置，补充[升级说明](docs/UPGRADING.md)。

测试需要 CMake、GoogleTest、`fmt` 和 Python 3.5+。按[验证环境](docs/VALIDATION_ENVIRONMENTS.md)准备依赖。
构建、依赖、缓存和日志放在 `runs/<scope>/` 下。不同系统、架构或编译器各用独立构建目录。

## 按风险选择验证

所有变更都运行 `git diff --check`。同时符合多行时，执行各行要求的检查。

| 变更 | 必需验证 |
| --- | --- |
| 仅文档 | 核对相对链接、路径和命令，无需运行完整测试 |
| C++ | 用仓库的 `.clang-format` 格式化改动。先跑针对性测试，再运行 `make test`。修复缺陷时先保留最小复现，加入旧实现会失败的回归测试 |
| 内部头 | `make internal-headers-check amalgamate-check` |
| 公共头、CMake 或安装 | C++11 `-Wall -Wextra -Werror`、单头独立及重复包含、下游项目与安装包测试、精确安装清单。另用 CMake 3.13 验证最低版本 |
| 解析、除法、移位、浮点或有符号数边界 | 在主测试外运行 sanitizer 和独立差分测试，适用时运行 `scripts/run-fuzz.sh` |
| 热路径 | 在受影响架构上通过 [codegen contract](docs/BENCHMARKS.md#codegen-contract)，按[基准测试](docs/BENCHMARKS.md)在同一环境串行测量改动前后的性能 |
| 性能工具 | [Python 测试和代码生成检查](docs/BENCHMARKS.md#codegen-contract) |
| Shell | `bash -n`，可用时运行 `shellcheck` |
| GitHub Actions | 可用时运行 `actionlint`，并执行对应的冒烟测试 |

`make test` 包含头文件、下游项目、安装包和安装清单检查，具体见
[CMakeLists.txt](CMakeLists.txt) 和 [tests/cmake/](tests/cmake/)。
单独运行确定性差分测试可用以下命令。

```sh
CXX=c++ GINT_DIFFERENTIAL_BUILD_DIR=runs/local/differential \
  scripts/run-differential.sh
```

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
