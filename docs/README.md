# 内核模块详解

本目录按 [src/kernel](../src/kernel) 的实际模块组织。第一次使用可以从[项目 README](../README.md) 的快速开始和示例入手，再按这里的索引查看模块职责、接口、数据生命周期和失败行为。

## 模块索引

| 模块 | 负责的工作 | 适合查阅的内容 |
|---|---|---|
| [manager](manager.md) | 分块容器、页、顺序索引和游标 | 插入、删除、前缀和定位、`sync_*` 游标语义 |
| [resource](resource.md) | 外层资源池与所有者引用 | owner 的建立、释放、迁移与重绑定 |
| [variable](variable.md) | 变量记录和稀疏内容 | 逻辑跨度、实际分配、读写与删除 |
| [command](command.md) | 命令记录、描述符和命令视图 | 绝对命令索引、操作数视图和自修改 |
| [target_codec](target_codec.md) | 变量或命令目标描述符的固定编码 | 指针槽的 48 字节布局和校验 |
| [transformation](transformation.md) | 标量及操作数编解码 | 编码宽度、字节序和定长操作数 |
| [parsing](parsing.md) | 将操作数解析为具体访问形式 | 直接访问、间接访问、删除请求和批量准备 |
| [allocation](allocation.md) | 为操作数建立或释放资源 | 两层引用、失败回滚和同步位置 |
| [writing](writing.md) | 写入计划、转换与资源写回 | 类型组合、重叠缓冲和批量失败边界 |
| [actuator](actuator.md) | 推进解释器、管理调用栈和回调 | `begin`、`step`、`run`、`resume` |
| [rule 与 rule_kit](rule.md) | 组合程序状态、执行器和宿主接口 | 构建、运行、handler、复制与移动 |
| [serialize](serialize.md) | 持久化变量、命令和执行位置 | RVM2、CRC、文件读取与恢复 |
| [error](error.md) | 底层错误码、门面诊断和异常 | 如何定位具体失败并区分处理方式 |

## 一条指令经过哪些模块

1. 宿主用 `rule_kit` 注册 handler，并把变量和命令写入 `rule` 持有的资源池。每个 owner 下的记录分别由变量或命令管理器存放。
2. `actuator` 根据绝对 `ip` 找到命令和 handler。执行位置同时持有用于访问当前命令的派生游标。
3. handler 使用 `rule_kit_cmd_param` 按下标校验或解析操作数。解析结果可能借用命令、变量、立即数字节或指针槽；需要存储时由分配层准备。
4. 写入层按访问类型复制、转换或释放目标。运行期结构修改通过 `sync_*` 维护调用方传入的执行位置。
5. handler 返回控制结果，执行器据此推进、跳转、进入或返回调用。保存时序列化记录绝对位置，恢复时由执行器重建游标。

## 首先区分的几种坐标

| 坐标 | 所属层 | 例子 |
|---|---|---|
| 绝对资源坐标 | 资源、变量和命令 | owner 7 下的命令 12；owner 号与记录号是两级索引 |
| 操作数坐标 | 解析 | `{7, 12, 0}` 表示该命令的第一个操作数 |
| 内容偏移 | 变量和命令内容 | 变量偏移 8 表示第 8 个字节之后的起点；命令偏移 8 表示第 9 个操作数 |
| 逻辑容器位置 | manager | 按顺序访问的下标，与页号、页内位置、业务记录号分开 |
| 派生游标 | 执行器和同步接口 | 加速访问当前命令，随附属容器的结构变化维护 |

## 阅读路线

- 实现 handler 时，先读 [rule 与 rule_kit](rule.md)，再读 [parsing](parsing.md) 和 [writing](writing.md)，对照 [手工构造示例](../example/demo_manual.cpp)。
- 调试自修改时，从 [command](command.md) 的可写视图开始，结合 [allocation](allocation.md) 的两层引用与 [actuator](actuator.md) 的位置同步，对照 [自修改示例](../example/demo_self_modify.cpp)。
- 保存和恢复时，读 [serialize](serialize.md) 的状态边界，再看 [复制与移动](rule.md#复制与移动) 和 [序列化示例](../example/demo_serialize.cpp)。
- 修改容器时，从 [manager](manager.md) 的逻辑下标和游标开始，再读 [variable](variable.md)、[command](command.md) 与 [resource](resource.md)。
