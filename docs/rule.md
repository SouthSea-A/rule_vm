# rule 与 rule_kit 状态和公开门面

[模块索引](README.md)

对外入口为 [rule_kit.h](../src/rule_kit.h)。`rule<allocator_t>` 持有变量池、命令池和调用栈；`rule_kit<user_t, allocator_t>` 在其上绑定宿主用户对象、指令定义表、回调和执行器。`rule_kit_cmd_param` 表示一个 handler 或回调期间使用的上下文。

## 宿主侧接口

| 场景 | 入口 | 参数或结果 |
|---|---|---|
| 绑定宿主 | `rule_kit(user, allocator = {})` | `user` 必须比门面存活更久；分配器在最后 |
| 构建程序 | `add_variable` / `add_command` | 传入 owner、记录索引及数据 span |
| 查询 | `get_variable` / `get_command` / `get_stack_view` | 返回借用视图，容器结构变化后重新取得 |
| 访问状态和配置 | `get_state` / `get_user` / `get_callbacks` / `get_definitions` | 读取基类状态、用户对象、回调配置及指令定义 |
| 管理指令 | `register_instruction(type, handler)` / `unregister_instruction(type)` | 以类型编号注册、替换或移除函数体 |
| 执行控制 | `begin(position, ip, ended, clear_stack = true)` / `step(position, ended)` / `run` / `resume` | 由宿主启动、单步或恢复；`resume` 保留调用栈 |
| 状态维护 | `clear()` / `shrink_to_fit()` | 清空程序状态或整理容量。`clear()` 保留指令定义和回调 |
| 持久化 | `save` / `save_file` / `load` / `load_file` | 保存状态，加载成功返回绝对指令位置 |

完整签名和参数表在 [README 的 rule_kit 门面](../README.md#rule_kit-门面)。底层程序状态见 [rule_engine.h](../src/kernel/rule/rule_engine.h)，执行器与回调绑定见 [rule_kit.h](../src/kernel/rule/rule_kit.h)。

## handler 侧接口

| 场景 | 调用方式 | 注意事项 |
|---|---|---|
| 当前身份与宿主 | `call.get_ip()` / `call.get_location(index)` / `call.get_user()` / `call.get_machine()` | 当前绝对指令身份用于定位操作数，宿主状态由调用方拥有 |
| 命令访问及校验 | `call.get_command()` / `call.check_command` / `call.check_operand` | 校验命令类型和操作数后再解释业务语义 |
| 解析 | `call.parse` / `call.parse_operands` / `call.parse_allocated_mul` | 多项解析传入输出槽；分配式批量解析还需传入描述符工作区 |
| 运行期变更 | `call.allocate` / `call.release` / `call.write` / `call.write_mul` / `call.erase` | 门面使用当前位置调用相应 `sync_*` |
| 返回诊断 | `call.fail(error)` | 产生 `control::error`，保留具体模块错误 |

上下文只在该次 handler 或回调期间有效。解析结果通过调用方提供的工作区保存，结果中的 span 仍借用实际存储。实现见 [rule_kit_data_def.h](../src/kernel/rule/rule_kit_data_def.h)，完整业务用法见 [手工构建并运行 mov](../example/demo_manual.cpp)。

## 复制与移动

| 操作 | 调用示例 | 成功后的状态 |
|---|---|---|
| 从源复制 | `destination.copy_from(source)` | 深复制程序状态并覆盖目标 |
| 复制到目标 | `source.copy_to(destination)` | 与从源复制对应，原状态仍可继续执行 |
| 从源移动 | `destination.move_from(std::move(source))` | 目标取得状态，源程序状态清空 |
| 移动到目标 | `source.move_to(destination)` | 与从源移动对应，源可重新配置和装载 |

要求两个已构造实例类型相同且分配器相等。门面同时复制或移动指令定义和回调；任何状态转移都使用双方各自原先绑定的用户对象。成功移动后源门面也清空了定义和回调。自复制、自移动返回成功。若要恢复暂停的程序，先按值保存绝对 ip，转移后新建目标 position、调用 `set_ip(saved)`，再调用 `resume(position)`。示例见 [demo_copy.cpp](../example/demo_copy.cpp)。

## 最小执行示例

以下完整程序构造一条无操作数的命令，执行它并检查 handler 是否修改了宿主计数。可在 C++23 环境中将项目的 `src` 目录加入头文件搜索路径后编译。

~~~cpp
#include "rule_kit.h"

struct counter
{
public:
	int calls = 0;
};

using machine = rule_vm::rule_kit<counter>;

static machine::rule_kit_cmd_res_type count(machine::rule_kit_cmd_param_type& call)
{
	++call.get_user().calls;

	return {};
}

int main()
{
	counter user;
	machine vm(user);

	if (!vm.register_instruction(1, &count) || !vm.add_command(0, 0, 1, {}))
		return 1;

	vm.run({0, 0});

	return user.calls == 1 ? 0 : 1;
}
~~~
