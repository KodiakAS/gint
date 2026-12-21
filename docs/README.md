# 文档导航

初次使用可从[首页的完整示例](../README.md#quick-start)开始，或直接按下面的问题查找。

## 使用 gint

| 想做什么 | 从这里开始 |
| --- | --- |
| 判断项目能否使用 gint | [编译器要求](SUPPORT.md#基础要求)和[支持平台](SUPPORT.md#平台矩阵) |
| 选择位宽，编译第一个程序 | [类型速查](../README.md#choose-a-type)、[单头接入](INTEGRATION.md#公共头文件) |
| 用 CMake 接入或启用可选功能 | [加入子项目](INTEGRATION.md#源码树消费)、[安装后使用](INTEGRATION.md#安装后消费)、[除零检查和 fmt](INTEGRATION.md#cmake-targets-与配置) |
| 确认表达式的类型和结果 | [常见边界行为](TECH_SPEC.md#常见边界行为)、[跨位宽运算](TECH_SPEC.md#跨位宽运算)、[与内建数值混算](TECH_SPEC.md#与内建数值混算) |
| 读写字符串或排查格式差异 | [解析规则](TECH_SPEC.md#字符串转换)、[负数的输出格式](TECH_SPEC.md#负数的输出格式) |
| 评估升级影响 | [变更记录](../CHANGELOG.md)、[升级指南](UPGRADING.md)、[版本策略](SUPPORT.md#0x-维护策略) |

## 维护 gint

开发流程见[贡献指南](../CONTRIBUTING.md)。AI 助手的操作范围和交付要求见 [AGENTS.md](../AGENTS.md)。

| 任务 | 先查阅 | 验证 |
| --- | --- | --- |
| 修改整数实现 | [技术规格](TECH_SPEC.md)、[源码阅读路径](INTERNALS.md#整数实现的阅读路径) | [按风险选择验证](../CONTRIBUTING.md#按风险选择验证)、[本地构建与测试](VALIDATION_ENVIRONMENTS.md#本地构建与测试) |
| 调整内部头或单头生成器 | [模块依赖](INTERNALS.md#模块角色与依赖)、[生成器约束](INTERNALS.md#生成器输入与处理契约) | [生成器检查](VALIDATION_ENVIRONMENTS.md#单头生成器) |
| 优化热路径 | [性能取舍](INTERNALS.md#性能维护)、[修改前的基线](BENCHMARKS.md#测量契约) | [代码生成检查](BENCHMARKS.md#codegen-contract)、[前后对比](BENCHMARKS.md#单项回退与布局诊断) |
| 修改 CMake 或安装规则 | [集成指南](INTEGRATION.md)、[下游构建](VALIDATION_ENVIRONMENTS.md#consumer-子构建的配置边界) | [安装清单](RELEASING.md#安装清单) |
| 准备发布 | [版本同步](RELEASING.md#版本同步) | [发布候选检查](RELEASING.md#发布候选检查) |

## 维护原则

- 一项规则只在所属文档定义；其他页面保留必要摘要和链接。
- 文档保留稳定行为、使用步骤和设计理由。参数、阈值和拒绝用例详表链接到源码或测试。
- 机器快照、性能数字和执行日志放入对应运行或发布证据，不写成长期说明。
- 行为变化更新技术规格与变更记录，需要消费者采取动作时再更新升级指南。
- 优先修改现有主题文档，不为单次任务新增长期页面。
