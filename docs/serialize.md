# serialize 状态保存和恢复

[模块索引](README.md)

该模块将变量池、命令池、调用栈和指定的绝对 ip 写入 RVM2 格式。宿主在加载前注册存档依赖的指令类型，并重新提供用户对象和业务回调。保存只需要绝对位置，游标由加载后的执行器重新定位。

## 门面接口

| 接口 | 返回 | 注意事项 |
|---|---|---|
| `save(ip, version, output)` | `result<void>` | 输出流需要支持定位和回填头部 |
| `save_file(ip, version, path)` | `result<void>` | 直接写入目标文件，按截断方式打开已有普通文件 |
| `load(input, version)` | `result<ip_type>` | 成功后替换程序状态，返回存档位置 |
| `load_file(path, version)` | `result<ip_type>` | 文件入口还检查文件类型与文件大小上限 |

`version` 是应用管理的 64 位版本号，用于区分业务指令及数据解释协议。存档使用固定格式标志及布局字段作另一层校验。

## 固定头部

| 偏移 | 字节数 | 字段 |
|---:|---:|---|
| 0 | 8 | 应用版本 |
| 8 | 4 | `0x52564D32`，对应 RVM2 |
| 12 | 4 | 头部长度 48 |
| 16 | 20 | 操作数、立即数、变量目标、命令目标和变量基元的五个布局值 |
| 36 | 8 | 载荷实际字节数 |
| 44 | 4 | 载荷 CRC32 |

结构字段按大端顺序保存。写入先放临时文件头，再依次写变量、命令与栈，最后根据流计数和 CRC 回填文件头。载荷中的操作数在存档里使用 1 字节标签加对应目标载荷，与 [transformation](transformation.md) 的固定 56 字节操作数表示分别使用。

## 载荷结构

| 段 | 主要内容 |
|---|---|
| 变量段 | owner 数量及各 owner 的引用和记录数；变量索引、类型、引用与块数；各块起点、长度和字节内容 |
| 命令段 | owner 数量及引用；命令索引、类型、引用与操作数数量；带标签的操作数 |
| 栈和当前 ip | 栈帧数，每帧的 owner 与命令索引，以及当前指定的 owner 与命令索引 |

稀疏区间通过块的起点和长度重建，零长度块也可写入存档。读入时检查数量上限、截断、命令定义是否存在、载荷长度和 CRC 等条件。CRC 用于发现损坏；宿主对外部来源的数据还需制定自己的信任和输入边界。

## 恢复步骤

1. 创建目标门面，绑定宿主并注册所需定义。
2. 调用 `load` 或 `load_file`，先检查结果。门面读入准备状态，通过全部检查后再提交。
3. 使用成功返回的绝对 ip 设置全新的 `position_type`，调用 `resume(position)`。
4. 如果要恢复嵌套调用，保持已恢复的调用栈。默认的 `run(ip)` 会清栈。

低层 `deserialize_state` 直接处理调用方提供的容器，适合由调用方管理临时状态。低层文件读取失败时可能清空它收到的暂存容器。门面为这两条路径准备独立的程序状态，因此加载失败时原状态仍可继续使用。

## 源码和示例

- [serialize_rule.h](../src/kernel/serialize/serialize_rule.h) 组合各段及头部校验。
- [serialize_header.h](../src/kernel/serialize/serialize_header.h) 处理格式头，[serialize_io.h](../src/kernel/serialize/serialize_io.h) 处理流读写与 CRC。
- [serialize_var.h](../src/kernel/serialize/serialize_var.h)、[serialize_cmd.h](../src/kernel/serialize/serialize_cmd.h) 和 [serialize_stack.h](../src/kernel/serialize/serialize_stack.h) 负责各段。
- [serialize_file.h](../src/kernel/serialize/serialize_file.h) 提供文件入口；[demo_serialize.cpp](../example/demo_serialize.cpp) 演示单步后保存和恢复。
