# allocation 资源准备与释放

[模块索引](README.md)

分配层把变量或命令描述符转换为一次资源操作。它协调外层 owner 和内部记录，按目标模式决定需要准备的宽度，以及需要修改变量池还是命令池。

## 模式与准备动作

| 模式 | 分配时的动作 |
|---|---|
| `var_val` | 在变量池中准备描述符指明的字节区间 |
| `var_ptr` | 准备保存变量目标描述符的 48 字节槽 |
| `cmd_val` | 在命令池中准备指定数量的操作数 |
| `cmd_ptr` | 在变量池中准备保存命令目标描述符的 48 字节槽 |
| `var_type`、`var_self`、`var_tgt`、`cmd_type`、`cmd_self`、`cmd_tgt` | 准备操作直接成功，当前模式无需在分配层建立存储 |
| 删除模式或无效模式 | 按入口语义返回目标错误；解析得到的删除请求经写入层归一化后再释放 |

释放 `cmd_tgt` 时按命令记录处理；释放 `cmd_val` 时可以针对命令内容区间。释放路径依模式决定操作记录引用或内容区间。指针模式准备或释放的是变量中的指针槽所属记录，而不是描述符指向的第二级运行时目标。

## 入口

| 门面接口 | 低层接口 | 行为 |
|---|---|---|
| `allocate(target, increase_owner = true, increase_record = true)` | `alloc_rc` | 准备资源；两个开关分别控制已有 owner 和记录的引用增加 |
| `release(target)` | `dealloc_rc` | 根据描述符释放 |
| `sync_allocate` | `sync_alloc_rc` | 准备资源并维护传入游标或执行位置 |
| `sync_release` | `sync_dealloc_rc` | 释放资源并维护传入游标或执行位置 |

新建 owner 或记录仍从初始引用 1 开始。若同一条指令反复确保相同资源存在，可以传入 `false, false` 避免给已有记录重复计数。示例处理自动分配时还检查既有类型，避免业务标签被后续准备覆盖。

## 提交、回滚和游标

1. 校验目标模式、坐标、索引保留值和宽度范围。
2. 获取或创建 owner，再准备内部记录。若记录准备返回失败，撤销本次创建或增加的外层引用。
3. 释放完成后按具体路径维护外层引用。内部回滚或资源释放无法恢复时可能抛出 `kernel_error_throw`。
4. 执行位置重载要求位置已解析。传入位置在 `set_ip` 后仍待重定位时，返回 `stage::cursor`；同步入口会根据 owner 是否存在重新取得命令管理器或使游标无效。

`rule_alloc::error` 保存 `action`、`phase`、目标副本 `request` 和可选的底层 `cause`。多项准备由 [parsing](parsing.md) 编排，单项的回滚规则不覆盖整批已经成功的记录。

源码见 [alloc.h](../src/kernel/allocation/alloc.h)、[alloc_position.h](../src/kernel/allocation/alloc_position.h) 和 [alloc_data_def.h](../src/kernel/allocation/alloc_data_def.h)。
