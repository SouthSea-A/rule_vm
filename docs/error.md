# error 错误与执行诊断

[模块索引](README.md)

内核用类型化结果报告可检查的失败。各模块保留自己的错误上下文，门面通过 `rule_vm::error` 汇总。执行失败、handler 的业务错误与 C++ 异常有对应的处理入口。

## 错误如何传递

| 来源 | 载体 | 可读取的信息 |
|---|---|---|
| 容器、变量、命令、资源及序列化 | `kernel_error` | 具体模块和操作的错误枚举值 |
| 纯解析 | `parse_error` | 失败阶段、操作数坐标、底层错误或 codec 原因 |
| 分配式解析 | `preparation_error` | 解析或分配原因，以及关联的操作数位置 |
| 分配与释放 | `allocation_error` | 动作、阶段、目标副本和可选底层错误 |
| 写入与转换 | `write_error` / `resource_write_error` / `transform_error` | 写入阶段信息、失败元素或请求下标，或被包裹的错误 |
| 门面校验 | `check_error` | `check_code`、期望值和实际值 |
| 执行器 | `execution_error` | 错误类别、当前执行位置及可选的资源错误 |
| 内部异常 | `kernel_error_throw` | `error_code` 与 `error_msg` |

`rule_vm::result<T>` 为 `std::expected<T, rule_vm::error>`。`error.cause` 是变体，`error.source` 可携带附加操作数坐标。有些诊断的坐标或底层原因位于变体内部；排查时同时检查外层字段和内层类型。

## 宿主与 handler 的处理入口

| 入口 | 适用场景 |
|---|---|
| 检查 `result.has_value()` 或将结果转为布尔值 | 构建、校验、解析、写入、复制移动和保存加载 |
| `call.fail(result.error())` | 在 handler 中回传结构化失败 |
| `on_interrupt(call, result, ended)` | 观察或修改 handler 返回的控制结果，决定是否结束 |
| `on_error(machine, position, error, cause, ended)` | 处理执行器定位、资源和定义表错误 |
| `catch (const kernel_error_throw& error)` | 捕获内核抛出的异常并读取错误码和文本 |
| `catch (const std::exception& error)` | 捕获标准库异常，例如宿主所遇到的分配或流异常 |

`kernel_error_throw` 需要单独捕获。其文本沿用内核的模块、类型和函数定位字段，末段说明触发原因。程序分支和测试宜使用错误码，日志再使用文本。门面的 `run` 会调用配置的执行诊断回调，异常仍由宿主调用处处理。

## 排查顺序

1. 先确认失败来自返回值、handler 中断结果，还是执行器 `on_error`。
2. 记录绝对指令位置；涉及操作数时加上操作数下标。写入批次同时记录失败请求下标。
3. 按 [parsing](parsing.md)、[allocation](allocation.md) 或 [writing](writing.md) 的阶段判断找不到资源、缓冲不足还是变更失败。准备或写入批次失败后，先前成功项可能保留。
4. 如果遇到内部异常，保留错误码和异常文本，并依据出错入口的回滚语义处理该实例。

错误与异常定义见 [error_code.h](../src/kernel/error/error_code.h)，门面错误组合见 [rule_data_def.h](../src/kernel/rule/rule_data_def.h)，校验诊断见 [rule_check_data_def.h](../src/kernel/rule/rule_check_data_def.h)。端到端的文本和执行错误演示见 [demo_error.cpp](../example/demo_error.cpp)。
