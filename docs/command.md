# command 命令和操作数

[模块索引](README.md)

命令由 `(owner, command_index)` 绝对定位。命令记录保存类型标签和操作数内容。类型标签是执行器查找 handler 的键，业务层决定该编号代表什么指令。

## 命令和操作数的表示

| 对象 | 内容 | 说明 |
|---|---|---|
| `cmd_single` / `rule_vm::command_view` | `index`、类型引用 `type`、`std::span<cmd_op_single> content` | 可写借用视图，可通过 `type.get()` 修改命令类型 |
| `cmd_op_single` / `rule_vm::operand` | 立即数、变量目标或命令目标的 variant | 具体访问方式由 [parsing](parsing.md) 决定 |
| `imm_target` | `type` 和固定 8 字节的 `data` | 解析时按立即数形式暴露有效字节或整个操作数 |
| `var_target` / `cmd_target` | `handle_type`、`ownership`、`index`、`type`、`begin`、`width` | 可作为实际定位参数，也可作为待复制或编解码的数据 |

普通命令记录的 `begin/width` 以操作数为单位。`cmd_ptr` 中的外层坐标指向变量指针槽，此时外层 `begin` 是字节偏移；解码出的内层命令描述符再按它的模式解释。

## 管理器接口

| 接口 | 行为 |
|---|---|
| `add_set(index, type, begin, operands, increase)` | 创建或更新命令，写入给定操作数 span |
| `add_set(index, type, begin, width, increase)` | 按操作数数量准备命令内容；部分重载输出 `inserted` |
| `get(index)` / `get_it(index)` | 获取可写命令视图或用于形成该视图的迭代器 |
| `get_ref(index)` / `get_op_size(index)` / `get_ref_total()` | 查询记录引用、操作数数量或累计引用 |
| `del(index)` / `del_it(position)` | 减少引用，必要时删除记录 |
| `del(index, begin, width, full = false)` | 按操作数区间删除内容 |
| `sync_add_set` / `sync_del` / `sync_del_it` | 操作记录并维护传入的命令游标 |
| `is_valid(position)` / `rebind(position)` | 检查迭代器归属有效性，或重绑底层存储游标 |

命令内容借用 dense 的操作数存储。命令迭代器解引用产生 `cmd_single` 视图，复制视图不会复制操作数；其引用与 span 仍然指向命令存储。常量管理器可查询元信息，读取可写命令视图使用非 const 管理器。

## 自修改时的做法

1. 保存需要的绝对坐标，按需快照后续仍要使用的描述符。
2. 运行期通过 handler 的资源准备、写入和删除接口更新结构，或直接使用接收外部位置的 `sync_*`。
3. 在变更可能影响目标存储时重新定位命令并取新的视图。更换命令类型后，后续查找使用新的标签。

源码见 [cmd.h](../src/kernel/command/cmd.h)、[cmd_data_def.h](../src/kernel/command/cmd_data_def.h)、[cmd_iterator.h](../src/kernel/command/cmd_iterator.h) 和 [cmd_view.h](../src/kernel/command/cmd_view.h)。运行期用法见 [自修改示例](../example/demo_self_modify.cpp)。
