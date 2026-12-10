# writing 写入、转换与删除

[模块索引](README.md)

写入模块接收由解析得到的访问视图。在写入之前先确定操作类型，计算元素数量、读写字节数和编码宽度。资源适配层另外负责执行删除请求以及按绝对坐标处理批次。

## 写入计划

| 目标 | 源 | 结果 |
|---|---|---|
| 相同元素类型的 span | 同类型 span | 复制；源至少要覆盖目标元素数 |
| 字节 span | 可编码类型的 span | 编码到目标 |
| 可解码类型的 span | 字节 span | 解码后写入目标 |
| 其他类型组合 | 任意 | 返回 `type_mismatch` |
| `erase_target` | 可省略源解析的删除场景 | 归一化描述符后交给资源释放 |

计划以 `write_plan` 保存 `action`、`elements`、`source_bytes`、`target_bytes` 和 `encoded_width`。长度或乘法越界会在数据操作前报告。相同类型的可平凡复制元素可用重叠安全的复制；需要方向控制的元素沿安全方向赋值。

## 重叠转换与 scratch

重叠的编解码要求调用方提供与源和目标均不重叠的临时字节区间。编码要求至少 `target_bytes`，解码要求至少 `source_bytes`；不重叠时通常可以省略 `scratch`。编码或解码验证失败时，纯转换路径保留目标内容。失败诊断给出缺少的容量、失败元素的下标或底层转换错误。

## 接口层次

| 接口 | 作用 |
|---|---|
| `plan_write<target_type, source_type>(target_count, source_count)` | 生成计划，供类型、长度和编码规则判断 |
| `write_span` / `write_views` / `write_access` | 向类型化区间或访问视图执行纯写入 |
| `write_parsed` / `erase` | 写回已解析操作数，或执行删除请求 |
| `write_mul` | 按请求逐项解析、执行并返回完成项数 |
| `sync_write_parsed` / `sync_erase` / `sync_write_mul` | 在资源写入过程中维护传入的游标或执行位置 |

门面上的 `write` 和 `sync_write` 对应低层的 `write_parsed` 和 `sync_write_parsed`。handler 的 `call.write`、`call.erase` 和 `call.write_mul` 会传入当前执行位置。

## 批量与删除语义

批次每项先解析目标。目标是删除请求时直接处理目标；其余请求再解析源并写入。每次重新定位绝对坐标，避免复用前一项结构修改前的借用视图。首个失败停止批次，已完成项保留；`resource_error::request` 记录失败请求下标。

命令删除描述符的 `width == 0` 按整条记录释放，非零宽度按操作数区间处理；变量删除交给变量释放路径。单项 `write_report` 通过 `erased` 区分实际删除请求和普通写入计划。

源码见 [write_plan.h](../src/kernel/writing/write_plan.h)、[write_transfer.h](../src/kernel/writing/write_transfer.h)、[write_resource.h](../src/kernel/writing/write_resource.h) 和 [write_position.h](../src/kernel/writing/write_position.h)。
