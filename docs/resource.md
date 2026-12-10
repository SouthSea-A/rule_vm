# resource 资源池

[模块索引](README.md)

`resource<type_t>` 管理外层资源索引 owner。在 VM 中，一个变量 owner 持有一个 `variable_manager`，一个命令 owner 持有一个 `command_manager`。通过两级索引，可以区分不同 owner 中编号相同的记录。

## 数据结构

| 对象 | 字段或含义 |
|---|---|
| `rc_sgl<type_t>` | `index` 为 owner 编号，`ref` 为 owner 引用计数，`content` 为相应管理器 |
| `rc_variable` | 内容为变量管理器的资源池 |
| `rc_command` | 内容为命令管理器的资源池 |
| `rc_res_inst_ref<T>` | 外层资源的可写引用，失败为 `kernel_error` |

例如 `get(7)` 获取的是 owner 7 的资源。若想读取其中的命令 12，还须调用对应 `content.get(12)`。门面 `get_command(7, 12)` 组合了这两步。

## 公开接口

| 接口 | 行为 |
|---|---|
| `get(index)` | 查找 owner，常量重载返回常量资源引用 |
| `add(index, increase = true)` | 创建 owner，或在已有 owner 上按需递增引用 |
| `add(index, increase, created)` | 额外通过 `created` 报告本次是否建立 owner |
| `destroy(index)` / `destroy_it(it)` | 减少 owner 引用；归零时摘除资源及其内容 |
| `sync_add(index, increase, cursor_owner, cursor)` | 添加资源后，按 `cursor_owner` 查找管理器并重新绑定传入游标 |
| `sync_destroy(index, cursor_owner, cursor)` | 删除资源后尝试重绑；游标所属 owner 消失时使游标无效 |
| `size()` / `empty()` / `begin()` / `end()` | 查询或遍历 owner 记录 |
| `clear()` / `shrink_to_fit()` | 清理全部资源或整理资源容器 |

## 两级引用

新 owner 的初始引用为 1。已有 owner 是否递增由 `increase` 决定。记录内部还有独立的记录引用，`resource::add` 只处理外层引用。例如同一 owner 下为两条命令准备记录时，是否重复增加外层引用以及是否增加已有记录引用，应由 [allocation](allocation.md) 或宿主明确指定。

存在的 owner 也可以暂时没有业务记录。反过来，owner 引用归零被删除时，该 owner 中的管理器及其记录随之销毁。运行时先保存绝对坐标，在需要时从池中重新获取借用的管理器、记录或内容视图。

## 源码

- [rc.h](../src/kernel/resource/rc.h) 实现查找、引用、删除和同步。
- [rc_data_def.h](../src/kernel/resource/rc_data_def.h) 定义资源记录与结果类型。
- [manager](manager.md) 解释资源池共用的底层存储与迭代器。
