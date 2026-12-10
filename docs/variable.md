# variable 变量与稀疏存储

[模块索引](README.md)

变量由资源 owner 和变量记录索引定位。`variable_manager` 按记录索引维护 `var_sgl`；记录保存索引、类型、引用计数与 `var_content`。底层模板按元素计量，门面的变量元素为 `std::byte`，因此其坐标和宽度均按字节。

## 记录和内容

| 层次 | 类型 | 职责 |
|---|---|---|
| 变量表 | `variable_manager` | 变量索引查找、新建和删除、记录引用 |
| 变量记录 | `var_sgl` | 记录自身的 `index`、`type`、`ref` 和内容 |
| 稀疏内容 | `var_content` | 管理按起点排序的内容块 |
| 单块 | `var_block` | 起点及实际存储的元素向量 |

例如仅写入 `[4, 6)` 和 `[10, 13)` 后，`size()` 为 13，`allocated_size()` 为 5。中间空洞仍然存在；普通 `read()` 无法借出跨空洞的连续 span。`capacity()` 统计各数据块的容量，可能大于已占用的元素数。

## 变量表接口

| 接口 | 行为 |
|---|---|
| `add_set(index, type, pos, input, increase, dense)` | 用 span 写入，或按宽度准备一段存储；找不到记录时创建 |
| `read(index, begin, width)` | 借用指定变量的一段内容 |
| `get(index)` / `get_it(index)` | 查找完整记录或其迭代器 |
| `get_ref(index)` / `get_ref_total()` | 查询单条记录的引用计数或全表累计引用 |
| `del(index)` / `del_it(where)` | 减少记录引用，归零时移除记录 |
| `del(index, pos, width, full)` | 删除内容区间；满足 `full` 对应的整条记录释放条件时删除记录 |
| `sync_add_set` / `sync_del` / `sync_del_it` | 在结构修改时维护指定变量记录游标 |
| `restore_var(index, type, ref)` | 按存档元数据恢复记录，由反序列化继续恢复块 |

## 内容接口与访问边界

| 接口 | 行为 |
|---|---|
| `read(pos, width)` | 借用一个已存在的连续区间 |
| `ensure(pos, width)` | 准备区间并借出可写 span；可能合并或扩展数据块 |
| `ensure_dense(width)` | 准备从零开始的连续前缀 |
| `write(pos, source, dense = false)` | 写入指定区间，按需扩展；`dense` 要求连续前缀 |
| `del(pos, width)` | 删除区间，区间之后的数据位置向前移动 |
| `get()` | 取得从零开始的单个连续块的内容引用 |
| `get_blocks()` | 借用只读块序列，用于遍历或保存稀疏结构 |
| `restore_block` / `restore_block_create` / `restore_block_empty` | 分别恢复现有数据、准备供流直接填充的非空块、恢复零长度块标记 |

`get()` 适合采用 dense 存储的上层用途。`size()` 表示逻辑末尾，`empty()` 判断是否没有记录任何块；当存档包含零长度块标记时，两者需要分别判断。块合并、删除、扩容和状态转移都可能使旧内容视图失效。

## 源码

- [var.h](../src/kernel/variable/var.h) 管理索引、记录引用和恢复入口。
- [var_cont.h](../src/kernel/variable/var_cont.h) 实现稀疏块读写、移动与分配策略。
- [var_data_def.h](../src/kernel/variable/var_data_def.h) 定义变量记录和结果类型。
