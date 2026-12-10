# target_codec 目标描述符编码

[模块索引](README.md)

该模块把单个 `var_target` 或 `cmd_target` 编解码为固定 48 字节。指针模式从变量内容中取这段字节，解析模块再用解出的坐标查找目标。编解码器只处理描述符本身。

## 二进制布局

两个目标类型沿用相同的字段顺序。每个字段占 8 字节，按大端读写。

| 偏移 | 字段 | 说明 |
|---|---|---|
| 0 | `handle_type` | 变量或命令目标自己的访问模式枚举 |
| 8 | `ownership` | 外层资源索引 |
| 16 | `index` | 变量或命令的记录索引 |
| 24 | `type` | 描述符携带的类型值 |
| 32 | `begin` | 内容起点，由目标类型和使用场景解释 |
| 40 | `width` | 内容长度，由目标类型和使用场景解释 |

字段布局一致，枚举含义仍随目标类型改变。接收方应根据外层的变量指针或命令指针模式选择相应解码入口。

## 接口与失败

| 接口 | 返回 | 说明 |
|---|---|---|
| `rule_vm::codec::encode(target, bytes)` | `std::expected<void, codec_error>` | 写入一个变量或命令描述符 |
| `rule_vm::codec::decode_var(bytes)` | `std::expected<variable_target, codec_error>` | 按变量目标枚举解释描述符 |
| `rule_vm::codec::decode_cmd(bytes)` | `std::expected<command_target, codec_error>` | 按命令目标枚举解释描述符 |
| `rule_target_codec::decoder` | 默认解码器对象 | 为解析接口提供两个解码方法 |

缓冲不足返回 `buffer_too_small`，模式编号越界返回 `invalid_mode`。缓冲较大时只读写前 48 字节。通过编解码检查后，owner、记录以及内容区间仍要由解析或分配模块检查。

## 指针槽示例

以下语句把变量目标放入一个字节数组，再取回该目标。事务内的完整指针槽构建步骤见 [README 的使用顺序](../README.md#使用顺序)。

~~~cpp
const rule_vm::variable_target target(rule_vm::variable_mode::var_val, 0, 7, 0, 0, 8);
std::array<std::byte, cmd_data::RAW_BYTES_SIZE_VAR_TARGET> slot{};
const std::expected<void, rule_vm::codec_error> encoded = rule_vm::codec::encode(target, slot);

if (!encoded)
	return 1;

const std::expected<rule_vm::variable_target, rule_vm::codec_error> decoded = rule_vm::codec::decode_var(slot);
~~~

源码见 [target_codec.h](../src/kernel/target_codec/target_codec.h)。单目标的 48 字节格式也由 [transformation](transformation.md) 使用；带类型标签的完整操作数另有布局。
