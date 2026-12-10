# manager 分块容器

[模块索引](README.md)

`manager<type_t, MAX, allocator_manager>` 为变量、命令及资源记录提供按逻辑顺序访问的底层容器。每个块由至多两个容量为 `MAX / 2` 的页组成，`MAX` 必须为偶数。容器负责元素和分块结构；业务索引由上层记录保存。

## 数据结构

| 文件 | 内容 | 作用 |
|---|---|---|
| [manager.h](../src/kernel/manager/manager.h) | `manager` | 管理块链，完成查找、插入、删除、分裂与整理 |
| [page.h](../src/kernel/manager/page.h) | `page` | 管理一页内的元素、空闲位置和元素链 |
| [cache_mapping.h](../src/kernel/manager/cache_mapping.h) | `cache_mapping` | 在顺序位置和存储位置之间映射 |
| [cache_prefix_mapping.h](../src/kernel/manager/cache_prefix_mapping.h) | `cache_prefix_mapping` | 用带子树数量与前缀和的树管理块长度，按全局顺序查找所在块 |
| [manager_iterator.h](../src/kernel/manager/manager_iterator.h) | `manager_iterator_x` | 记录所属容器、全局顺序、块号和块内顺序 |

## 从下标找到元素

全局顺序下标先映射到某个块的累计长度区间，再减去该块之前的长度，得到块内顺序。页内缓存将这个顺序映射到实际位置。因此，页面内部可以复用空位或整理元素，同时继续按逻辑顺序读取。

| 接口 | 成功结果 | 用途 |
|---|---|---|
| `at(order)` / `operator[](order)` | 元素引用的 `std::expected` | 按全局顺序访问；常量重载返回常量引用 |
| `front()` / `back()` | 元素引用的 `std::expected` | 访问首尾；空容器返回错误 |
| `insert(position, values...)` | 插入后的迭代器 | 按正向或反向位置插入 |
| `emplace(position, values...)` / `emplace_back(values...)` | 新元素引用 | 原位构造或尾部构造 |
| `erase(position)` / `pop_back()` | 成功或 `kernel_error` | 删除指定位置或尾元素 |
| `get_prefix_before_pos(pos)` | 指定块位置前的前缀和 | 等于节点数时返回总和 |
| `locate_by_index(index, pos)` | 块键和起始前缀和 | 可选输出块在树里的顺序位置 |

## 同步游标

| 接口 | 游标变化 |
|---|---|
| `sync_insert` / `sync_emplace` | 更新传入游标的坐标，使其仍指向原有元素 |
| `sync_erase` / `sync_pop_back` | 删除游标前的元素时调整顺序；删除游标所指元素时移向后继或 `end()` |
| `sync_push_back` / `sync_emplace_back` | 追加时已有游标坐标无需更改 |
| `sync_clear` | 将属于本容器的传入游标设为结束位置 |
| `sync_shrink_to_fit` | 整理内部页空间，传入游标的逻辑坐标无需改写 |

以逻辑序列 `[A, B, C]` 为例，若游标指向 `B`，在 `A` 前插入 `X` 后它仍指向 `B`，但全局顺序变为 2。若接下来删除 `B`，游标改指 `C`。作为同步参数传入的是正向游标；支持反向的操作位置可以另用反向迭代器。

## 使用注意事项

- 同步接口维护调用时传入的那一个游标。其他迭代器、元素引用和 span 根据存储变化按需重取。
- 容器移植或交换之后，业务层应重新核实迭代器所属的容器。保留绝对业务索引通常更合适。
- 正常边界或分配失败通过 `kernel_error` 报告；不能完成内部回滚时可能抛出 `kernel_error_throw`。处理方式见 [error](error.md)。
