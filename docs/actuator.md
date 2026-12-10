# actuator 执行器与调用栈

[模块索引](README.md)

`actuator` 借用命令资源池、调用栈、指令定义表、回调集合和宿主指针。门面在构造时建立该绑定，后续执行复用同一实例。低层调用方可以单独组装这些依赖。

## 绝对位置与缓存位置

| 类型或方法 | 用途 |
|---|---|
| `act_cmd_ip` / `instruction_pointer` | 按值保存命令 owner 和记录索引 |
| `act_position` / `execution_position` | 在绝对位置外保存命令管理器指针、命令游标和待重定位标记 |
| `position.set_ip(ip)` | 设置新绝对位置并标记为待重定位 |
| `position.get_ip()` / `get_cmd_it()` | 读绝对位置或访问派生游标 |
| `position.is_dirty()` | 判断位置是否仍需由执行器解析 |

迭代器依附于原容器。暂停、保存或移动状态时保存绝对 ip，在目标实例建立新的 position；运行期修改原实例的命令结构则使用接收位置的同步接口。

## 执行入口

| 底层接口 | 行为 |
|---|---|
| `begin(position, ip, clear_stack, ended)` | 可选清栈，定位起始命令；定位失败走执行错误回调 |
| `step(position, ended)` | 推进一次执行步骤；一次步骤有可能只处理位置重定位 |
| `run(position, ip, clear_stack = true)` | 初始化后循环调用 step 直至结束 |
| `resume(position)` | 从 position 的绝对 ip 重新定位并执行，保留调用栈 |
| `rebind(commands, stack, definitions, callbacks, outer)` | 改为借用另一组对象，供独立组装或门面转移状态时使用 |

低层 `begin` 的 `clear_stack` 在 `ended` 之前；[门面](rule.md) 的顺序是 `begin(position, ip, ended, clear_stack = true)`。

## 单步和控制结果

普通步骤先确认命令位置并查找 handler，交给 hook 检查；hook 执行后重新确认位置和 handler 定义，再运行当前 handler，最后经中断回调解释控制结果。

| 结果 | 执行行为 |
|---|---|
| `next`，没有目标 | 正常推进到同 owner 下的后继；到达末尾时尝试返回调用者 |
| `next`，带目标 | 跳转到指定绝对位置 |
| `invoke`，带目标 | 目标定位成功后，将当前调用点入栈 |
| `invoke`，没有目标 | 按顺序推进 |
| `invoke_end` | 从栈弹出调用点并查找其后继；栈空时结束 |
| `exit` | 结束本轮执行 |
| `error` | 交给中断回调处理；门面默认结束 |

hook 可返回 `pass`、`ip_change` 或 `exit`。成功的重定位和跳转后目标 handler 的执行可以落在不同的 `step`。独立使用执行器时，回调类型约束和数据对象见 [act_concept.h](../src/kernel/actuator/act_concept.h) 和 [act_data_def.h](../src/kernel/actuator/act_data_def.h)；执行代码见 [act.h](../src/kernel/actuator/act.h)。

## 与其他模块的边界

- handler 对指令类型和业务规则负责；执行器使用类型编号查表。
- 位置查找和定义表错误交给执行诊断回调，handler 的计算失败通常用自己的结果诊断返回。两类错误的使用方式见 [error](error.md)。
- 持久化格式见 [serialize](serialize.md)。栈保存的是绝对调用点，不保存命令指针。
