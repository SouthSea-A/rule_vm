# parsing 操作数解析

[模块索引](README.md)

解析将一个操作数解释成可读写的类型化视图，或者解释成删除请求。按绝对位置解析时，查找顺序为命令 owner、命令记录、操作数下标。已持有操作数时，也可以直接解析该对象。

## 结果字段

| 字段或类型 | 含义 |
|---|---|
| `operand_location {owner, command, operand}` | 操作数的绝对坐标 |
| `parsed_operand::source` | 借用原操作数 |
| `parsed_operand::access` | 字节、类型号、目标描述符、操作数的 span，或 `erase_target` |
| `parsed_operand::pointer_slot` | 指针模式借用的原始槽字节 |
| `parsed_operand::indirect` | 指针模式解出的目标描述符副本 |
| `parse_slot` | 门面层的可选解析结果，数组由调用方提供 |

## 从模式到视图

| 操作数模式 | 主要解析结果 |
|---|---|
| 立即数 `byte`、`word`、`dword`、`qword` | 1、2、4、8 字节 span |
| `self`、`var_self`、`cmd_self`（直接） | 包含原操作数的单元素 span |
| `var_tgt` / `cmd_tgt`（直接） | 借用描述符本身 |
| `var_type` / `cmd_type` | 借用对应记录中的类型值 |
| `var_val` | 借用变量内容中的字节区间 |
| `cmd_val` | 借用命令内容中的操作数区间 |
| `var_del` / `cmd_del`（直接） | 形成删除请求，由写入或释放入口处理 |
| `var_ptr` | 读取 48 字节槽，解出变量目标并读取目标字节区间 |
| `cmd_ptr` | 读取 48 字节槽，再根据解出的命令模式访问类型、操作数区间或保留槽字节 |

对于 `cmd_ptr`，内层 `cmd_type` 查询类型；`cmd_self` 使用内层 `begin` 取一个操作数，`cmd_val` 取内层 `width` 个操作数；内层 `cmd_tgt`、`cmd_ptr` 保留槽字节视图，不递归追踪。其他内层命令模式可能报告 `invalid_indirect_mode`。

## 调用入口

| 门面接口 | 对应低层入口 | 行为 |
|---|---|---|
| `parse(location)` | `parse_at` | 按绝对坐标纯解析 |
| `parse_operand(operand)` | `parse_operand` | 解析已持有的可修改操作数 |
| `parse_operands(requests, output)` | `parse_mul` | 批量纯解析并返回有效结果前缀 |
| `parse_allocated` / `sync_parse_allocated` | 同名入口 | 快照描述符、准备资源，再按位置重新解析 |
| `parse_allocated_mul` / `sync_parse_allocated_mul` | 同名入口 | 先快照全部请求，按需分配，再逐项重新解析 |

批量准备需要独立的 `preparation_slot` 与 `parse_slot` 缓冲区，两者至少能容纳全部请求。`allocation_request::allocate` 控制对应项是否准备资源。批量失败会清空本次解析输出槽，但准备阶段已经成功的资源变化可能保留；描述符快照属于调用方的工作区。

## 排查错误

`error.at` 区分 `input`、`direct`、`pointer_slot`、`indirect` 等阶段。错误可携带绝对坐标、底层 `kernel_error` 或解码错误。解析结果内部的引用和 span 仍借用内核存储；修改结构后重取视图，有助于避免使用旧地址。

源码见 [parse.h](../src/kernel/parsing/parse.h)、[parse_lookup.h](../src/kernel/parsing/parse_lookup.h)、[parse_alloc.h](../src/kernel/parsing/parse_alloc.h) 和 [parse_position.h](../src/kernel/parsing/parse_position.h)。
