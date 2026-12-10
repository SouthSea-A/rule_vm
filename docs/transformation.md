# transformation 字节与值的转换

[模块索引](README.md)

`rule_transform` 提供值和字节 span 之间的纯转换，公开门面通过 `rule_vm::transform` 暴露该命名空间。资源查找、创建和引用计数由其他模块处理。

## 支持的类型和编码宽度

| 值 | 编码宽度 | 规则 |
|---|---:|---|
| `std::byte` | 1 | 原样复制 |
| 8／16／32／64 位有符号和无符号整数 | 类型宽度 | 按大端表示 |
| `float` / `double` | 类型宽度 | 按位转换，字节序与整数一致；需要相应的 IEC 559 浮点表示 |
| `imm_target` | 16 | 8 字节立即数模式，接 8 字节原始数据 |
| `var_target` / `cmd_target` | 48 | 委托目标编解码器 |
| `cmd_op_single` / `rule_vm::operand` | 56 | 8 字节 variant 标签，后接目标数据并补足固定宽度 |

完整操作数标签按 variant 顺序为立即数 0、变量目标 1、命令目标 2。立即数的数据区按原字节复制，其业务数值解释由 handler 决定。RVM2 存档中的操作数采用单字节标签加变长载荷，见 [serialize](serialize.md)。

## 公开接口

| 接口 | 返回 | 行为 |
|---|---|---|
| `encoded_size<type_t>` | `std::size_t` 常量 | 供调用方准备缓冲区 |
| `encode(value, output)` | `result<void>` | 先向临时固定宽度数组编码，成功后写入输出前缀 |
| `decode<type_t>(input)` | `result<type_t>` | 按指定类型读取所需前缀并返回值 |
| `transform_tgt_to_raw_bytes(value, output)` | `result<void>` | 以输出 span 参数调用编码 |
| `transform_raw_bytes_to(input, value)` | `result<void>` | 成功解码后再给输出对象赋值 |

## 诊断和组合

- `buffer_too_small` 携带所需宽度 `required`。
- `invalid_mode` 指描述符或立即数的模式不合法；目标编解码器错误可保存在 `target` 中。
- `invalid_operand_tag` 指完整操作数的标签不合法。
- 连续元素之间的缓冲、重叠转换和长度乘法检查由 [writing](writing.md) 负责。要直接编解码单个指针槽，也可用 [target_codec](target_codec.md)。

实现见 [transform.h](../src/kernel/transformation/transform.h) 和 [transform_data_def.h](../src/kernel/transformation/transform_data_def.h)。
