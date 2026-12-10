# rule_vm

> 一个 header-only、C++23、**可自修改、可序列化**的规则虚拟机。

## 简介

`rule_vm` 不是固定指令集解释器，而是一个“**规则即数据**”的 VM 内核。

它把程序拆成：

- **变量池**：稀疏 raw bytes；
- **命令池**：dense command，每条命令是“命令类型 + 操作数”；
- **操作数**：`imm` / `var` / `cmd` 三态，用 `handle_type` 描述解释方式；
- **调用栈与 ip**：保存执行位置和嵌套调用；
- **命令定义表**：`cmd_type` → 函数指针；
- **序列化层**：把变量、命令、调用栈和绝对 ip 写入带 CRC 的二进制文件。

因此，指令集不需要在编译期固定。调用方可以在 `rule_kit` 之上定义自己的 `cmd_type`、变量类型和 handler；内核只负责存储、解析、转换、执行和保存。

### 三个核心目的

|目的|内核中的体现|意义|
|---|---|---|
|**可自修改**|变量和命令都能在运行路径中被改写；`var_ptr` / `cmd_ptr` 可从变量内容中间接读取目标；命令 handler 可通过门面写回变量/命令|规则可以修改自己的数据，甚至改写后续要执行的规则|
|**可序列化**|header + var + cmd + stack/ip + CRC32；保存变量、命令、调用栈和 ip，加载后可 `resume`|程序状态可以持久化、迁移、恢复，而不是只能从入口重跑|
|**可嵌入**|header-only；allocator 贯穿；回调是函数指针；`rule_kit` 是唯一门面|可作为一个库嵌进宿主，不依赖固定运行时或文本前端|

### 设计核心：绝对索引

内核用“索引”而不是“指针/迭代器”来标识程序中的对象：

|对象|绝对定位|说明|
|---|---|---|
|命令|`cmd_set_index + cmd_index`|`instruction_pointer` 就是这两个索引；跳转/保存/恢复都用它|
|变量|`var_mgr_index + var_index`|变量资源实例 + 变量编号；不依赖对象地址|
|操作数区间|`begin + width`|变量按字节；命令按 `cmd_op_single` 个数|
|命令内容|`cmd_sgl.index + content`|命令视图 + 操作数视图|
|调用栈|`instruction_pointer` 序列|保存的是索引位置，不是函数指针|

这带来几个直接结果：

- **每条指令都可见**：命令在命令池中的位置是确定的，可按 `(cmd_set_index, cmd_index)` 直接定位；
- **可精确补丁**：改一条命令不需要“找到某个对象指针”，只需知道它的绝对索引；
- **可序列化**：保存的是索引和内容，不保存进程内地址，加载后仍能恢复执行；
- **可调试**：日志、断点、hook 都可以直接打印 `ip` 和操作数索引；
- **可生成**：新命令写入指定索引后，就能被后续 `run`/`cmd_ptr` 取到。

内核内部仍使用迭代器和 span 做高效访问，但它们只是**临时视图**；程序身份始终由索引表达。

### 它不是什么

- 不提供文本语法；
- 不规定具体指令集；
- 不规定 `cmd_type` / `var_type` 的业务含义；
- 不把 AST 作为运行时对象。

内核只规定“操作数如何表达、变量/命令如何存储、如何执行、如何序列化”。指令语义由调用方在 handler 中实现。

## 目录

各内核模块的职责、数据结构、接口和失败边界见 [内核模块详解](docs/README.md)。

|入门|深入|
|---|---|
|[简介](#简介)<br>[注意事项](#注意事项)<br>[一页速览](#一页速览)<br>[语法特性](#语法特性)<br>[项目结构](#项目结构)<br>[快速开始](#快速开始)<br>[内核能做什么](#内核能做什么)<br>[组件](#组件)<br>[编译与测试](#编译与测试)|[内核基本语法规则](#内核基本语法规则)<br>[rule_kit 门面](#rule_kit-门面)<br>[执行位置与指令指针](#执行位置与指令指针)<br>[底层序列化接口](#底层序列化接口)<br>[Example](#example)<br>[序列化](#序列化)<br>[异常捕获](#异常捕获)<br>[从原项目迁移](#从原项目迁移)|

## 一页速览

|问题|答案|
|---|---|
|程序是什么？|变量池 + 命令池 + 栈/ip；不是 AST|
|程序位置如何表示？|绝对索引：`(cmd_set_index, cmd_index)` 和 `(var_mgr_index, var_index)`|
|一条命令是什么？|`cmd_sgl = index + type 引用 + 操作数 span`|
|一个操作数是什么？|`imm_target` / `var_target` / `cmd_target` 三选一|
|操作数如何解释？|由 `handle_type` 决定：自身、类型、值、指针、删除目标|
|变量如何存？|按 `var_index` 排序；每个变量是稀疏块，`begin/width` 按字节|
|命令如何存？|dense；`begin/width` 按 `cmd_op_single` 个数|
|如何自修改？|handler 通过门面写变量/命令；`*_ptr` 支持间接目标|
|如何自动生成指令？|装载期构造操作数并用 `add_command`；运行期分配并同步写入|
|如何序列化？|RVM2 分段布局 + 大端结构字段 + CRC32|
|如何恢复？|`load` 恢复 var/cmd/stack/ip，再 `resume`|
|如何扩展？|定义 `cmd_type`、handler、变量类型编号，不改内核|

## 语法特性

|特性|内核中的规则|详细位置|
|---|---|---|
|**三态操作数**|每条操作数是 `imm_target`、`var_target`、`cmd_target` 之一|`cmd_op_single`|
|**数据驱动解释**|`handle_type` 决定解引用方式，不是 C++ 类型|`handle_type 的含义`|
|**立即数**|`imm_type` 决定有效字节数；`data` 固定 8 字节|`imm_type`|
|**变量**|稀疏块；`var_index` 定位；`begin/width` 以字节计|`var 的使用规则`|
|**命令**|dense；`cmd_type` 是 handler 键；`width` 以操作数个数计|`cmd_sgl 的使用规则`|
|**指针操作数**|`var_ptr` / `cmd_ptr` 从变量内容读取 48 字节目标|`handle_type 的含义`|
|**绝对索引**|命令/变量用池索引 + 索引定位，不依赖地址|`设计核心：绝对索引`|
|**raw bytes**|字段按 `uint64` 大端；固定 16/48/56 字节布局|`裸字节序列化布局`|
|**transform**|只做编码/解码，不检查资源存在性和范围|`transform 规则`|
|**自修改**|变量/命令可写；handler 可在执行中改写后续规则|`自修改如何组合出来`|
|**指令生成**|操作数 + 命令类型 + 写入；装载期 `add_command`，运行期 `allocate`|`指令自动生成`|
|**完整序列化**|header + var + cmd + stack/ip + CRC32|`序列化`|

## 阅读路线

|目标|建议顺序|
|---|---|
|第一次了解内核|简介 → 一页速览 → 语法特性 → 内核基本语法规则 → 使用示例|
|实现一条指令|内核基本语法规则 → `rule_kit 门面` → 命令 handler 两种写法|
|排查解析/写回|`handle_type 的含义` → `transform 规则` → `rule_parse` / `rule_write`|
|做持久化|`裸字节序列化布局` → `序列化` → `rule_kit` 的 `save/load`|
|改存储层|`manager` → `variable` → `command` → `resource`|

## 功能特性

| 类别 | 能力 |
|---|---|
| 执行模型 | 取指 → 查表 → hook → 调用 → 栈/ip 状态推进 |
| 绝对索引 | 命令/变量/操作数都用索引定位；可打印、可补丁、可序列化 |
| 自修改 | 变量/命令可写；`var_ptr` / `cmd_ptr` 间接目标 |
| 数据语法 | `imm` / `var` / `cmd` 三态操作数；`handle_type` 数据驱动 |
| 存储 | 变量稀疏块、命令 dense 块、分页管理器、order/pos 缓存 |
| 生命周期 | 资源引用计数、变量引用计数、命令删除 |
| 回调 | hook、指令中断与执行错误三类函数指针 |
| 序列化 | 流式读写、RVM2 分段布局、版本/布局/长度和标准 CRC32 校验 |
| 错误 | 统一 `kernel_error`；诊断 `rule_vm::error`；不可回滚抛 `kernel_error_throw` |
| 内存 | 单一 allocator 贯穿；门面使用调用方提供的操作数缓冲 |
| 部署 | header-only，C++23 |

## 项目结构

```text
rule_vm/
├── CMakeLists.txt
├── CMakePresets.json
├── README.md
├── LICENSE
├── src/
│   ├── rule_kit.h
│   └── kernel/
│       ├── kernel_namespace.h
│       ├── actuator/
│       ├── allocation/
│       ├── command/
│       ├── error/
│       ├── manager/
│       ├── parsing/
│       ├── resource/
│       ├── rule/
│       ├── serialize/
│       ├── target_codec/
│       ├── transformation/
│       ├── variable/
│       └── writing/
├── example/
│   ├── demo_basic.cpp
│   ├── demo_manual.cpp
│   ├── demo_self_modify.cpp
│   ├── demo_codegen.cpp
│   ├── demo_serialize.cpp
│   ├── demo_copy.cpp
│   ├── demo_error.cpp
│   ├── demo_template.cpp
│   ├── demo_common.h
│   ├── rule_design.h
│   ├── rule_design_text.h
│   ├── rule_design/
│   └── programs/
├── docs/
│   ├── README.md              # 内核模块索引
│   └── 各模块详解
└── cmake/
    ├── rule_vmConfig.cmake.in
    └── ExternalCMakeLists.txt
```

src/kernel 保留重构后的独立模块目录：allocation、parsing、transformation、target_codec、writing 等各自维护实现和依赖，rule 目录只组合状态与门面。`example/` 包含可直接运行的示例和文本程序；`cmake/` 提供外部构建模板。

## 快速开始

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

使用 Visual Studio 等多配置生成器时，构建和测试均指定 `Release`。

```powershell
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

只使用 header-only 内核时可关闭示例。

```bash
cmake -S . -B build -DRULE_VM_BUILD_EXAMPLES=OFF
cmake --build build
```

也可以使用 CMake 3.25 或更高版本的预设。

```bash
cmake --preset default
cmake --build --preset default
ctest --preset default
```

在自己的 CMake 项目中使用：

```cmake
add_subdirectory(path/to/rule_vm)
target_link_libraries(your_target PRIVATE rule_vm::rule_vm)

# 需要 rule_desg 示例层时
target_link_libraries(your_target PRIVATE rule_vm::rule_vm_example)
```

构建出的示例：

```text
build/demo_basic           # 文本程序装载与执行
build/demo_manual         # C++ 直接构造类汇编程序
build/demo_self_modify    # 自修改命令
build/demo_codegen        # 指令自动生成
build/demo_serialize      # 保存/加载/resume
build/demo_copy           # 快照复制与移动
build/demo_error          # 文本与运行时错误
build/demo_template       # 模板代码 + 自生成表达式
```

单配置生成器通常输出到 `build/`；Visual Studio 多配置生成器输出到 `build/Release/`（`.exe` 后缀）。


## 安装与 find_package

```powershell
cmake --install build --prefix "C:/sdk/rule_vm"
```

```cmake
find_package(rule_vm CONFIG REQUIRED)
target_link_libraries(your_application PRIVATE rule_vm::rule_vm)
```

示例层可链接 rule_vm::rule_vm_example。 安装内容含模块文档，可从安装说明同目录下的 `docs/README.md` 进入。文档中指向源码和示例的相对链接可在解压后的源码目录中打开。安装后可通过导出的 CMake 目标使用 `rule_kit.h` 或 `rule_design.h`。

独立宿主构建可将 [ExternalCMakeLists.txt](cmake/ExternalCMakeLists.txt) 复制为自己的 CMakeLists.txt，设置 RULE_VM_ROOT 指向含 src/rule_kit.h 的目录。

## 内核能做什么

以内核现有的索引、操作数、变量/命令和序列化能力，可以组合出以下用途：

|能力|如何实现|内核提供的支撑|
|---|---|---|
|**规则/策略执行**|把策略编译成 `cmd_type + 操作数`，注册 handler 后 `run`|命令池、操作数、执行器、回调|
|**类汇编程序**|每条命令有绝对 `(cmd_set_index, cmd_index)`|`instruction_pointer`、命令索引、`cmd_sgl`|
|**自修改规则**|handler 写变量/命令；`var_ptr`/`cmd_ptr` 间接定位|`call.write`、`add_variable` / `add_command`、`*_ptr`|
|**指令自动生成**|构造 `cmd_op_single` → `transform` → 装载期写入或运行期 `allocate`|`transform`、`add_command`、`allocate`|
|**间接寻址/表驱动**|变量中保存 48 字节 `var_target`/`cmd_target`|`var_ptr` / `cmd_ptr`|
|**持久化快照**|保存 header + var + cmd + stack/ip + CRC|`save` / `load` / `resume`|
|**多实例隔离**|每个实例一个 `rule_kit` 与宿主状态|allocator、显式用户状态引用|
|**调试/审计**|打印 `ip`、操作数索引、`rule_vm::error`|绝对索引、诊断上下文、回调|
|**宿主嵌入**|把内核当 header-only 库；handler 由宿主提供|无固定运行时、函数指针回调、allocator|

它不会替代宿主做这些事：

- **不提供安全沙箱**：handler 能做什么由宿主赋予；内核不限制变量/命令访问权限；
- **不提供文本前端**：文本语法、词法/语法分析由调用方实现；
- **不提供指令语义**：`cmd_type` 只负责查表，具体行为在 handler；
- **不提供通用垃圾回收**：资源/变量生命周期由引用计数和显式删除管理，业务对象由宿主负责；

因此它更适合做“可编程规则执行内核”，而不是一个完整的脚本语言运行时。

## 组件

| 组件 | 目录 | 命名空间 | 职责 |
|---|---|---|---|
| error | `src/kernel/error` | 全局 `kernel_error` | 错误码与异常载体 |
| manager | `src/kernel/manager` | `rule_manager` / `rule_page` / `rule_cache_mapping` / `rule_cache_prefix_mapping` | 分块容器、分页、缓存 |
| variable | `src/kernel/variable` | `rule_var` / `rule_var_cont` / `rule_var_data_def` | 变量表与单变量稀疏块 |
| command | `src/kernel/command` | `rule_cmd` / `rule_cmd_data_def` | 命令表与操作数 |
| resource | `src/kernel/resource` | `rule_rc` / `rule_rc_data_def` | 引用计数资源 |
| actuator | `src/kernel/actuator` | `rule_act` / `rule_act_data_def` / `rule_act_concept` | 解释循环、栈、回调 |
| rule | [src/kernel/rule](src/kernel/rule) | rule_vm | 持有程序状态、组合门面与指令上下文 |
| allocation | [src/kernel/allocation](src/kernel/allocation) | rule_alloc | 分配、释放、位置同步适配 |
| parsing | [src/kernel/parsing](src/kernel/parsing) | rule_parse | 纯解析、批量与可选分配 |
| target codec | [src/kernel/target_codec](src/kernel/target_codec) | rule_target_codec | 六字段目标编解码 |
| transformation | [src/kernel/transformation](src/kernel/transformation) | rule_transform | 标量及操作数转换 |
| writing | [src/kernel/writing](src/kernel/writing) | rule_write | 写入计划、复制、转换及资源写回 |
| serialize | `src/kernel/serialize` | `rule_serialize` 及各子模块 | 保存与恢复 |

依赖方向：

~~~text
rule_vm::rule / rule_vm::rule_kit
    ├─ actuator → resource → command / variable → manager / page / cache
    ├─ parsing → target_codec
    ├─ writing → transformation → target_codec
    ├─ allocation → resource
    └─ serialize → 变量、命令、栈和各段定义
~~~

纯解析、纯写入与资源及位置适配分别提供头文件。基础容器的同步接口由各层通用操作组成。

## 命名空间

内核不使用全局 `using namespace`。

内部短别名定义在各层的 namespace 头中：

```cpp
namespace pg        = ::rule_page;
namespace pg_data   = ::rule_page_data_def;
namespace cmap      = ::rule_cache_mapping;
namespace cmap_data = ::rule_cache_mapping_data_def;
namespace cmd_data  = ::rule_cmd_data_def;
namespace var_data  = ::rule_var_data_def;
namespace var_cont_data = ::rule_var_cont_data_def;
namespace act_data  = ::rule_act_data_def;
```

这些别名是内核内部约定，不是对外 API。

对外入口：

```cpp
#include "rule_kit.h"
```

公开门面与短类型别名统一在 namespace rule_vm 中。

## 内核错误

### kernel_error

```cpp
enum class kernel_error;
```

命名格式：

```text
层__类型__方法__原因
```

例：

```cpp
variable__variable_manager__add_set__range_out_of_range
serialize__truncated
```

序列化错误码：

```text
serialize__magic_mismatch
serialize__version_mismatch
serialize__layout_mismatch
serialize__truncated
serialize__crc_mismatch
serialize__io_error
serialize__limit_exceeded
serialize__invalid_section
serialize__cmd_type_missing
serialize__var_restore_failed
serialize__cmd_restore_failed
serialize__manager_restore_failed
serialize__stack_restore_failed
```

### kernel_error_throw

```cpp
struct kernel_error_throw
{
public:
    kernel_error error_code;
    std::string error_msg;
public:
    template<typename self_this>
    decltype(auto) get_error_code(this self_this&& self);

    template<typename self_this>
    decltype(auto) get_error_msg(this self_this&& self);

    kernel_error_throw(kernel_error, const std::string&);
};
```

它不继承 `std::exception`，必须单独捕获。

### 门面错误与执行诊断

rule_vm::result<type_t> 是 std::expected<type_t, rule_vm::error>。error.cause 保留内核错误、纯解析、分配式解析、分配、写入、资源写入或检查诊断的原类型，error.source 可携带操作数坐标。用 std::get_if 可查具体错误。handler 可用 call.fail(result.error()) 返回 control::error。on_interrupt 处理指令结果，on_error 处理执行器定位、资源和查表错误。

## manager 层

### manager

```cpp
template<
    typename type_t,
    std::size_t MAX = mgr_data::BLOCK_SIZE_DEFAULT,
    typename allocator_manager = std::allocator<type_t>>
class manager;
```

#### 类型成员

|类型别名|原类型|注释|
|---|---|---|
|**allocator_type**|`allocator_manager`|分配器|
|**value_type**|`type_t`|元素类型|
|**size_type**|`std::size_t`|数量类型|
|**difference_type**|`std::ptrdiff_t`|迭代器差值|
|**pointer / reference / reference_const**|`type_t*` / `type_t&` / `const type_t&`|元素访问类型|
|**iterator / const_iterator**|`manager_iterator_x<false, type_t, MAX, allocator_manager>` / `manager_iterator_x<true, type_t, MAX, allocator_manager>`|迭代器|
|**reverse_iterator / const_reverse_iterator**|`std::reverse_iterator<iterator>` / `std::reverse_iterator<const_iterator>`|反向迭代器|
|**result_iterator**|`std::expected<iterator, kernel_error>`|返回迭代器的结果|
|**result_const_iterator**|`std::expected<const_iterator, kernel_error>`|常量版本|
|**result_reverse_iterator / result_const_reverse_iterator**|`std::expected<reverse_iterator, kernel_error>` / `std::expected<const_reverse_iterator, kernel_error>`|反向操作的结果类型|

#### 构造接口

|接口签名|注释|
|---|---|
|**`manager()`**|无参数。默认构造，使用默认分配器。|
|**`explicit manager(const allocator_manager& allocator_val)`**|`allocator_val` 为管理器分配器。|
|**`explicit manager(const std::initializer_list<type_t>& params_list, const allocator_manager& allocator_val = allocator_manager())`**|`params_list` 为初始元素列表；`allocator_val` 为分配器。插入失败抛 `kernel_error_throw`。|
|**`template<std::forward_iterator iterator_type> explicit manager(const iterator_type& it_begin, const iterator_type& it_end, const allocator_manager& allocator_val = allocator_manager())`**|`it_begin/it_end` 为元素区间；`allocator_val` 为分配器。插入失败抛 `kernel_error_throw`。|
|**`manager(const manager& other_val)`**|`other_val` 为复制源。|
|**`manager(manager&& other_val) noexcept`**|`other_val` 为移动源；不抛异常。|

#### 成员接口

|接口签名|注释|
|---|---|
|**`constexpr std::size_t size() const noexcept`**|无参数。返回当前有效元素数量。不抛异常。|
|**`constexpr bool empty() const noexcept`**|无参数。返回是否没有元素。不抛异常。|
|**`mgr_data::manager_result_src_ref<type_t> push_back(const type_t& src_new)`**|`src_new` 为要插入的元素。返回新元素引用；失败返回 `kernel_error`。|
|**`mgr_data::manager_result pop_back()`**|无参数。删除尾元素；空时返回错误。|
|**`template<typename...params> mgr_data::manager_result_src_ref<type_t> emplace(const const_iterator& it_emplace, params&&...src_new)`**|`it_emplace` 为插入位置迭代器；`src_new...` 为元素构造参数。返回新元素引用；失败返回 `kernel_error`。|
|**`template<typename...params> mgr_data::manager_result_src_ref<type_t> emplace_back(params&&...src_new)`**|`src_new...` 为元素构造参数。返回尾部新元素引用。|
|**`template<typename...params> result_iterator insert(const const_iterator& it_insert, params&&...src_new)`**|`it_insert` 为插入位置；`src_new...` 为元素构造参数。返回新位置迭代器；失败返回错误。|
|**`mgr_data::manager_result erase(const const_iterator& it_erase)`**|`it_erase` 为要删除的迭代器位置。返回成功/错误；另有 `iterator`/反向迭代器重载。|
|**`mgr_data::manager_result_src_ref<type_t> at(std::size_t order)`**|`order` 为逻辑顺序下标。返回元素引用；越界返回错误。另有 const 版本。|
|**`mgr_data::manager_result_src_ref<type_t> front()`**|返回首元素引用；常量重载返回常量引用。空时返回错误。|
|**`mgr_data::manager_result_src_ref<type_t> back()`**|返回尾元素引用；常量重载返回常量引用。空时返回错误。|
|**`mgr_data::manager_result_src_const_ref<type_t> operator[](std::size_t order) const`**|`order` 为逻辑顺序下标。返回常量元素引用；越界返回错误。|
|**`iterator begin() noexcept / const_iterator begin() const noexcept`**|无参数。返回起始迭代器。不抛异常。|
|**`iterator end() noexcept / const_iterator end() const noexcept`**|无参数。返回结束迭代器。不抛异常。|
|**`reverse_iterator rbegin() noexcept / rend() noexcept`**|无参数。返回反向迭代器。不抛异常。|
|**`bool is_valid(const iterator& it) const noexcept`**|`it` 为待检查迭代器。返回它是否属于本管理器；另有 const 和反向迭代器版本。不抛异常。|
|**`void clear() noexcept`**|无参数。清空元素，不释放全部分配器容量。不抛异常。|
|**`void swap(manager& right) noexcept`**|`right` 为另一个管理器。交换两者状态。不抛异常。|
|**`mgr_data::manager_result shrink_to_fit()`**|无参数。收缩内部容量；失败返回错误。|

#### 迭代、下标与赋值

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`cbegin() / cend()`** | `const_iterator` | 取得常量正向边界。 |
| **`crbegin() / crend()`** | `const_reverse_iterator` | 取得常量反向边界。常量容器也可用常量重载的 `rbegin()` / `rend()`。 |
| **`operator[](order)`** | `manager_result_src_ref<type_t> / manager_result_src_const_ref<type_t>` | 按逻辑顺序访问元素，常量对象取得常量引用；越界返回错误。 |
| **`insert(position, values...)`** | `result_iterator / result_reverse_iterator` | 除常量正向重载外，还接受可变正向、可变反向和常量反向位置。 |
| **`operator=(values) / operator=(other) / operator=(std::move(other))`** | `manager&` | 从初始化列表、复制源或移动源替换内容。 |

#### 同步接口

`cursor` 是正向 `iterator&` 或 `const_iterator&`。支持反向的操作位置可用反向迭代器。一次只维护传入的游标，需要时重新取得其他视图。

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`sync_insert(position, cursor, values...)`** | `result_iterator / result_reverse_iterator` | 插入元素并保持游标指向原元素；返回值方向与插入位置一致。 |
| **`sync_emplace(position, cursor, values...)`** | `manager_result_src_ref<type_t>` | 在正向位置构造元素，返回新元素引用。 |
| **`sync_emplace_back(cursor, values...)`** | `manager_result_src_ref<type_t>` | 在尾部构造元素，原有元素游标保持有效。 |
| **`sync_push_back(value, cursor)`** | `manager_result_src_ref<type_t>` | 复制元素到尾部，原有元素游标保持有效。 |
| **`sync_erase(position, cursor)`** | `manager_result` | 删除正向或反向位置；若游标指向被删元素，则移至后继或 `end()`。 |
| **`sync_pop_back(cursor)`** | `manager_result` | 删除尾元素并维护游标；空容器返回错误。 |
| **`sync_clear(cursor) noexcept`** | `void` | 清空容器，将属于本容器的游标设为 `end()`。 |
| **`sync_shrink_to_fit(cursor)`** | `manager_result` | 整理各页并收缩内部存储，游标坐标无需重新定位。 |

#### manager_iterator_x

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`manager_iterator_x() / manager_iterator_x(manager) / manager_iterator_x(other)`** | 构造 | 创建无归属迭代器、所属容器的结束迭代器或复制游标。构造常量迭代器时也可从可变迭代器转换。 |
| **`get_manager_ref() / get_order()`** | `容器指针 / std::size_t` | 读取所属容器和全局逻辑顺序。 |
| **`get_order_block() / get_block_index() / get_block_order()`** | `std::size_t / index_manager_block / std::size_t` | 读取块顺序、块索引和块内顺序；这些是游标坐标。 |
| **`set_manager_ref(ptr) / set_order(order)`** | `void` | 设置所属容器及全局顺序，供底层同步代码使用。 |
| **`set_order_block(order) / set_block_index(index) / set_block_order(order)`** | `void` | 直接设置块坐标，调用者需保持各坐标一致。 |
| **`is_valid() / invalidate()`** | `bool / void` | 检查迭代器状态，或使该迭代器失效。容器归属检查使用 `manager::is_valid`。 |
| **`operator* / operator-> / operator[]`** | `引用 / 指针 / 引用` | 访问当前元素或相对位置；迭代器必须可解引用。 |
| **`operator++ / operator-- / operator+= / operator-= / operator+ / operator-`** | `迭代器或差值` | 按随机访问迭代器规则移动；两迭代器相减要求同属一个容器。 |
| **`operator== / operator!= / operator< / operator<= / operator> / operator>=`** | `bool` | 比较迭代器；顺序比较要求同属一个容器。 |

实现位于 [manager_iterator.h](src/kernel/manager/manager_iterator.h)。

### page

```cpp
template<
    typename type_t,
    std::size_t MAX,
    typename allocator_page>
class page;
```

`page` 没有公开类型别名；构造和操作如下。

|接口签名|注释|
|---|---|
|**`page()`**|无参数。默认构造，内部 `last=0`，缓存容量为 `MAX`。|
|**`explicit page(const allocator_page& allocator_val)`**|`allocator_val` 为页分配器；用于内部 set/free/cache。构造后缓存容量为 `MAX`。|
|**`template<typename...params> pg_data::page_result_src<type_t> add(params&&...src_new)`**|`src_new...` 为元素构造参数；在页尾添加元素。返回元素引用；失败返回 `kernel_error`。|
|**`template<typename...params> pg_data::page_result_src<type_t> insert_front(pg_data::index_page_order index, params&&...src_new)`**|在指定逻辑位置之前构造元素并返回新元素引用。|
|**`insert_back(index, values...)`**|在指定逻辑位置之后构造元素；返回 `pg_data::page_result_src<type_t>`。|
|**`pg_data::page_result del(pg_data::index_page_order index)`**|`index` 为要删除的逻辑位置。返回成功/错误，并维持元素链。|
|**`constexpr pg_data::page_result_src<type_t> get(pg_data::index_page_order index) noexcept`**|`index` 为逻辑位置。返回元素引用；越界返回错误。|
|**`constexpr pg_data::page_result_const_src<type_t> get_const(pg_data::index_page_order index) const noexcept`**|`index` 为逻辑位置。返回常量元素引用；越界返回错误。|
|**`constexpr pg_data::page_result write(pg_data::index_page_order index, const type_t& src_new) noexcept`**|`index` 为目标位置；`src_new` 为要写入的新元素。返回成功/错误。|
|**`pg_data::page_result cut(page& page_other, pg_data::index_page_order index_begin, pg_data::index_page_order index_end, pg_data::index_page_order index_save_begin)`**|`page_other` 为目标页；`index_begin/index_end` 是本页要搬移的闭区间；`index_save_begin` 是目标页保存起点。失败时尝试回滚。|
|**`constexpr std::size_t get_size() const noexcept`**|无参数。返回当前有效元素数量。不抛异常。|
|**`constexpr std::size_t get_size_left() const noexcept`**|无参数。返回剩余容量。不抛异常。|
|**`constexpr bool empty() const noexcept`**|无参数。返回是否为空。不抛异常。|
|**`void rebuild()`**|无参数。调用内部 `tidy_element(true)` 整理空闲位置并重建缓存。|

### cache_mapping

```cpp
template<
    typename type_t,
    typename other_t,
    std::size_t MAX,
    typename allocator_cache = std::allocator<other_t>>
class cache_mapping;
```

维护 order → pos 映射。

|接口签名|注释|
|---|---|
|**`explicit cache_mapping(const allocator_cache& allocator_val, std::size_t size_val)`**|`allocator_val` 为分配器；`size_val` 为初始容量。|
|**`explicit cache_mapping(const allocator_cache& allocator_val)`**|`allocator_val` 为分配器。|
|**`cache_mapping() / cache_mapping(size_val)`**|使用默认分配器构造；带 `size_val` 的重载预留指定容量。|
|**`cmap_data::cache_mapping_result reserve(std::size_t size)`**|预留映射容量，失败返回错误。|
|**`cmap_data::cache_mapping_result add_set(type_t cache_order_new, other_t cache_pos_new)`**|`cache_order_new` 是 order 键；`cache_pos_new` 是对应 pos。写入/覆盖映射；order 超限或扩容失败返回错误。|
|**`cmap_data::cache_mapping_result insert_front(type_t cache_order_insert, other_t cache_pos_new)`**|`cache_order_insert` 是插入位置 order；`cache_pos_new` 是新 pos。在 order 前插入。|
|**`cmap_data::cache_mapping_result insert_back(type_t cache_order_insert, other_t cache_pos_new)`**|`cache_order_insert` 是插入位置 order；`cache_pos_new` 是新 pos。在 order 后插入。|
|**`constexpr cmap_data::cache_mapping_result_pos<other_t> get(type_t index) const noexcept`**|`index` 是 order 键。返回对应 pos；越界或无效返回错误。|
|**`constexpr cmap_data::cache_mapping_result_pos<other_t> get_next(type_t index) const noexcept`**|`index` 是 order 键。返回下一个 order 的 pos。|
|**`constexpr cmap_data::cache_mapping_result_pos<other_t> get_last(type_t index) const noexcept`**|`index` 是 order 键。返回上一个 order 的 pos。|
|**`constexpr cmap_data::cache_mapping_result_pos<other_t> get_front() const noexcept`**|无参数。返回第一个映射。|
|**`constexpr cmap_data::cache_mapping_result_pos<other_t> get_back() const noexcept`**|无参数。返回最后一个映射。|
|**`cmap_data::cache_mapping_result del(type_t index)`**|`index` 是要删除的 order 键。返回成功/错误。|
|**`void clear() noexcept`**|无参数。清空全部映射。不抛异常。|
|**`void swap(cache_mapping& other)`**|`other` 为另一个映射表。交换两者状态。|

### cache_prefix_mapping

```cpp
template<
    typename type_t,
    typename other_t,
    typename allocator_cache = std::allocator<type_t>>
class cache_prefix_mapping;
```

维护隐式前缀和。

|类型别名|原类型|注释|
|---|---|---|
|**sum_type**|`std::common_type_t<other_t, std::int64_t>`|前缀和类型|
|**size_type**|`std::uint64_t`|大小类型|
|**sum_result**|`cache_prefix_mapping_result_value<sum_type>`|和结果|
|**locate_result**|`cache_prefix_mapping_result_value<std::pair<type_t, sum_type>>`|定位结果|

|接口签名|注释|
|---|---|
|**`cache_prefix_mapping()`**|无参数。默认构造，空树、无随机数状态。|
|**`explicit cache_prefix_mapping(const allocator_cache& allocator_val)`**|`allocator_val` 为节点/随机数分配器。|
|**`cpmap_data::cache_prefix_mapping_result push_back(const type_t& key, const other_t& value)`**|`key` 为新节点键；`value` 为节点值。返回成功/错误。|
|**`cpmap_data::cache_prefix_mapping_result insert(size_type pos, const type_t& key, const other_t& value)`**|`pos` 为插入位置；`key/value` 为新节点内容。返回成功/错误。|
|**`bool erase(size_type pos) noexcept`**|`pos` 为删除位置。返回是否删除成功。不抛异常。|
|**`cpmap_data::cache_prefix_mapping_result update(size_type pos, const other_t& value)`**|`pos` 为位置；`value` 为新值。返回成功/错误。|
|**`constexpr bool get(size_type pos, type_t& out_key, other_t& out_value) const noexcept`**|`pos` 为位置；`out_key` 输出键；`out_value` 输出值。返回是否读取成功。不抛异常。|
|**`constexpr bool empty() const noexcept`**|无参数。返回是否为空。不抛异常。|
|**`constexpr size_type size() const noexcept`**|无参数。返回节点数量。不抛异常。|
|**`constexpr sum_type get_total_sum() const noexcept`**|无参数。返回全部值的前缀和。不抛异常。|
|**`void clear() noexcept`**|无参数。清空树和随机数状态。不抛异常。|
|**`void swap(cache_prefix_mapping& other)`**|`other` 为另一个映射；交换树和随机数状态。|
|**`get_prefix_before_pos(pos) const`**|返回位置 `pos` 前的累计值；`pos == size()` 返回总和，超过大小返回错误。|
|**`locate_by_index(index) const / locate_by_index(index, pos) const`**|按累计值定位，结果包含节点键和该节点的起始前缀和。带 `pos` 的重载同时返回节点逻辑位置。|
|**`cache_prefix_mapping(const cache_prefix_mapping&) / cache_prefix_mapping(cache_prefix_mapping&&)`**|复制树，或转移树和随机数状态。|
|**`operator=(const cache_prefix_mapping&) / operator=(cache_prefix_mapping&&)`**|替换映射树。|

## variable 层

### variable_manager

```cpp
template<
    typename type_t,
    typename var_mgr_alloc = std::allocator<type_t>>
class variable_manager;
```

#### 类型成员

|类型别名|原类型|注释|
|---|---|---|
|**allocator_type**|`var_mgr_alloc`|分配器|
|**value_type**|`type_t`|变量原始元素类型|
|**size_type**|`std::size_t`|数量|
|**index_type**|`var_cont_data::var_index`|变量索引|
|**index_this_type**|`var_cont_data::var_mgr_index`|资源实例索引|
|**iterator / const_iterator**|`mgr_ns::container_plus<var_data::var_sgl<value_type, var_mgr_alloc>, var_set_allocator>::iterator`|按变量索引排序的迭代器|
|**reverse_iterator / const_reverse_iterator**|同上容器的反向迭代器|反向迭代器|

#### 构造接口

|接口签名|注释|
|---|---|
|**`variable_manager()`**|无参数。默认构造，使用默认分配器。|
|**`explicit variable_manager(const var_mgr_alloc& alloc_val)`**|`alloc_val` 为变量表分配器。|
|**`variable_manager(const variable_manager& other_val)`**|`other_val` 为复制源变量表。|
|**`variable_manager(variable_manager&& other_val) noexcept`**|`other_val` 为移动源；不抛异常。|

#### 成员接口

|接口签名|注释|
|---|---|
|**`var_data::var_mgr_res add_set(index_type index, var_cont_data::var_type type, var_cont_data::var_pos pos, std::span<const value_type> source, bool increase = true, bool dense = false)`**|`index` 为变量编号；`type` 为类型标签；`pos` 为起点；`source` 为内容；`increase` 控制引用递增；`dense` 要求连续前缀。变量不存在时创建。|
|**`var_data::var_mgr_res add_set(var_cont_data::var_index index, var_cont_data::var_type type, var_cont_data::var_pos pos_write_begin, var_cont_data::var_read_width width_write_fill, bool is_increase_ref = true, bool is_dense = false)`**|同上，但用 `width_write_fill` 指定写入宽度而非 span。|
|**`var_data::var_mgr_res_span<value_type> read(var_cont_data::var_index index, var_cont_data::var_pos get_begin, var_cont_data::var_read_width read_width)`**|`index` 为变量编号；`get_begin` 为字节起点；`read_width` 为读取宽度。返回内容 span；失败返回错误。|
|**`var_data::var_mgr_res_var_sgl<value_type, var_mgr_alloc> get(var_cont_data::var_index index)`**|`index` 为变量编号。返回变量单例；不存在返回错误。|
|**`var_data::var_mgr_res_var_sgl_const<value_type, var_mgr_alloc> get(var_cont_data::var_index index) const`**|`index` 为变量编号。返回常量变量单例。|
|**`var_data::var_mgr_res_size<size_type> get_size(var_cont_data::var_index index) const`**|`index` 为变量编号。返回变量内容大小；不存在返回错误。|
|**`var_data::var_mgr_res_size<size_type> get_ref(var_cont_data::var_index index) const`**|`index` 为变量编号。返回当前 `ref`；不存在返回错误。|
|**`var_data::var_mgr_res del(var_cont_data::var_index index)`**|`index` 为变量编号。删除变量；`ref` 归零时真正销毁。|
|**`var_data::var_mgr_res del(var_cont_data::var_index index, var_cont_data::var_pos pos_del_begin, var_cont_data::var_read_width width_del, bool is_del_full_span = false)`**|`index` 为变量；`pos_del_begin/width_del` 为删除区间；`is_del_full_span` 为真时若删满整段则连同变量删除。|
|**`bool restore_var(var_cont_data::var_index index, var_cont_data::var_type type, var_cont_data::var_ref ref)`**|`index` 为变量编号；`type` 为类型；`ref` 为恢复的引用计数。返回是否成功。|
|**`void clear() noexcept`**|无参数。清空变量表。不抛异常。|
|**`bool empty() const noexcept`**|无参数。返回是否为空。不抛异常。|
|**`iterator begin() noexcept / end() noexcept`**|无参数。返回迭代器。|
|**`reverse_iterator rbegin() noexcept / rend() noexcept`**|无参数。返回反向迭代器。|

#### 查询、迭代与维护

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`size() const noexcept`** | `size_type` | 记录数量。 |
| **`get_ref_total()`** | `引用计数引用` | 返回全部变量记录的累计引用，限定随调用对象传递。 |
| **`get_it(index) / get_it(index) const`** | `var_mgr_res_var_sgl_it<iterator> / var_mgr_res_var_sgl_it<const_iterator>` | 按记录索引获取正向迭代器。 |
| **`cbegin() / cend()`** | `const_iterator` | 取得常量正向边界；常量 `begin()` / `end()` 也返回常量迭代器。 |
| **`crbegin() / crend()`** | `const_reverse_iterator` | 取得常量反向边界。 |
| **`is_valid(it) / rebind(it)`** | `bool / void` | 检查正向或反向迭代器；`rebind` 只接受正向的可变或常量迭代器引用。 |
| **`del_it(where)`** | `var_mgr_res` | 按正向的可变或常量迭代器减少记录引用，归零时删除。 |
| **`shrink_to_fit() / swap(other)`** | `var_mgr_res / void` | 收缩存储或交换表内容。 |
| **`operator=(other) / operator=(std::move(other))`** | `variable_manager&` | 复制或移动赋值。 |
| **`add_set(index, type, pos, width, increase, dense, inserted)`** | `var_mgr_res` | 宽度重载额外输出本次是否创建记录。 |

#### 同步接口

`input` 接受只读 span 或宽度。新增记录从一个引用开始，`increase` 控制现有记录的引用递增。

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`sync_add_set(index, type, pos, input, cursor, increase = true, dense = false)`** | `var_mgr_res` | 添加或修改变量，维护传入的正向游标。额外传入 `bool& inserted` 的重载输出是否新增记录。 |
| **`sync_del(index, cursor)`** | `var_mgr_res` | 按索引减少引用，引用归零时删除并同步游标。 |
| **`sync_del(index, pos, width, cursor, full = false)`** | `var_mgr_res` | 按区间删除内容，按 `full` 决定是否在满足条件时释放整条记录。 |
| **`sync_del_it(where, cursor)`** | `var_mgr_res` | 按可变或常量正向位置删除并维护游标。 |

### var_content

```cpp
template<
    typename type_t,
    typename var_cont_alloc = std::allocator<type_t>>
class var_content;
```

单变量稀疏块存储。

|类型别名|原类型|注释|
|---|---|---|
|**allocator_type**|`var_cont_alloc`|分配器|
|**value_type**|`type_t`|元素类型|
|**size_type**|`std::size_t`|位置/大小类型|

|接口签名|注释|
|---|---|
|**`var_content()`**|无参数。空内容构造。|
|**`var_content(size_type size, value_type var_content_val = value_type())`**|`size` 为元素数量；`var_content_val` 为每个元素的初始值。|
|**`var_cont_data::var_cont_res_span<value_type> read(var_cont_data::var_pos pos_begin, var_cont_data::var_read_width width)`**|`pos_begin` 为字节起点；`width` 为读取宽度。返回区间 span；不存在返回错误。|
|**`var_cont_data::var_cont_res_span<value_type> ensure(var_cont_data::var_pos pos_begin, var_cont_data::var_read_width width)`**|`pos_begin` 为字节起点；`width` 为需要保证的宽度。返回可写 span；可能扩展块。|
|**`var_cont_data::var_cont_res ensure_dense(var_cont_data::var_read_width width_new)`**|`width_new` 为需要连续的宽度；保证 `[0,width_new)`。返回成功/错误。|
|**`var_cont_data::var_cont_res del(var_cont_data::var_pos pos_begin, var_cont_data::var_read_width width)`**|`pos_begin` 为字节起点；`width` 为删除宽度。返回成功/错误。|
|**`var_cont_data::var_cont_res_set<value_type, allocator_type> get()`**|无参数。返回从零开始的单个连续块的可写内容引用；分块内容返回错误。|
|**`var_cont_data::var_cont_res_set_const<value_type, allocator_type> get() const`**|无参数。返回从零开始的单个连续块的常量内容引用；分块内容返回错误。|
|**`bool empty() const`**|无参数。返回是否没有记录任何块。|
|**`bool restore_block(var_cont_data::var_pos pos, std::span<const value_type> data)`**|`pos` 为块起点；`data` 为块内容。反序列化恢复一个块；返回是否成功。|
| **`size() const`** | 逻辑跨度，取到最后一个块的末尾。 |
| **`allocated_size() const noexcept`** | 已分配块包含的元素数总和。 |
| **`capacity() const noexcept`** | 各块内容容量总和。 |
| **`write(pos, source, dense = false)`** | 从 `pos` 写入内容；开启 `dense` 时保证写入所需的连续前缀。返回 `var_cont_res`。 |
| **`get_blocks() const noexcept`** | 取得只读块视图。块结构变化后应重取。 |
| **`shrink_to_fit()`** | 收缩块表和各块容量。返回 `var_cont_res`。 |
| **`restore_block_create(pos, length)`** | 恢复指定长度非零的块并返回可写 span，失败返回空 span。 |
| **`restore_block_empty(pos)`** | 在指定位置恢复零长度块标记，返回是否成功。 |
| **`var_content(allocator) / var_content(other, allocator)`** | 用指定分配器创建空内容，或复制已有内容。 |
| **`var_content(const var_content&) / var_content(var_content&&) / operator=`** | 复制或移动内容。 |

区间删除后，后续位置前移。零长度块会保留块标记，因此 `size() == 0` 与 `empty()` 含义不同。

#### var_block

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`var_block() / var_block(start, allocator)`** | 构造 | 默认初始化，或指定块起点和内容分配器。 |
| **`get_start() / get_data()`** | 位置引用 / 内容向量引用 | 读取起点与内容，引用限定随调用对象传递。 |
| **`get_length() / get_capacity()`** | `size_type` | 返回块的实际元素数与分配容量。 |
| **`set_start(start) / set_data(std::move(data))`** | `void` | 更新块的起点，或接收新的内容向量。 |

## command 层

### command_manager

```cpp
template<
    typename cmd_mgr_alloc = std::allocator<cmd_data::cmd_op_single>>
class command_manager;
```

|类型别名|原类型|注释|
|---|---|---|
|**allocator_type**|`cmd_mgr_alloc`|分配器|
|**value_type**|`cmd_data::cmd_single`|可变命令类型|
|**command_type**|`value_type`|命令类型别名|
|**size_type**|`variable_manager<cmd_op_single, cmd_mgr_alloc>::size_type`|大小类型|
|**index_type**|`cmd_data::cmd_index`|命令索引|
|**index_this_type**|`cmd_data::cmd_mgr_index`|资源实例索引|
|**command_define_id_type**|`cmd_data::cmd_type`|命令定义类型|
|**iterator / reverse_iterator**|命令视图迭代器 / std::reverse_iterator<iterator>|分别正向、反向访问命令|

|接口签名|注释|
|---|---|
|**`command_manager() = default`**|无参数。默认构造，使用默认分配器。|
|**`explicit command_manager(const allocator_type& allocator)`**|`allocator` 为命令表分配器。|
|**`cmd_data::cmd_mgr_res add_set(cmd_data::cmd_index index, cmd_data::cmd_type type, cmd_data::cmd_op_index pos_write_begin, std::span<const cmd_data::cmd_op_single> span_op_write, bool is_increase_ref = true)`**|`index` 为命令编号；`type` 为命令类型；`pos_write_begin` 为操作数起点；`span_op_write` 为操作数内容；`is_increase_ref` 控制引用递增。|
|**`cmd_data::cmd_mgr_res add_set(cmd_data::cmd_index index, cmd_data::cmd_type type, cmd_data::cmd_op_index pos_write_begin, cmd_data::cmd_op_width width_write_fill, bool is_increase_ref = true)`**|同上，用 `width_write_fill` 指定填充宽度。|
|**`cmd_data::cmd_mgr_res_cmd<value_type> get(cmd_data::cmd_index index)`**|`index` 为命令编号。返回可变命令视图；不存在返回错误。|
|**`cmd_data::cmd_mgr_res_size<size_type> get_ref(cmd_data::cmd_index index) const`**|`index` 为命令编号。返回引用计数。|
|**`cmd_data::cmd_mgr_res_size<size_type> get_op_size(cmd_data::cmd_index index) const`**|`index` 为命令编号。返回操作数数量。|
|**`cmd_data::cmd_mgr_res_cmd_single_it<iterator> get_it(cmd_data::cmd_index index)`**|`index` 为命令编号。返回命令迭代器。|
|**`cmd_data::cmd_mgr_res del(cmd_data::cmd_index index)`**|`index` 为命令编号。删除命令。|
|**`del_it(const position_type& position)`**|接受正向或反向迭代器位置。按位置删除命令。|
|**`void clear() noexcept`**|无参数。清空命令表。不抛异常。|
|**`cmd_data::cmd_mgr_res shrink_to_fit()`**|无参数。收缩容量。|
|**`bool empty() const noexcept`**|无参数。返回是否为空。不抛异常。|
|**`iterator begin() / end()`**|无参数。返回迭代器。|


cmd_single 是统一可写视图。get 和命令迭代器通过非 const 管理器取得，const 管理器提供 get_ref、get_op_size 等元信息。反向迭代器使用 std::reverse_iterator。修改 type.get() 直接修改命令类型。移动或替换存储后按绝对索引重新取得视图。

| 同步接口 | 含义 |
|---|---|
| sync_add_set(index,type,begin,input,cursor,increase) | 写入命令并同步 iterator |
| sync_del(index,cursor) / sync_del(index,begin,width,cursor,full) | 删除命令或内容区间 |
| sync_del_it(position,cursor) | 按位置删除并同步 |
| sync_clear(cursor) / sync_shrink_to_fit(cursor) | 清空或收缩后更新传入游标 |

#### 命令容器其他接口

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`size() / get_ref_total() const noexcept`** | `size_type` | 分别取得命令记录数量和累计引用数。 |
| **`rbegin() / rend() noexcept`** | `reverse_iterator` | 取得反向迭代边界。 |
| **`is_valid(position) / rebind(position)`** | `bool / void` | 检查或重绑正向、反向命令迭代器。 |
| **`add_set(index, type, begin, width, increase, inserted)`** | `cmd_mgr_res` | 在宽度重载上输出本次是否创建记录。同步的 `sync_add_set` 也有该输出重载。 |
| **`del(index, begin, width, full = false)`** | `cmd_mgr_res` | 删除命令的操作数区间；满足 `full` 的条件时可释放整条记录。 |
| **`swap(other) noexcept`** | `void` | 交换命令表。 |
| **`command_manager(const command_manager&) / command_manager(command_manager&&) / operator=`** | `构造或赋值` | 复制或移动命令表。 |

## 内核基本语法规则

这一节描述内核真正认识的最小语法单位：

```text
imm_target
var_target
cmd_target
cmd_op_single
cmd_single / cmd_sgl
```

它们不是“指令集语法”，而是内核用于表达“一个操作数从哪里来、指向什么、宽度多少、如何解释”的基础数据结构。

### 类汇编结构

内核不提供文本 parser，但它的数据布局是**类汇编**的：

```text
command  ::= cmd_type operand*
operand  ::= imm | var | cmd
imm      ::= imm_type data[8]
var      ::= var_mgr_index : var_index [begin .. begin+width] @handle_type
cmd      ::= cmd_mgr_index : cmd_index [begin .. begin+width] @handle_type
ip       ::= cmd_mgr_index : cmd_index
```

用更接近汇编的写法表示：

```text
<cmd_type>  var#0:0[0..8]  imm.qword(4)
<cmd_type>  var#0:1[0..8]  cmd#0:2[0..1]
<cmd_type>  var_ptr#0:3    imm.byte(1)
```

这些助记符不是内核语法，只是本文档的阅读记号。内核真正保存的是：

```text
cmd_type
+ cmd_op_single[]
+ 每个 cmd_op_single 的 handle_type / ownership / index / begin / width
```

因此它同时具备两种视角：

|视角|看到什么|
|---|---|
|**汇编视角**|一条命令 = 一个 `cmd_type` + 若干操作数；命令有确定的 `(cmd_set_index, cmd_index)`|
|**数据视角**|命令只是命令池中的一段 `cmd_op_single`；变量只是变量池中的稀疏字节块|

“绝对索引”是这两种视角的连接点：汇编位置用索引表示，数据内容也用索引定位。

### 基础标量

|类型|底层类型|用途|
|---|---|---|
|**var_index**|`std::uint64_t`|变量编号|
|**var_type**|`std::uint64_t`|变量类型标签|
|**var_pos**|`std::uint64_t`|变量内字节位置|
|**var_ref**|`std::uint64_t`|变量引用计数|
|**var_mgr_index**|`std::uint64_t`|变量资源实例编号|
|**var_read_width**|`std::uint64_t`|变量读取宽度（字节）|
|**cmd_index**|`var_index`|命令编号|
|**cmd_type**|`std::uint64_t`|命令类型/定义键|
|**cmd_mgr_index**|`std::uint64_t`|命令资源实例编号|
|**cmd_op_index**|`var_pos`|命令操作数下标|
|**cmd_op_width**|`std::uint64_t`|命令操作数数量|
|**op_var_type**|`std::uint16_t`|变量 handle_type|
|**op_cmd_type**|`std::uint16_t`|命令 handle_type|
|**imm_type**|`std::uint8_t`|立即数类型|
|**cmd_op_type**|`std::uint8_t`|操作数种类|

所有 raw bytes 的数值字段最终都按 `std::uint64_t` 编码；`imm_target::data` 是字节数组，例外。

### 操作数总览

|类型|组成|作用|
|---|---|---|
|**imm_target**|`imm_type type; std::array<cmd_var_base_type, 8> data;`|立即数操作数。`type` 决定有效字节数，`data` 固定 8 字节存储。|
|**var_target**|`op_var_type handle_type; var_mgr_index ownership; var_index index; var_type type; var_pos begin; var_read_width width;`|变量操作数。描述变量池、变量索引、变量内位置和解释方式。|
|**cmd_target**|`op_cmd_type handle_type; var_cmd_mgr_index ownership; var_cmd_index index; var_cmd_type type; var_cmd_begin_pos begin; cmd_op_width width;`|命令操作数。描述命令池、命令索引、命令操作数区间和解释方式。|
|**cmd_op_single**|`std::variant<imm_target, var_target, cmd_target>`|单条操作数，三选一。|
|**cmd_single / rule_kit_cmd_sgl**|`cmd_index index; reference_wrapper<cmd_type> type; span<cmd_op_single> content;`|一条完整命令：命令索引、命令类型引用、操作数视图。|

#### var_target 字段

|字段|类型|单位/含义|
|---|---|---|
|**handle_type**|`op_var_type`|解释模式，见下表|
|**ownership**|`var_mgr_index`|变量资源实例编号|
|**index**|`var_index`|实例内变量编号|
|**type**|`var_type`|用户类型标签|
|**begin**|`var_pos`|变量内起始位置，按字节|
|**width**|`var_read_width`|读取/写入宽度，按字节|

#### cmd_target 字段

|字段|类型|单位/含义|
|---|---|---|
|**handle_type**|`op_cmd_type`|解释模式，见下表|
|**ownership**|`var_cmd_mgr_index`|命令资源实例编号|
|**index**|`var_cmd_index`|实例内命令编号|
|**type**|`var_cmd_type`|命令类型标签|
|**begin**|`var_cmd_begin_pos`|命令内起始位置，按操作数个数|
|**width**|`cmd_op_width`|操作数个数|

#### imm_target 字段

|字段|类型|含义|
|---|---|---|
|**type**|`imm_type`|有效字节数和解释方式|
|**data**|`std::array<std::byte, 8>`|固定 8 字节原始数据|

### handle_type 的含义

`handle_type` 不是 C++ 类型，也不是“句柄地址”，而是**操作数解释模式**。

#### 变量 handle_type

|值|含义|解析行为|
|---|---|---|
|**var_type**|读取变量类型|定位变量后返回变量类型，不读取内容。|
|**var_self**|操作数自身|返回原 operand 的单元素视图。|
|**var_tgt**|变量目标|不做值解引用，通常用于写回/分配目标。|
|**var_val**|变量值|按 `begin/width` 读取变量内容，返回内容 span。|
|**var_ptr**|变量内的指针|从变量 `begin` 处读取 48 字节，按 `var_target` 解码，再解引用到真正的变量。`width` 不参与指针读取。|
|**var_del**|删除变量目标|不做值解引用，通常用于删除操作。|
|**invalid**|无效|解析失败。|

#### 命令 handle_type

|值|含义|解析行为|
|---|---|---|
|**cmd_type**|读取命令类型|定位命令后返回命令类型，不读取操作数。|
|**cmd_self**|命令操作数自身|返回原 operand 的单元素视图。|
|**cmd_tgt**|命令目标|不做值解引用，通常用于写回/分配目标。|
|**cmd_val**|命令操作数|按 `begin/width` 读取命令的 `cmd_op_single` 区间。`width` 以操作数个数计。|
|**cmd_ptr**|变量内的命令指针|从变量 `begin` 读取 48 字节并解码。内层 cmd_type/cmd_self/cmd_val 访问命令；cmd_tgt/cmd_ptr 保留槽字节，解码结果在 indirect。`width` 不参与指针读取。|
|**cmd_del**|删除命令目标|不做值解引用，通常用于删除操作。|
|**invalid**|无效|解析失败。|

### imm_type

|值|有效字节|说明|
|---|---:|---|
|**self**|0|立即数自身，不读取 `data`；用于“把操作数本身作为目标”。|
|**byte**|1|取 `data[0]`。|
|**word**|2|取 `data[0..2)`。|
|**dword**|4|取 `data[0..4)`。|
|**qword**|8|取 `data[0..8)`。|
|**invalid**|—|无效。|

`imm_target::data` 固定为 8 字节；`transform` 只复制这 8 字节，不逐字段做字节序转换。若指令把 `data` 当作数值解释，需要调用方自己保证字节序和宽度约定。

### var 的使用规则

|规则|说明|
|---|---|
|变量表按 `index` 升序|`variable_manager` 使用有序容器，按 `var_index` 查找。|
|变量是稀疏块|`var_content` 由多个 `var_block` 组成，块可以远离 0，块之间可以有空洞。|
|`begin/width` 以字节计|`var_target` 和变量内容读取都使用字节位置/字节宽度。|
|`read` 不扩容|`var_content::read` 只读取已存在区间；区间不存在返回错误。|
|`ensure` 才扩容|需要扩大/创建区间时使用 `var_content::ensure` 或 `ensure_dense`。|
|`var_sgl` 保存 index/type/ref/content|`var_sgl` 是变量单例；`ref` 是引用计数，`content` 是稀疏块。|
|`var_type` 是用户类型标签|内核只存储/传递 `var_type`，不解释它的业务含义；指令实现自行定义类型编号。|
|`cmd_type` 是命令定义键|`cmd_type` 用于在命令定义表中查找执行函数，必须与 `register_instruction` 注册的键一致。|
|`get` 不自动加引用|`variable_manager::get` 只返回变量视图，不增加 `ref`；需要增加引用时走 `add_set`/资源分配路径，不要手动改 `ref`。|
|`var_val` 读内容|`var_val` 用 `begin/width` 读取变量内容，返回 span。|
|`var_type` 只读类型|`var_type` 不读取内容，只返回变量类型。|
|`var_ptr` 是二级变量|变量内容从 begin 起的 48 字节被当作一个 `var_target`，解码后再访问目标变量。|
|`var_self`/`var_tgt`/`var_del` 不解引用|指令拿到的是目标元数据，自己决定如何写回或删除。|
|`ref == 0` 可销毁|引用计数归零后变量才真正从表中移除；不要绕过管理器手动删除。|

### cmd_sgl 的使用规则

此处沿用原文的 cmd_sgl 记号，当前 C++ 类型是 cmd_data::cmd_single，对外别名为 rule_vm::command_view。

|规则|说明|
|---|---|
|`cmd_sgl` 是命令视图|包含 `index`、`type` 引用和 `content` span，不拥有命令存储。|
|`cmd_sgl.index` 是绝对命令索引|与 `cmd_set_index` 一起构成 `instruction_pointer`；跳转/保存/恢复都不依赖指针。|
|cmd_single 是单一可写类型|type 为 std::reference_wrapper<cmd_type>，content 为 std::span<cmd_op_single>。|
|`type` 是引用|指向命令管理器中的类型字段；命令删除/重建后失效。|
|`content` 是操作数视图|指向命令管理器中的 `cmd_op_single` 连续区间；写入/扩容后失效。|
|`begin/width` 以操作数个数计|`cmd_val` 的 `width` 是 `cmd_op_single` 元素数量，不是字节数。|
|`cmd_ptr` 指向变量|`cmd_ptr` 从变量内容读取 48 字节 `cmd_target`，再定位命令。|
|`cmd_type`/`cmd_val` 才解引用命令|`cmd_self`/`cmd_tgt`/`cmd_del` 分别得到原 operand 视图、目标描述符、删除请求。|

### ip 与绝对索引

`instruction_pointer` 保存绝对索引。实际执行位置还维护一个派生命令游标。

```cpp
struct act_cmd_ip
{
    command_set_index cmd_set_index;  // 命令资源实例
    command_index index;              // 实例内命令索引
};
```

|字段|类型|说明|
|---|---|---|
|`cmd_set_index`|`cmd_mgr_index`|命令资源池实例|
|`index`|`cmd_index`|实例内命令编号|

调用栈保存的是 `instruction_pointer` 序列：

```text
stack: [ip_call_site_1, ip_call_site_2, ...]
```

因此：

- 带跳转目标的 `invoke` 将调用点的绝对指令位置入栈；返回时从调用点的后继继续。
- `resume` 用保存的 `instruction_pointer` 继续；
- `save/load` 保存 `instruction_pointer`，加载后仍能定位；
- hook 和错误回调通过 `position.set_ip(ip)` 设置待重定位的指令位置。
- 命令的绝对索引由 `cmd_set_index + cmd_index` 共同确定，不会因为容器扩容而改变。

### cmd_op_type

`cmd_op_type` 用于校验操作数种类，不是 raw 编码：

|值|含义|
|---|---|
|**imm**|只接受立即数|
|**var**|只接受变量目标|
|**cmd**|只接受命令目标|
|**both**|跳过种类限制，仍检查操作数下标|

### 从命令到操作数：一次解析的完整过程

1. 执行器按 position 中的绝对 owner/index 取指并查找 handler。
2. handler 用 call.get_command() 取得命令，检查操作数数量与种类。
3. call.get_location(i) 构造绝对坐标，call.parse(i) 返回 parsed_operand。批量解析传入坐标数组和 parse_slot 数组。
4. 按 handle_type 得到内容、类型号、描述符或删除请求。指针模式先读 48 字节目标，再按对应规则访问间接资源。
5. 运行期使用 call.write 或同步结构接口，变更后重新取得借用视图。

#### parsed_operand 字段

| 字段 | 内容 |
|---|---|
| source | 原始 operand 的引用 |
| access | 字节、类型号、目标描述符、完整 operand 的 span，或 erase_target |
| pointer_slot | 指针模式保存描述符的原始变量字节视图 |
| indirect | 按值保存的解码目标 |

#### 一次解析示例

mov 的目标为变量，源为 qword 立即数。call.parse_operands 接收两个坐标和两个 parse_slot，成功后得到目标变量与立即数字节视图，将两个槽交给 call.write。完整代码见 [demo_manual.cpp](example/demo_manual.cpp)。

分配式批量解析另外接收 preparation_slot。先快照全部描述符，再分配，最后按绝对坐标重新解析。这样，某项分配导致 owner 搬迁时，后续项不会沿用旧命令的 content span。

### write 的规则

| 目标 | 源 | 操作 |
|---|---|---|
| 同类型 span | 同类型 span | 复制 |
| 字节 span | 可编码类型的 span | transform 编码 |
| 可解码类型的 span | 字节 span | transform 解码 |
| 不同类型化 span | 另一种类型 | 返回 type_mismatch |
| erase_target | 删除分支不访问源 | 归一化释放请求 |

先决定 copy、encode 或 decode，再检查类型、长度、溢出和 scratch。重叠复制保留正确方向，重叠转换需要调用方提供独立 scratch。纯转换校验失败时目标不变。write_report 记录是否执行删除，以及写入计划。

#### 删除和批量写回

var_del、cmd_del 在解析时生成请求。write/erase 转交资源释放层。命令宽度为零时按整记录处理，非零时按操作数区间处理。执行中通过 call.erase 或 sync_erase 维护位置。

write_mul 接收目标和源的坐标对，按顺序重新定位每一项。删除分支只需目标。首个失败终止批次，先前成功项保留，资源写入诊断可携带失败项下标。

### 操作数组合语义

内核语法不是“固定指令表”，而是：

```text
目标 + handle_type + 宽度/位置
```

指令 handler 决定这些组合的业务意义。常见组合如下：

|组合|可以达成什么|关键约束|
|---|---|---|
|`imm + qword`|把常量作为操作数|`data` 固定 8 字节；有效宽度由 `imm_type` 决定|
|`imm + self`|把“操作数自身”作为目标，而不是它的数据|不读取 `data`|
|`var_tgt + var_val`|一个目标用于写回，一个目标用于读取|两者都指向变量；`var_val` 按 `begin/width` 读字节|
|`var_type`|读取变量类型，不读内容|变量必须存在|
|`var_self`|让指令拿到当前 operand|不做变量解引用|
|`var_ptr`|变量 → 另一个变量|从 begin 起的 48 字节必须是 `var_target` 的 raw 编码|
|`cmd_type + cmd_val`|先取命令类型，再读取命令操作数|`cmd_val` 的 `width` 是操作数个数|
|`cmd_self`|让指令拿到当前 operand|不做命令解引用|
|`cmd_ptr`|变量 → 命令|从 begin 起的 48 字节必须是 `cmd_target` 的 raw 编码|
|`var_del + cmd_del`|删除变量/命令目标|不做值解引用，由写回/删除路径处理|
|`cmd_val + var_val`|读取命令操作数中的变量操作数|先取得命令操作数，再显式解析选中的描述符|
|间接目标链|由宿主决定是否继续解引用|一次解析不自动追踪整条链|

这些组合的核心思想是：

- `handle_type` 决定“要不要解引用”；
- `ownership/index` 决定“解引用到哪个资源”；
- `begin/width` 决定“读取哪一段”；
- `type` 决定“业务上如何解释”。

### 自修改如何组合出来

自修改不是单独的 API，而是几个基础能力的组合：

1. **拿到当前命令**
   - `call.get_command()` 提供当前 `cmd_sgl`；
   - `cmd_sgl.content` 是当前命令的操作数视图。

2. **解析操作数**
   - `call.parse` 把 operand 解析为 parsed_operand；
   - `var_val` / `cmd_val` 可以读取要修改的目标内容；
   - `var_tgt` / `cmd_tgt` 可以拿到写回目标。

3. **写回数据**
   - `call.write` 写已有变量/命令目标；
   - 运行期新建/扩容变量、命令用 `call.allocate` / `call.release`；
   - `add_variable` / `add_command` 是装载期写入接口，运行期不使用。

4. **改变后续执行**
   - 写变量可以改变后续 `var_val` 读到的内容；
   - 写命令可以改变后续取指到的 `cmd_type` 和操作数；
   - `cmd_ptr` / `var_ptr` 可以把“改哪一个”也变成数据；
   - `resume` / 下一次 `run` 从新的 ip 继续。

因此，一条 handler 可以做到：

```text
读取当前命令
→ 解析出一个 var_tgt
→ 生成新的 raw bytes
→ 写回变量
→ 后续命令读到新值
```

也可以做到：

```text
读取当前命令
→ 解析出一个 cmd_tgt
→ 生成新的操作数
→ 写回命令
→ 后续取指执行新指令
```

旧的命令视图和解析视图可能因修改失效。同步操作更新外部 position，重新调用 call.get_command() 按当前执行身份取得视图；已删记录会报告不存在。

### 指令自动生成

“指令自动生成”同样不是单独接口，而是“操作数 + 命令类型 + 命令写入”的组合：

```text
imm_target / var_target / cmd_target
        ↓ transform
raw bytes
        ↓ 装载期 add_variable / add_command / 运行期 allocate + release
变量内容 / 命令内容
        ↓ cmd_ptr / cmd_val
下一次解析或执行
```

可以这样理解：

|层级|数据|生成方式|
|---|---|---|
|操作数|`cmd_op_single`|用 `imm_target` / `var_target` / `cmd_target` 构造|
|raw 操作数|56 字节|`rule_vm::transform::encode`|
|命令|`cmd_sgl`|装载期 `add_command`；运行期 `allocate` / `release`|
|变量中的指令指针|48 字节|把 `cmd_target`/`var_target` 编码后写入变量|
|执行入口|`instruction_pointer`|`run` / `resume` 指定从哪条命令开始|

这带来两个能力：

- **规则生成规则**：handler 在运行期用 `call.allocate` 和同步写入构造新命令或扩容操作数，后续执行新命令；
- **规则生成数据**：handler 可以构造新的变量内容或 raw 目标，写入变量池，供后续 `var_val`/`var_ptr` 使用。

生成出来的命令仍然是普通命令：它的 `cmd_type` 必须能在命令定义表中找到 handler，否则执行时会按“命令定义不存在”结束。

### 裸字节序列化布局

所有 raw bytes 字段使用：

```cpp
using raw_bytes_base_field_type = std::uint64_t;
constexpr std::endian RAW_BYTES_ORDER = std::endian::big;
```

每个 `uint64_t` 字段在写入前会按大端转换；读取时再转回本机字节序。

|对象|raw 大小|布局|
|---|---:|---|
|`var_cmd_type`（类型字段）|8|一个 uint64|
|`var_target`|48|`handle_type, ownership, index, type, begin, width` 六个 uint64|
|`cmd_target`|48|`handle_type, ownership, index, type, begin, width` 六个 uint64|
|`imm_target`|16|`type` 一个 uint64 + `data` 8 字节|
|`cmd_op_single`|56|变体 tag 一个 uint64 + 最大目标 48 字节|

`cmd_op_single` 的变体 tag 是 `variant::index()`：

|tag|类型|
|---:|---|
|0|imm_target|
|1|var_target|
|2|cmd_target|

注意：

- `var_target` / `cmd_target` 的每个字段单独大端转换；
- `imm_target::data` 是原始字节数组，不做逐字段转换；
- `cmd_op_single` 的 tag 也按大端写入；
- raw 大小是固定值，不随实际有效内容缩短；
- `transform` 只要求输出 span 至少达到对应 raw 大小，不会自动扩容。

### transform 规则

|接口|方向|规则|
|---|---|---|
|**rule_vm::transform::encode**|目标 → raw|要求输出 span 足够大；按固定布局写入；imm 复制 8 字节 data，var/cmd 写六个大端字段。|
|**rule_vm::transform::decode**|raw → 目标|要求输入 span 足够大；校验 `handle_type`/`imm_type` 范围；按固定布局读取。|
|**rule_vm::transform::encode<cmd_op_single>**|操作数 → raw|先写 tag，再写对应目标；总大小 56 字节。|
|**rule_vm::transform::decode<cmd_op_single>**|raw → 操作数|先读 tag，再按 tag 解码 imm/var/cmd。|

`transform` 不做以下事情：

- 不分配资源；
- 不校验 `ownership/index` 是否真实存在；
- 不校验 `begin/width` 是否落在变量/命令内；
- 不自动扩展输出 span；
- 不修改目标之外的字节。

这些检查属于 `rule_parse` / `rule_write` / `rule_alloc`。

### 使用顺序

在装载期，先编码一个指向变量 1 的描述符，再把编码写到变量 0 的指针槽。以 var_ptr 访问变量 0 的指令会根据这段描述符读出变量 1。

~~~cpp
std::monostate user;
rule_vm::rule_kit<> kit(user);
rule_vm::variable_target target(rule_vm::variable_mode::var_val, 0, 1, 0, 0, 8);
std::array<std::byte, cmd_data::RAW_BYTES_SIZE_VAR_TARGET> raw{};
const std::array<std::byte, 8> data{};

if (!rule_vm::codec::encode(target, raw))
    return 1;

if (!kit.add_variable(0, 0, 0, 0, raw) || !kit.add_variable(0, 1, 0, 0, data))
    return 1;
~~~

raw 编码的是目标描述符，data 才是被读变量本身的内容。开始执行之后，修改容器结构应通过同步接口。

## resource 层

### resource

```cpp
template<typename type_t>
class resource;
```

|类型别名|原类型|注释|
|---|---|---|
|**allocator_type**|`type_t::allocator_type`|分配器|
|**unexpected_error_type**|`kernel_error`|错误类型|
|**value_type**|`rc_data::rc_sgl<type_t>`|资源单例|
|**resource_type**|`type_t`|资源内容类型|
|**index_type**|`resource_type::index_this_type`|资源实例索引|
|**index_this_type**|`rc_data::rc_index`|资源索引|
|**size_type**|`std::size_t`|大小类型|
|**iterator / const_iterator**|`container_plus<value_type, allocator_rc_set>::iterator`|迭代器|

|接口签名|注释|
|---|---|
|**`resource() = default`**|无参数。默认构造，使用默认分配器。|
|**`explicit resource(const allocator_type& allocator_val)`**|`allocator_val` 为资源表分配器。|
|**`resource(const resource& other_val)`**|`other_val` 为复制源。|
|**`resource(resource&& other_val)`**|`other_val` 为移动源。|

|接口签名|注释|
|---|---|
|**`rc_data::rc_res_inst_ref<value_type> add(index_type index_new, bool is_increase_ref = true)`**|`index_new` 为资源实例编号；`is_increase_ref` 为真时增加引用。返回资源引用。|
|**`rc_data::rc_res_inst_ref<value_type> add(index_type index_new, bool is_increase_ref, bool& is_created)`**|同上；`is_created` 输出是否新建。|
|**`template<typename cursor_type> rc_data::rc_res_inst_ref<value_type> sync_add(index_type index_new, bool is_increase_ref, index_type cursor_owner, cursor_type& it_cursor)`**|`index_new` 为资源编号；`is_increase_ref` 控制引用；`cursor_owner` 为游标所属资源；`it_cursor` 为定位游标。|
|**`template<typename cursor_type> rc_data::rc_res_inst_ref<value_type> sync_add(index_type index_new, bool is_increase_ref, index_type cursor_owner, cursor_type& it_cursor, bool& is_created)`**|同上；`is_created` 输出是否新建。|
|**`rc_data::rc_res_inst_ref<value_type> get(index_type index)`**|`index` 为资源实例编号。返回可变资源引用；不存在返回错误。|
|**`rc_data::rc_res_inst_ref_const<value_type> get(index_type index) const`**|`index` 为资源编号。返回常量资源引用。|
|**`rc_data::rc_res destroy(index_type index)`**|`index` 为资源编号。销毁资源；返回成功/错误。|
|**`template<typename cursor_type> rc_data::rc_res sync_destroy(index_type index, index_type cursor_owner, cursor_type& it_cursor)`**|`index` 为资源编号；`cursor_owner` 为游标所属资源；`it_cursor` 为定位游标。|
|**`template<typename iterator_type> rc_data::rc_res destroy_it(iterator_type&& it)`**|`it` 为资源迭代器。按迭代器销毁。|
|**`void clear() noexcept`**|无参数。清空全部资源。|
|**`rc_data::rc_res shrink_to_fit()`**|无参数。收缩容量。|
|**`void swap(resource& other_val) noexcept`**|`other_val` 为另一个资源表。交换状态；不抛异常。|
|**`bool empty() const noexcept`**|无参数。返回是否为空。不抛异常。|
|**`iterator begin() / end()`**|无参数。返回迭代器。|
|**`size() const noexcept`**|返回资源记录数量。|
|**`cbegin() / cend()`**|返回常量正向边界；常量 `begin()` / `end()` 也返回常量迭代器。|
|**`rbegin() / rend()`**|返回可变反向迭代边界。|
|**`crbegin() / crend()`**|返回常量反向迭代边界。|
|**`is_valid(it) const noexcept`**|检查正向或反向迭代器是否属于本资源容器且有效。|
|**`operator=(other) / operator=(std::move(other))`**|复制或移动赋值。|

`rc_sgl` 保存 `index`、`ref`、`content`；`content` 是变量或命令管理器。

## actuator 层

`actuator` 是解释器。

```cpp
template<
    typename rc_cmd,
    typename stk_t,
    typename cmd_def_set_t,
    typename cb_t,
    typename outer>
    requires act_conc::concept_rc_cmd<rc_cmd>
        && act_conc::concept_act_stk<stk_t, rc_cmd>
        && act_conc::concept_cmd_def_set<cmd_def_set_t, rc_cmd, typename cb_t::call_back_interrupt_info_type, outer>
        && act_conc::concept_call_back<cb_t, rc_cmd, outer>
class actuator;
```

核心成员：

|成员|类型|注释|
|---|---|---|
|**data_outer**|`outer*`|组合回调上下文指针；由 `rule_kit` 构造时传入。|
|**cmd_actuate_set**|`std::reference_wrapper<rc_cmd>`|命令资源池引用；不拥有资源。|
|**stack**|`std::reference_wrapper<stk_t>`|调用栈引用。|
|**cmd_define_set**|`std::reference_wrapper<cmd_def_set_t>`|命令定义表引用。|
|**call_back_set**|`std::reference_wrapper<cb_t>`|回调集合引用。|

公开构造/接口：

|接口签名|注释|
|---|---|
|**`actuator() = delete`**|无参数。禁止默认构造；必须绑定命令池、栈、定义表和回调。|
|**`explicit actuator(rc_cmd& cmd_actuate_set_v, stk_t& stack_v, cmd_def_set_t& cmd_define_set_v, cb_t& call_back_set_v, outer* data_outer_v)`**|`cmd_actuate_set_v` 为命令资源池；`stack_v` 为调用栈；`cmd_define_set_v` 为命令定义表；`call_back_set_v` 为回调集合；`data_outer_v` 为组合 `outer` 指针。|
|**`void set(rc_cmd& rc_cmd_v, stk_t& stack_v, cmd_def_set_t& cmd_define_set_v, cb_t& call_back_set_v, outer* data_outer_v)`**|五个形参含义同上；转发至 `rebind`。|
|**`rebind(commands, stack, definitions, callbacks, outer) noexcept`**|更新执行器所借用的命令池、栈、定义表、回调集合和宿主指针。门面移动后用它绑定本实例的成员。|
|**`void run(const ip_t& ip_begin, bool is_clear_stack = true)`**|`ip_begin` 为起始 ip；`is_clear_stack=true` 先清空调用栈，`false` 保留当前栈。返回 `void`；执行错误通过回调 `is_end` 传递，不捕获异常。|

执行位置由调用方持有。门面各次入口复用其执行器成员。

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`begin(position, ip, clear_stack, ended)`** | `void` | 初始化执行位置并返回结束标志。底层顺序为 `clear_stack` 在 `ended` 之前。 |
| **`step(position, ended)`** | `void` | 推进一个执行步骤，更新位置和结束标志。 |
| **`run(position, ip, clear_stack = true)`** | `void` | 从绝对位置开始执行，将结果位置保存在调用方对象中。 |
| **`resume(position)`** | `void` | 从所给位置继续执行，保留调用栈。 |
| **`set_rc_cmd(commands) / set_cmd_define_set(definitions) / set_call_back_set(callbacks)`** | `void` | 分别重绑命令资源、定义表和回调集合。 |
| **`set_stack(stack) / set_data_outer(outer)`** | `void` | 重绑调用栈或宿主指针。 |
| **`get_rc_command() / get_command_define_set() / get_call_back_set()`** | `引用` | 访问绑定的命令资源、指令定义和回调集合，保留调用对象的限定。 |
| **`get_run_stack_current() / get_data_outer()`** | `引用` | 访问绑定的调用栈或保存的宿主指针。 |
| **`actuator(const actuator&) / operator=(const actuator&)`** | `构造或赋值` | 复制已有绑定，资源仍由调用方持有。 |

执行流程：

```mermaid
flowchart TD
    A[run ip] --> B[读 cmd_set]
    B --> C[取 command iterator]
    C --> D{cmd_def_set 命中?}
    D -->|否| E[报告执行错误]
    D -->|是| F[构造 act_run_param]
    F --> G[hook]
    G -->|exit| H[结束]
    G -->|ip_change| A
    G -->|pass| I[重新确认位置与定义后调用 cmd_def]
    I --> J[act_run_int]
    J -->|next| K[推进 ip]
    J -->|invoke| L[压栈跳转]
    J -->|invoke_end| M[弹栈]
    J -->|error| N[由中断回调决定]
    J -->|exit| H
```

`act_run_int_t`：

```cpp
invalid
next
invoke_end
invoke
error
exit
```

`act_hook_t`：

```cpp
pass
ip_change
exit
```

`act_err_t`：

```cpp
invalid_ip
invalid_ip_end
invalid_ip_begin
invalid_ip_invoke
invalid_ip_stack
invalid_ip_update
invalid_cmd_type
```

### 执行位置与指令指针

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`instruction_pointer() / instruction_pointer(owner, index)`**（底层 `act_cmd_ip`） | `构造` | 保存命令资源索引和该资源内的绝对指令索引。 |
| **`get_cmd_set_index() / get_index()`** | `索引引用` | 读取指令指针的资源索引和命令索引。 |
| **`set_cmd_set_index(owner) / set_index(index)`** | `void` | 修改指令指针的对应索引字段。 |
| **`execution_position() / execution_position(command_set)`**（底层 `act_position`） | `构造` | 建立外部执行位置；带参构造绑定指定命令管理器。 |
| **`get_ip() / get_cmd_it() / get_cmd_set_ptr()`** | `指令指针引用 / 游标引用 / 管理器指针` | 分别取得绝对指令位置、派生游标和当前命令管理器。 |
| **`set_ip(ip) / is_dirty()`** | `void / bool` | 设置待重定位的绝对位置，或检查是否等待重新定位。 |
| **`set_cmd_set(command_set)`** | `void` | 接受命令管理器引用或指针，改变绑定。 |
| **`set_cmd_it(iterator) / settle_cmd_it(ip, iterator)`** | `void` | 更新低层命令游标并清除待定位标记。在同步代码已知游标时使用。 |
| **`refresh_index()`** | `void` | 从有效游标刷新绝对指令中的命令索引。 |

## rule 层

### 完整签名

~~~cpp
namespace rule_vm
{
    template<typename allocator_t = std::allocator<std::byte>>
    class rule;
}
~~~

rule 拥有 allocator、变量池、命令池和调用栈，供未执行程序的构造、查询、解析和修改，也作为 rule_kit 基类。其类型成员包括 allocator_type、variables_type、commands_type、stack_type、ip_type、position_type，均以 storage_types<allocator_t> 的分配器重绑定为基础。

### 构造、存储访问与查询

| 接口签名 | 参数与行为 |
|---|---|
| **`explicit rule(const allocator_type& allocator = {})`** | 使用给定分配器构建空状态，省略时使用默认分配器。 |
| **`get_allocator() const noexcept → const allocator_type&`** | 返回当前分配器的常量引用。 |
| **`get_variables() / get_commands()`** | 返回变量池或命令池引用。常量对象返回常量引用。 |
| **`get_stack()`** | 返回调用栈容器引用，常量对象返回常量引用。 |
| **`get_stack_view()`** | 按值返回 `std::span<ip_type>`，常量重载返回 `std::span<const ip_type>`。视图借用栈存储。 |
| **`get_command(owner, index)`** | 取得指定命令的绝对索引、类型引用及可写操作数视图。 |
| **`get_variable(owner, index, begin, width)`** | 读取指定字节区间，同时返回记录身份、类型引用及引用计数快照。 |

直接复制、移动构造及 `operator=` 均禁用。实例之间使用 `copy_from`、`copy_to`、`move_from` 和 `move_to` 转移状态。

### 静态构建

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`add_command(owner, index, type, input, increase_reference = false)`** | `result<void>` | `owner/index` 定位命令，`type` 为指令编号。`input` 为 `std::span<const operand>`，从操作数位置 0 开始写入。 |
| **`add_variable(owner, index, type, begin, input, increase_reference = false)`** | `result<void>` | `owner/index` 定位变量，`type` 为变量类型标签。`begin` 是字节起点，`input` 为 `std::span<const std::byte>`。 |
| **`clear() noexcept`** | `void` | 清空变量池、命令池和调用栈。在门面上调用时保留指令定义和回调。 |

`owner` 是外层资源索引，`index` 是其中的记录索引。`increase_reference` 控制是否增加已有记录的引用。记录构建失败时撤销本次新建的 owner。输入 span 应在结构修改期间保持有效。

### 解析、分配与写回

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`parse(source)`** | `result<parsed_operand>` | `source` 是 `operand_location`。按 owner、命令与操作数坐标解析。 |
| **`parse_operand(operand& source)`** | `result<parsed_operand>` | 直接解析调用方提供的操作数，结果仍可能借用 `source`。 |
| **`parse_operands(requests, output)`** | `result<std::span<parse_slot>>` | `requests` 为操作数坐标序列，`output` 是调用方提供的结果槽。成功返回有效前缀。 |
| **`parse_allocated(source, increase_owner = true, increase_record = true)`** | `result<parsed_operand>` | 先按两级引用参数准备资源，再按绝对坐标解析单项。 |
| **`parse_allocated_mul(requests, scratch, output)`** | `result<std::span<parse_slot>>` | 设置 `allocation_request` 序列，另传 `preparation_slot` 快照缓冲和 `parse_slot` 输出缓冲。 |
| **`allocate(target, increase_owner = true, increase_record = true)`** | `result<void>` | 由变量或命令目标推导模板参数，确保所需资源存在。 |
| **`release(target)`** | `result<void>` | 由变量或命令目标推导模板参数，按目标模式释放内容或资源。 |
| **`write(target, source, scratch = {})`** | `result<write_report>` | 传入两个已解析操作数。`scratch` 是供重叠转换使用的字节缓冲。 |
| **`erase(target)`** | `result<write_report>` | `target` 是解析得到的 `erase_target`，执行其删除请求。 |
| **`write_mul(requests, scratch = {})`** | `result<std::size_t>` | `requests` 为 `write_request` 序列，逐项解析目标和源坐标。成功返回完成项数，失败前的成功项保留。 |

分配与解析接口末尾直接接受两个布尔参数 `increase_owner` 与 `increase_record`，分别控制外层资源引用与记录引用的增加，两者默认均为 `true`。例如 `allocate(target, false, false)` 表示两级引用都不增加。重复确保已存在的存储时把对应参数传 `false` 以避免重复增加引用，新资源仍获得初始引用。`allocation_request` 对应地把这两项作为独立字段紧随 `allocate` 之后，顺序是 `source`、`allocate`、`increase_owner`、`increase_record`。

### 运行期位置同步

下表中的 `position` 均为调用方提供的 `position_type&`。指令上下文的相应方法会传入当前执行位置。

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`sync_allocate(target, position, increase_owner = true, increase_record = true)`** | `result<void>` | 按目标准备资源，并同步位置中的命令游标。 |
| **`sync_release(target, position)`** | `result<void>` | 释放目标所指资源，同时维护执行位置。 |
| **`sync_parse_allocated(source, position, increase_owner = true, increase_record = true)`** | `result<parsed_operand>` | 从指定坐标准备单项资源、同步位置，再取得解析视图。 |
| **`sync_parse_allocated_mul(requests, scratch, output, position)`** | `result<std::span<parse_slot>>` | 用独立的快照和输出缓冲进行批量准备与解析。 |
| **`sync_write(target, source, position, scratch = {})`** | `result<write_report>` | 使用解析后的源和目标写入，同步处理写入引起的位置变化。 |
| **`sync_erase(target, position)`** | `result<write_report>` | 执行 `erase_target` 删除请求并同步位置。 |
| **`sync_write_mul(requests, position, scratch = {})`** | `result<std::size_t>` | 按坐标逐项写入，并在本批次中维护传入的位置。 |

### 收缩、复制与移动

| 接口签名 | 参数与行为 |
|---|---|
| **`result<void> shrink_to_fit()`** | 收缩变量池、命令池和调用栈容量。操作后按需重新获取借用视图。 |
| **`result<void> copy_from(const rule& other)`** | 深复制 `other` 的程序状态，准备成功后提交。分配器不相等时返回错误。 |
| **`result<void> copy_to(rule& other) const`** | 深复制本实例的变量、命令和调用栈到已构造的 `other`。 |
| **`result<void> move_from(rule&& other)`** | 将 `other` 的变量、命令和调用栈转入本实例，替换本实例的原有状态。 |
| **`result<void> move_to(rule& other)`** | 将本实例的程序状态转入已构造的 `other`。 |

两个实例的分配器必须相等。移动成功后，源的变量、命令和栈为空，可重新构建程序；分配器不匹配时返回 `check_code::allocator_mismatch`，双方状态保留。对同一实例进行复制或移动直接返回成功。

### rule_check

自由函数位于 [rule_check.h](src/kernel/rule/rule_check.h)，适用于已有命令视图的调用方。

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`rule_vm::check_command(view, type, minimum_operands)`** | `result<void>` | 检查命令类型及最低操作数数量。 |
| **`rule_vm::check_operand(view, index, kind, exclude = false)`** | `result<void>` | 检查操作数下标和种类。`exclude` 反转匹配，`both` 只检查下标。 |

### rule_parse

在 [parsing](src/kernel/parsing) 下按纯解析、可选分配和位置适配划分。按绝对坐标解析时先查 owner、命令和操作数。每一阶段错误可携带 source、phase、底层 kernel 或 codec 原因。

低层入口位于 `rule_parse`，表中的 `vars` 和 `cmds` 为宿主传入的资源池。

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`parse_at(vars, cmds, source, codec = {})`** | `result<parsed_operand>` | 按绝对操作数坐标解析单项。 |
| **`parse_operand(vars, cmds, operand, codec = {})`** | `result<parsed_operand>` | 直接解析可修改的操作数，结果可能借用该操作数。 |
| **`parse_mul(vars, cmds, requests, output, codec = {})`** | `result<std::span<output_slot>>` | 按请求批量纯解析，结果写入调用方提供的槽位。 |
| **`parse_allocated(vars, cmds, source, increase_owner = true, increase_record = true, codec = {})`** | `prepared_result<parsed_operand>` | 准备资源后解析单项。 |
| **`parse_allocated_mul(vars, cmds, requests, scratch, output, codec = {})`** | `prepared_result<std::span<output_slot>>` | 分阶段快照、准备资源及批量解析。 |
| **`sync_parse_allocated(vars, cmds, source, position, increase_owner = true, increase_record = true, codec = {})`** | `prepared_result<parsed_operand>` | 同步准备和解析单项。`position` 接受低层命令游标或执行位置。 |
| **`sync_parse_allocated_mul(vars, cmds, requests, scratch, output, position, codec = {})`** | `prepared_result<std::span<output_slot>>` | 同步准备并批量解析；`position` 支持两种同类重载。 |

### rule_transform

在 [transformation](src/kernel/transformation) 下负责纯编解码。独立的 [target_codec](src/kernel/target_codec) 处理目标字段，既用于 transform，也用于指针模式解析。

编码和解码使用调用方缓冲。

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`rule_vm::transform::encode(value, output)`** | `result<void>` | 按目标类型编码到字节 span。 |
| **`rule_vm::transform::decode<type_t>(input)`** | `result<type_t>` | 从字节 span 解出指定类型的值。 |
| **`rule_vm::transform::transform_tgt_to_raw_bytes(value, output)`** | `result<void>` | 与 `encode` 对应的转换入口。 |
| **`rule_vm::transform::transform_raw_bytes_to(input, value)`** | `result<void>` | 解码成功后写入调用方传入的对象。 |
| **`rule_vm::codec::encode(target, bytes)`** | `std::expected<void, codec_error>` | 编码单个变量或命令目标描述符。 |
| **`rule_vm::codec::decode_var(bytes) / rule_vm::codec::decode_cmd(bytes)`** | `std::expected<variable_target, codec_error> / std::expected<command_target, codec_error>` | 按目标类型解码描述符，供指针模式使用。 |

### rule_write

在 [writing](src/kernel/writing) 下分离纯写入计划、复制/编码/解码和资源适配。erase 在资源层执行；同步适配传入命令游标或执行位置。

`rule_write` 及公开别名 `rule_vm::writing` 的调用入口如下。`scratch` 为可选的独立字节缓冲。

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`plan_write<target_type, source_type>(target_count, source_count)`** | `result<write_plan>` | 按元素数量、类型及编码宽度计算写入计划。 |
| **`write_span(target, source, scratch = {}) / write_views(target, source, scratch = {})`** | `result<write_plan>` | 写入类型化 span 或写入视图。 |
| **`write_access(target, source, scratch = {})`** | `result<write_plan>` | 以解析所得的访问视图执行普通写入；删除请求交给资源写入接口。 |
| **`write_parsed(vars, cmds, target, source, scratch = {}) / erase(vars, cmds, target)`** | `resource_result<write_report>` | 写回解析结果或释放删除目标。 |
| **`write_mul(vars, cmds, requests, scratch = {})`** | `resource_result<std::size_t>` | 按请求批量解析并写回。遇错停止，先前完成项保留。 |
| **`sync_write_parsed(vars, cmds, target, source, position, scratch = {}) / sync_erase(vars, cmds, target, position)`** | `resource_result<write_report>` | 同步写回或删除；传入命令游标或执行位置。 |
| **`sync_write_mul(vars, cmds, requests, position, scratch = {})`** | `resource_result<std::size_t>` | 批量写回并维护传入的位置。 |

### rule_alloc

在 [allocation](src/kernel/allocation) 下提供变量与命令的存储准备和释放。错误保留 action、phase、request 和可选 cause。普通重载与位置同步适配分离；成功部分、回滚范围与资源计数由具体操作决定。

低层接口位于 `rule_alloc`，其中 `request` 为变量目标或命令目标。

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`alloc_rc(vars, cmds, request, increase_owner = true, increase_record = true)`** | `rule_alloc::result` | 为目标准备资源。两个布尔参数分别控制所有者引用和记录引用。 |
| **`dealloc_rc(vars, cmds, request)`** | `rule_alloc::result` | 按描述符模式释放记录、区间或资源引用。 |
| **`sync_alloc_rc(vars, cmds, request, position, increase_owner = true, increase_record = true)`** | `rule_alloc::result` | 准备资源并同步传入的命令游标或执行位置。 |
| **`sync_dealloc_rc(vars, cmds, request, position)`** | `rule_alloc::result` | 释放资源并同步传入的命令游标或执行位置。 |

## rule_kit 门面

### 完整签名

~~~cpp
namespace rule_vm
{
    template<typename user_t = std::monostate,
        typename allocator_t = std::allocator<std::byte>>
    class rule_kit;
}
~~~

| 模板参数 | 含义 |
|---|---|
| user_t | 宿主状态类型，handler 从 call.get_user() 访问 |
| allocator_t | 分配器，位于最后，默认 std::allocator<std::byte> |

rule_kit 继承 rule<allocator_t>。构造接收 user_t& 和可选的 const allocator_t&。user 必须比门面活得更久。无需业务状态时，可创建 std::monostate 对象传入。

### 类型成员与内部绑定

| 类型或成员 | 用途 |
|---|---|
| rule_type / allocator_type | 基类和分配器类型 |
| ip_type / position_type | 绝对位置标识和带派生游标的执行位置 |
| rule_kit_cmd_param_type / rule_kit_cmd_res_type | 单次 handler 参数及返回 |
| handler_type / definition_map | 函数指针及命令定义表 |
| call_back_set / actuator_ | 宿主回调设置及持久执行器 |

执行器在构造时引用门面自己的命令池、栈、定义表与适配器。复制或移动后重新绑定目标门面的成员。移动也重新确认源门面的自身绑定，源可继续装载和执行程序。

### 门面函数规则总览

| 接口分区 | 调用场景 | 入口 |
|---|---|---|
| 状态访问 | 读取门面配置、变量、命令或栈 | `get_state` / `get_command` / `get_variable` / `get_stack_view` |
| 静态构建与配置 | 由宿主组装程序、设置回调、注册指令 | `add_command` / `add_variable` / `get_callbacks` / `register_instruction` |
| 静态执行控制 | 由宿主启动、单步或恢复执行 | `begin` / `step` / `run` / `resume` |
| 动态解析与修改 | 在 handler 中检查操作数、解析、分配与写回 | `call.check_operand` / `call.parse` / `call.parse_allocated_mul` / `call.allocate` / `call.write_mul` |
| 位置同步 | 底层调用方持有运行中的 `position`，结构修改时一并更新游标 | `sync_allocate` / `sync_parse_allocated_mul` / `sync_write_mul` |
| 序列化 | 由宿主保存或加载程序状态 | `save` / `load` / `save_file` / `load_file` |
| 辅助 | 复制或移动状态、收缩容器或执行纯转换 | `copy_from` / `copy_to` / `move_from` / `move_to` / `shrink_to_fit` / `rule_vm::transform::encode` / `decode` |

`run` 属于宿主的静态执行入口。执行进入 handler 后，`rule_kit_cmd_param` 提供动态操作并传递该次调用的执行位置。`parse` 也可在宿主准备程序时使用；运行中的结构修改通过 handler 对应方法或显式 `sync_*` 接口同步位置。

### 成员接口

变量、命令、解析、写回等接口继承自 [rule 层](#rule-层)。下表列出门面补充的接口。

#### 构造与状态访问

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`explicit rule_kit(user_t& user, const allocator_t& allocator = {})`** | — | 绑定宿主对象、分配器与本实例执行器。`user` 必须比门面存活更久。 |
| **`get_user()`** | `user_t&` / `const user_t&` | 取得已绑定的宿主状态。常量门面使用常量重载。 |
| **`get_state()`** | `rule_type&` / `const rule_type&` | 取得代表程序状态的基类引用。 |
| **`get_callbacks()`** | `call_back_set&` | 设置或读取本实例的回调指针。 |
| **`get_definitions() const noexcept`** | `const definition_map&` | 查看已有的指令定义。 |
| **复制构造 / 移动构造 / `operator=`** | — | 禁用直接复制与移动；使用后文的状态转移接口。 |

#### 静态配置与命令定义

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`register_instruction(type, handler)`** | `result<void>` | `type` 为查找 handler 用的命令类型编号。注册新定义或替换同编号定义，空指针返回错误。 |
| **`unregister_instruction(type)`** | `void` | 从定义表移除指定命令类型。 |

#### 静态执行控制

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`begin(position, ip, ended, clear_stack = true)`** | `void` | 按 `ip` 初始化调用方的 `position`。`ended` 为可写结束标志，`clear_stack` 决定是否先清栈。 |
| **`step(position, ended)`** | `void` | 推进一次执行步骤，更新同一份位置与结束标志。 |
| **`run(position, ip, clear_stack = true)`** | `void` | 从 `ip` 开始执行，结果位置保存在调用方的 `position` 中。 |
| **`run(ip)`** | `position_type` | 从 `ip` 开始执行，默认清栈，按值返回最终位置。 |
| **`resume(position)`** | `void` | 从调用方持有的执行位置继续，保留现有栈。 |

#### 序列化

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`save(ip, version, output)`** | `result<void>` | `ip` 是要保存的绝对位置，`version` 是应用的 64 位版本号，`output` 为可定位的输出流。 |
| **`load(input, version)`** | `result<ip_type>` | 从输入流校验并恢复状态，返回保存时的绝对位置。 |
| **`save_file(ip, version, path)`** | `result<void>` | 写入 `std::filesystem::path` 指定的二进制文件。 |
| **`load_file(path, version)`** | `result<ip_type>` | 从文件恢复，使用与流接口相同的版本校验和提交规则。 |

加载成功后，用返回的 `ip` 建立新 `position`，调用 `set_ip` 后再 `resume`。保存格式和恢复步骤见 [序列化](#序列化)。

#### 复制与移动

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`copy_from(const rule_kit& other)`** | `result<void>` | 从 `other` 深复制状态、指令定义和回调，保持目标用户引用及执行器绑定。 |
| **`copy_to(rule_kit& other) const`** | `result<void>` | 把本实例的状态复制到目标 `other`，执行相同的分配器检查及提交规则。 |
| **`move_from(rule_kit&& other)`** | `result<void>` | 从 `std::move(other)` 转入变量、命令、调用栈、指令定义和回调。成功后源的这些内容为空。 |
| **`move_to(rule_kit& other)`** | `result<void>` | 将本实例的同一组内容转入已构造的目标 `other`，替换目标的原有内容。 |

目标必须与源类型一致且分配器相等。复制和移动都使用目标原来绑定的宿主对象，因此回调函数会收到目标门面和目标用户状态。如果要继续执行，先按值保存绝对 `ip`，转移后在目标用新的 `position_type` 调用 `set_ip(ip)`，再用 `resume(position)` 保留已转入的调用栈。

### 门面数据结构

#### rule_kit_cmd_param

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`rule_kit_cmd_param(machine, position, executing_ip) noexcept`** | 构造 | 执行器通常构造此对象。手工调用 handler 时传入已构造的门面、执行位置和当前指令的绝对位置引用。 |

##### 当前执行状态

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`get_machine()`** | `context_type&` | 取得当前 `rule_kit`。 |
| **`get_user()`** | `user_t&` | 取得当前门面绑定的宿主对象。 |
| **`get_position()`** | `position_type&` | 取得本次执行的位置，可通过 `set_ip` 请求重新定位。 |
| **`get_ip() const`** | `const ip_type&` | 取得当前正在执行的绝对命令位置。 |
| **`get_location(index) const`** | `operand_location` | 以执行中的命令与给定操作数下标生成绝对坐标。 |
| **`get_command()`** | `result<command_view>` | 按当前执行身份获取命令视图，位置等待重新定位时报告错误。 |

##### 指令校验

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`check_command(type, minimum_operands)`** | `result<void>` | 校验当前命令类型和最低操作数数量。 |
| **`check_operand(index, kind, exclude = false)`** | `result<void>` | 校验指定操作数。`exclude` 可反转种类匹配，`both` 仍校验下标。 |

`get_ip()` 与 `get_location()` 表示正在执行的指令。调用 `get_position().set_ip(...)` 后，位置中的待定位目标仍须由执行器处理。上下文仅在该次指令调用或回调期间有效。

##### 动态解析

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`parse(index)`** | `result<parsed_operand>` | 按当前命令的操作数下标解析单项。 |
| **`parse_operands(requests, output)`** | `result<std::span<parse_slot>>` | 按传入的绝对坐标解析，调用方提供结果槽。 |
| **`parse_allocated(index, increase_owner = true, increase_record = true)`** | `result<parsed_operand>` | 同步准备当前指令的一项操作数，再解析。 |
| **`parse_allocated_mul(requests, scratch, output)`** | `result<std::span<parse_slot>>` | 同步批量准备，并把解析结果写入调用方缓冲。 |

##### 动态资源管理

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`allocate(target, increase_owner = true, increase_record = true)`** | `result<void>` | 按变量或命令目标准备资源，自动同步当前执行位置。 |
| **`release(target)`** | `result<void>` | 释放目标所指资源并同步执行位置。 |

##### 动态写回与删除

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`erase(target)`** | `result<write_report>` | 执行解析产生的删除请求，并同步当前位置。 |
| **`write(target, source, scratch = {})`** | `result<write_report>` | 写入一对已解析操作数，必要时用调用方的字节暂存区。 |
| **`write_mul(requests, scratch = {})`** | `result<std::size_t>` | 按坐标逐项写入，返回完成项数或失败诊断。 |

##### 辅助结果构造

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`static fail(error failure)`** | `result_type` | 生成 `control::error` 指令结果，并保留原始诊断。 |

#### rule_kit_cmd_res

| 成员 | 含义 |
|---|---|
| action | 控制动作，默认 control::next |
| target | 可选绝对 ip |
| diagnostic | 可选 rule_vm::error |

#### variable_view 与 command_view

| 接口 | 视图 | 字段 |
|---|---|---|
| `get_variable(owner, index, begin, width)` | `variable_view` | `owner`、`index`、类型引用 `type`、字节视图 `content`、引用计数快照 `references`。 |
| `get_command(owner, index)` | `command_view` | 命令索引 `index`、类型引用 `type`、可写操作数视图 `content`。 |

查询返回的视图借用内核存储。移动或删除记录后应重新取得视图。

### 操作数缓冲规则

| 对象 | 调用方保存 | 使用范围 |
|---|---|---|
| position | position_type | 控制执行与同步结构操作 |
| 单项结果 | parsed_operand | 包装值拥有描述，内部视图借用实际存储 |
| 批量结果 | std::span<parse_slot> | 有效输出前缀，纯解析失败清空本次输出槽 |
| 批量准备 | std::span<preparation_slot> | 结构变化之前保存描述符 |
| 重叠转换 | std::span<std::byte> | 大小和不重叠性由写入层校验 |

声明一个含两个 parse_slot 的数组即可接收两个操作数。一组缓冲能被下一次传给解析接口的调用覆盖，不同数组独立使用。原始数据的结构变化可能使两组结果同时失效。分配式批量解析的输出与描述符快照需要分开。

### 命令 handler 两种写法

#### 直接 act handler

直接使用 actuator 时，定义表的元素按 act_concept.h 接收 act_data::act_run_param 并返回符合要求的 act_run_int，宿主自行提供回调集合、外部位置和组合状态。读取命令、修改当前位置及管理低层游标的责任随接口一起交给调用方。

#### 门面 handler

rule_kit 接受 rule_kit_cmd_res_type (*)(rule_kit_cmd_param_type&)；call.get_machine() 访问门面，call.get_user() 访问业务状态，call.get_command() 取当前命令。可通过 call.fail 保留底层错误。以纯解析和同步写入实现的完整 mov 示例见 [demo_manual.cpp](example/demo_manual.cpp)。

## 回调参数

### 回调类型表

| 回调 | 函数指针签名 | 参数与行为 |
|---|---|---|
| **`on_interrupt`** | `void (*)(rule_kit_cmd_param_type&, rule_kit_cmd_res_type&, bool&)` | 接收当前指令上下文和 handler 结果。可以调整该结果，通过最后一个引用参数决定是否结束。 |
| **`on_error`** | `void (*)(rule_kit&, position_type&, execution_error, std::optional<kernel_error>, bool&)` | 接收门面、执行位置、执行错误及可选内核原因。最后一个引用参数为结束标志。 |
| **`on_hook`** | `hook_action (*)(rule_kit_cmd_param_type&)` | 在 handler 前观察当前指令，返回 `pass`、`ip_change` 或 `exit`。 |

通过 `kit.get_callbacks()` 设置函数指针。

### on_interrupt

可以读取或修改 action、target、diagnostic，并选择 ended。正常的 next/invoke 等结果继续交给执行器处理；默认遇到 handler 的 error 时结束本次执行。指令回调的 ip 保持当前正在执行的命令身份。

### on_error

参数包含当前 rule_kit、外部执行位置、执行错误枚举、可选的内核原因与结束标志。同一个入口报告资源错误和查表、定位错误。宿主决定是否结束或修复当前位置，执行器没有默认的错误跳过行为。

### on_hook

返回 pass、ip_change 或 exit。若 hook 可改变定义表或正在访问的命令，执行器在调用 handler 前重新确认位置和查表。修改跳转目标时通过 position.set_ip 设置。成功的重定位与目标 handler 的执行发生在不同的 step。

### 空回调

三种配置字段默认 `nullptr`，由门面适配器执行默认策略。可单独替换其中一个函数指针。

### 直接使用执行器时的回调对象

| 对象 | 接口 | 行为 |
|---|---|---|
| `act_run_param` | `act_run_param(position, outer)`；`get_position()`、`get_ip()`、`get_cmd_it()`、`get_data_outer()`；`set_ip(ip)`、`set_cmd_it(it)`、`set_data_outer(outer)` | 供底层 handler 或中断回调读取本次执行位置，并按需更新位置和宿主指针。 |
| `act_run_int` | `act_run_int()`、`act_run_int(type, target)`、`act_run_int(type, current, target, info)`；`get_type()`、`get_ip_current()`、`get_ip_target()`、`get_info()`；`set_type(type)`、`set_ip_current(ip)`、`set_ip_target(target)`、`set_info(info)` | 保存底层 handler 的动作、当前绝对指令、可选跳转目标和附加信息。 |
| `act_hook_param` | `act_hook_param(position, command, outer)`；`get_cmd_sgl()`、`get_position()`、`get_ip()`、`get_cmd_it()`、`get_data_outer()`；`set_ip(ip)`、`set_cmd_it(it)`、`set_data_outer(outer)` | 提供 hook 的执行位置和可选命令视图。 |
| `act_err_param_base` | `act_err_param_base(error, position, outer)`；`get_error()`、`get_position()`、`get_ip()`、`get_data_outer()`；`set_error(error)`、`set_ip(ip)`、`set_data_outer(outer)` | 提供底层执行错误和对应的执行位置。 |
| `act_err_param` | `act_err_param(error, cause, outer, position)`；`get_base()`、`get_error_outer()`、`get_position()`、`get_ip()`；`set_error(error)`、`set_ip(ip)` | 在基本执行错误之外，携带资源层的错误原因。 |

## 公开类型

| 用途 | rule_vm 中的名称 |
|---|---|
| 操作数 | operand / immediate / immediate_kind / operand_kind |
| 变量与命令目标 | variable_target / variable_mode / command_target / command_mode |
| 绝对索引和标签 | owner_index / variable_index / command_index / operand_index / variable_type / command_type |
| 查询视图 | variable_view / command_view |
| 解析 | operand_location / parsed_operand / access_view / parse_slot / preparation_slot / allocation_request |
| 分配与写入 | erase_target / write_request / write_plan / write_report |
| 执行 | instruction_pointer / execution_position / control / hook_action / execution_error |
| 错误 | result / error / error_cause / check_error / check_code / kernel_error |
| 模块错误别名 | parse_error / preparation_error / allocation_error / write_error / resource_write_error / transform_error / codec_error |
| 门面与处理器 | rule / rule_kit / rule_kit_cmd_param / rule_kit_cmd_res / storage_types |

instruction_pointer 和 execution_position 采用默认分配器的类型；自定义分配器时用对应 rule_kit 的 ip_type 和 position_type。字节类型直接使用 std::byte。rule_vm::transform、rule_vm::codec 和 rule_vm::writing 可供独立组合。

## 序列化

### 门面接口

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`save(ip, version, output)`** | `result<void>` | 写入可定位的输出流；`ip` 随调用栈保存。 |
| **`save_file(ip, version, path)`** | `result<void>` | 通过文件路径保存同一格式的状态。 |
| **`load(input, version)`** | `result<ip_type>` | 校验并恢复程序状态；成功返回文件中的绝对指令位置。 |
| **`load_file(path, version)`** | `result<ip_type>` | 从文件加载同一格式的状态。 |

指令函数指针、用户对象和回调代码不写入文件。加载前必须注册存档中出现的命令类型；外部版本由应用维护，应随业务指令/变量解释协议升级。示例使用 SNAPSHOT_VERSION=2，不等于所有应用都应使用 2。

保存过程回填头部，需要可定位的输出流。save_file 直接写目标文件，不提供原子替换或防覆盖策略；发布示例会拒绝覆盖已经存在的演示输出路径，完成后清理演示文件。

### 布局

固定 48 字节头按大端顺序写入：

| 偏移 | 长度 | 字段 |
| --- | --- | --- |
| 0 | 8 | 应用 external_version |
| 8 | 4 | RVM2 标志 0x52564D32 |
| 12 | 4 | header_size=48 |
| 16 | 20 | operand、immediate、var_target、cmd_target、var_base 五个布局描述 |
| 36 | 8 | payload 字节长度 |
| 44 | 4 | payload 标准 CRC32 |

payload 依次保存变量、命令、栈和当前 ip。变量的稀疏块和零长度块标记独立保留；命令操作数使用 1 字节 tag 加变长目标载荷，不是 transform 的固定 56 字节格式。栈记录只包含 owner/index，不保存迭代器和命令集指针。

当前实现使用布局核对拒绝不匹配数据，不能由此推断所有 ABI/编译器组合可直接互换存档。CRC32 检查意外损坏，不是认证协议。旧 RVM1 不支持；早期独立 serialize 生成的非标准 CRC 文件需要重建或显式迁移。

### 恢复执行

1. 新建 rule_kit，绑定目标用户对象并注册所需指令。
2. 加载并检查返回结果。门面在准备状态中读取和校验，失败不替换当前状态。
3. 成功后丢弃旧的 span、引用及 position，用返回的绝对 ip 建立新的 position。
4. 调用 resume，保留从文件恢复的调用栈。不要用默认清栈的 run 代替带栈继续。

[demo_serialize.cpp](example/demo_serialize.cpp) 演示单步暂停后的文件恢复；开发回归还覆盖带调用栈的暂停/保存/加载/返回。成员 actuator 始终绑定目标门面，不从来源复制引用。

校验涵盖版本、格式标志、布局、数量上限、截断、长度、CRC 和命令定义存在性。当前测试对有效存档的每个截断长度执行拒绝检查，并验证旧状态未改变；不能把 CRC 校验视为对任意恶意输入的完整安全证明。

### 模块

| 文件 | 职责 |
|---|---|
| serialize_header.h | 固定文件头、版本和布局字段 |
| serialize_var.h / serialize_cmd.h | 变量池 / 命令池 |
| serialize_stack.h | 调用栈与当前绝对 ip |
| serialize_io.h | 流式计数、原始数据读写、标准 CRC32 |
| serialize_rule.h / serialize_file.h | 状态组合及文件入口 |

每段数据定义与读写代码分开。段内读写不携带宿主的 handler 函数指针或用户对象。

### 底层序列化接口

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`rule_serialize::make_layout<operand_t, imm_t, var_t, cmd_t, base_t>()`** | `serialize_layout` | 生成头部核对使用的五类布局描述。 |
| **`rule_serialize::serialize_state(vars, cmds, stack, ip, version, layout, output)`** | `rule_serialize::result` | 把资源池、栈和绝对位置写到可定位的流。 |
| **`rule_serialize::deserialize_state(vars, cmds, stack, ip, definitions, version, layout, input)`** | `rule_serialize::result` | 向传入的容器恢复状态，调用方负责提供目标存储。需要失败时保留旧状态时，请通过门面加载。 |
| **`rule_serialize_file::save_file(vars, cmds, stack, ip, version, layout, path)`** | `rule_serialize::result` | 向指定路径保存状态。 |
| **`rule_serialize_file::load_file(vars, cmds, stack, ip, definitions, version, layout, path)`** | `rule_serialize::result` | 从指定路径读取到调用方提供的容器。 |

## Example

以下是在内核之上实现的示例指令集与演示。`rule_desg` 属于示例层，不是内核本体。

### rule_desg 的设计

`rule_desg` 不是内核的一部分，而是建立在

```cpp
rule_vm::rule_kit<rule_design::execution_state, allocator_t>
```

之上的**示例指令集 + 文本前端**。它的作用是证明：内核只提供操作数、变量/命令存储、执行和序列化，具体指令语义可以完全由调用方实现。

|文件|职责|
|---|---|
|`example/rule_design/rule_design.h`|`rule_desg` 主体、指令实现、装载/执行包装|
|`example/rule_design/rule_design_alias.h`|`rule_desg_*` 类型别名|
|`example/rule_design/rule_design_data_def.h`|指令/比较/计算枚举|
|`example/rule_design/rule_design_text_parser.h`|文本解析|
|`example/rule_design/rule_design_text_data_def.h`|文本 AST/错误结构|
|`example/rule_design/rule_design_error.h`|`rule_design_error` 与异常|
|`example/rule_design/rule_design_text.h`|文本解析入口聚合|

宿主结构：

~~~text
rule_desg
  ├─ allocator_
  ├─ user_（execution_state，含诊断、步骤预算、解析槽、描述符与 scratch）
  ├─ kernel_（rule_vm::rule_kit<execution_state, allocator_t>）
  └─ entry_（绝对执行入口）
~~~

指令和回调从 call.get_user() 取得宿主状态。文本装载和业务语义位于 example/rule_design，核心库只包含执行机制。

#### 指令集

编号顺序沿用原项目：mov=0、cmp=1、jmp=2、call=3、ret=4、add=5、sub=6、mul=7、div=8、alloc=9、dealloc=10。

| 形式 | 语义 |
| --- | --- |
| mov dst,src | 同步写回；支持命令类型及操作数的自修改，目标不能是立即数 |
| cmp flag,left,right | 比较结果写 flag 第一个字节 |
| jmp target | 无条件跳转，解析器补充条件参数 |
| jmp target,cond,flag | 满足 eq/gt/ge/lt/le/uncond 条件时跳转 |
| call target | 保存调用方后继位置并跳转 |
| ret | 返回调用者；空栈时结束 |
| add/sub/mul/div dst,left,right | 以目标描述符 type 决定数字解释方式 |
| alloc var owner:index:type:begin:width | 确保变量存储存在 |
| alloc cmd owner:index:type:begin:width | 确保命令操作数区间存在 |
| dealloc var owner:index | 释放变量/owner 引用 |
| dealloc cmd owner:index | 释放命令记录/owner 引用 |

alloc/dealloc 还可表示 varptr、cmdptr 等模式，遵从解析器和内核的受支持目标规则。间接目标的存储内容必须正确；它们不是自动递归分配任意引用图的高级指针系统。

cmp 的结果编码为 eq=0、gt=1、lt=3、invalid=6；条件 ge=2、le=4、uncond=5。条件与比较结果是两个不同概念。数字数据由目标描述符的 type 决定：0 无符号整数、1 有符号整数、2 浮点。整数宽度为 1/2/4/8，浮点为 4/8，数据低字节在前。

整数加减乘采用按目标宽度截断的模运算。除零返回运行错误并保持目标内容；最小有符号数除以 -1 按该位宽回绕，避免有符号溢出。浮点比较遇到 NaN 产生 invalid。长字节区间可以进行字典序比较；示例数字算术不接受任意类型化 span 作为数字。

#### 自动分配与工作区

`rule_desg` 是示例宿主组合器，`get_kernel()` 返回其 `rule_kit`。宿主的 execution_state 提供解析槽位、描述符快照与动态 scratch；这些内存不属于内核门面的隐式结果缓存。用户可直接写自己的 handler，采用不同工作区和指令语义。

运行前只为必要的目标准备存储，已存在记录的 type 必须保留，防止模板刚写入的 add/mul 等类型被默认 type=0 覆盖。结构分配前快照当前操作数，分配后重新解析，避免跨 owner 搬迁使用旧命令 span。

文本装载先解析、构建临时状态，然后通过 `get_kernel().copy_from(...)` 提交；语法、装载或版本验证失败不会先清掉旧程序。运行错误与执行位置通过 status().error/cause/location 报告。status().steps 可用于确认执行预算。

#### 指令如何注册

rule_desg 的构造函数按编号调用 register_instruction，把各编号注册到 dispatch。dispatch 读取当前命令的 type 与操作数数量，按语义处理 mov、算术、控制流或者资源操作。执行器只按编号查函数，编号和算术约定属于宿主。

#### 指令实现如何操作内核

mov 用 call.location 获取坐标，经准备与解析将源和目标交给 call.write。算术用字节视图，按目标类型和宽度读值，校验后写回。call/ret 以 control::invoke / invoke_end 表达。不同命令的工作区由 execution_state 提供，结构分配前保留描述符，分配后再解析。

#### 文本前端

文本前端由：

- `rule_desg_text_parser`；
- `rule_desg_text_program`；
- `rule_desg_text_var` / `rule_desg_text_cmd`；
- `rule_desg_text_error`；

组成。

处理流程：

```text
文本
  ↓ parser
text_program（变量块、命令块、变量、命令、start）
  ↓ load_text 装载
临时 rule_desg 的变量池和命令池
  ↓ add_variable / add_command 和 copy_from 提交
内核变量/命令
```

文本语法示例：

```text
defvar 0 {
    var a 0:0:0:0:8 = 6
}

defcmd 0 {
    mov a, 42
    add a, a, 1
    ret
}

start defcmd 0
```

支持的文本元素：

|元素|作用|
|---|---|
|`defvar <mgr> { ... }`|声明变量池和变量|
|`var <name> mgr:index:type:begin:width = ...`|定义变量|
|`defcmd <mgr> { ... }`|声明命令块|
|`label:`|命令标签|
|`start defcmd <mgr>`|指定执行入口|
|`v(...)` / `c(...)`|变量目标 / 命令目标|
|`var_self` / `var_tgt` / `var_val` / `var_ptr` / `var_del`|变量 handle|
|`cmd_self` / `cmd_tgt` / `cmd_val` / `cmd_ptr` / `cmd_del`|命令 handle|

load_text 解析后建立临时状态，创建资源块、变量与命令。成功后提交并更新 entry_，语法或装载失败时保留旧程序。

`load_text_file` 额外处理：

- 文件存在性；
- 文件大小上限；
- BOM；
- UTF-8 校验；
- 文件流错误。



##### 文本与运行预算

| 项目 | 示例宿主默认值 |
| --- | --- |
| 输入文本/文本文件 | 1 MiB |
| 单个声明或隐藏字符串补零宽度 | 16 MiB |
| 声明变量和隐藏字符串的累计内容 | 64 MiB |
| 单个运行期目标 width | 1 Mi（变量为字节，命令为操作数数） |
| 单轮运行累计准备工作量 | 64 Mi，按请求 width 累加 |
| 单轮 handler 步数 | 100000，可 set_step_limit 调整 |
| 重叠写入 scratch | 按所需编码长度准备，拒绝超过 64 MiB |

预算是示例策略，不是内核通用沙箱或完整内存配额。容器、描述符、临时状态和分配器元数据另占内存；批量操作和预算失败可能保留此前成功的结构准备。处理不可信程序时由宿主选择进程隔离与更合适的资源策略。

#### 错误与回调

load_text 和 load_text_file 返回 bool，并通过 text_error 提供行列、错误码和消息。运行通过 status() 查 error、cause、location 和 steps。示例 hook 应用步数预算，错误回调终止执行并保留用于诊断的坐标。

#### 序列化、复制与移动

通过 vm.get_kernel() 调用 save/save_file 和 load/load_file。加载到另一个实例后，从返回 ip 建立 position，再调用 resume；示例的构造会预先注册其业务指令。`rule_desg` 的复制和移动接口也处理文本入口，目标继续使用自己的宿主对象。示例的移动源可通过 `load_text` 或 `load_text_file` 重新装载。

#### 这一层为什么这样设计

文本标签、算术数据解释、预算和具体指令编号都由示例决定。宿主也可只使用 src/rule_kit.h、自行装载命令并编写 handler。example 展示如何把这些能力组合为一门小语言。

### 使用示例：接入 rule_desg

引用 [example/rule_design.h](example/rule_design.h)，构造 rule_design::rule_desg<>。CMake 宿主可链接 rule_vm::rule_vm_example。文本装载接收调用方的 text_error，成功后使用 run_start，手工指定入口也可用 run(ip)。

下面代码与仓库内实际参与构建的示例一致。相对 include 按各示例文件的位置书写，复制到其他位置时相应调整。

#### 示例 1：文本程序装载与运行

按 defvar、defcmd 和 start 装载，mov 将 a 设为 42，add 加 1，最后读得 43。

~~~cpp
#include "demo_common.h"

int main()
{
	rule_vm_demo::machine vm;
	constexpr std::string_view source = R"(
defvar 0 {
    var a 0:0:0:0:8 = 6
}

defcmd 0 {
    mov a, 42
    add a, a, 1
    ret
}

start defcmd 0
)";
	if (!rule_vm_demo::load(vm, source) || !vm.run_start())
		return 1;
	const std::optional<std::uint64_t> value = rule_vm_demo::read_qword(vm, 0, 0);

	return rule_vm_demo::expect("basic_text_program", value.has_value() && *value == 43) ? 0 : 1;
}
~~~

对应文件：[example/demo_basic.cpp](example/demo_basic.cpp)。

#### 示例 2：C++ 直接构造类汇编程序

直接构造 rule_kit 并注册 mov handler。构建变量和两个操作数组成的命令，以宿主数组保存解析结果和 scratch，最终验证 42。

~~~cpp
#include "../src/rule_kit.h"
#include <array>
#include <iostream>

struct application
{
public:
	std::array<rule_vm::parse_slot, 2> parsed;
	std::array<std::byte, 64> scratch{};
};
using machine = rule_vm::rule_kit<application>;

static machine::rule_kit_cmd_res_type move(machine::rule_kit_cmd_param_type& call)
{
	const std::array<rule_vm::operand_location, 2> requests{call.get_location(0), call.get_location(1)};
	application& storage = call.get_user();

	rule_vm::result<std::span<rule_vm::parse_slot>> parsed = call.parse_operands(requests, storage.parsed);

	if (parsed.has_value() == false)
		return call.fail(parsed.error());

	rule_vm::result<rule_vm::write_report> written = call.write(*storage.parsed[0], *storage.parsed[1], storage.scratch);

	if (written.has_value() == false)
		return call.fail(written.error());

	return {};
}

int main()
{
	application app;
	machine vm(app);
	std::array<std::byte, 8> destination{};
	std::array<std::byte, 8> immediate_data{};

	immediate_data[0] = std::byte{42};

	const std::array<rule_vm::operand, 2> operands{
	    rule_vm::variable_target(rule_vm::variable_mode::var_val, 0, 7, 0, 0, 8),
	    rule_vm::immediate(rule_vm::immediate_kind::qword, immediate_data)};

	if (vm.register_instruction(1, &move).has_value() == false || vm.add_variable(0, 7, 0, 0, destination).has_value() == false || vm.add_command(0, 0, 1, operands).has_value() == false)
		return 1;

	machine::position_type position = vm.run({0, 0});
	rule_vm::result<rule_vm::variable_view> value = vm.get_variable(0, 7, 0, 8);

	if (value.has_value() == false)
		return 1;

	std::cout << "destination[0] = " << std::to_integer<unsigned>(value->content[0]) << '\n';
	std::cout << "last command = " << position.get_ip().index << '\n';

	return value->content[0] == std::byte{42} ? 0 : 1;
}
~~~

对应文件：[example/demo_manual.cpp](example/demo_manual.cpp)。

#### 示例 3：自修改

把命令 2 的操作数复制到已有命令 3，再跳转到 3。它原本写 99，改写后写 7。

~~~cpp
#include "demo_common.h"

int main()
{
	rule_vm_demo::machine vm;
	constexpr std::string_view source = R"(
defvar 0 {
    var a 0:0:0:0:8
}

defcmd 0 {
    mov c(0:3:0:0:2), c(0:2:0:0:2)
    jmp c(0:3:0:0:0)
    mov a, 7
    mov a, 99
    ret
}

start defcmd 0
)";
	if (!rule_vm_demo::load(vm, source) || !vm.run_start())
		return 1;
	const std::optional<std::uint64_t> value = rule_vm_demo::read_qword(vm, 0, 0);

	return rule_vm_demo::expect("self_modify_command", value.has_value() && *value == 7) ? 0 : 1;
}
~~~

对应文件：[example/demo_self_modify.cpp](example/demo_self_modify.cpp)。

#### 示例 4：指令自动生成

把模板命令的两个操作数写入原本不存在的命令 10，再跳转执行。结果为 5。

~~~cpp
#include "demo_common.h"

int main()
{
	rule_vm_demo::machine vm;
	constexpr std::string_view source = R"(
defvar 0 {
    var a 0:0:0:0:8
}

defcmd 0 {
    mov c(0:10:0:0:2), c(0:2:0:0:2)
    jmp c(0:10:0:0:0)
    mov a, 5
    ret
}

start defcmd 0
)";
	if (!rule_vm_demo::load(vm, source) || !vm.run_start())
		return 1;
	const std::optional<std::uint64_t> value = rule_vm_demo::read_qword(vm, 0, 0);

	return rule_vm_demo::expect("generated_command", value.has_value() && *value == 5 && vm.get_kernel().get_command(0, 10).has_value()) ? 0 : 1;
}
~~~

对应文件：[example/demo_codegen.cpp](example/demo_codegen.cpp)。

#### 示例 5：序列化、现场保存与恢复

执行第一条指令后暂停，保存外部位置的绝对 ip，从文件加载到另一个实例，再建立新的 position 继续。

~~~cpp
#include "demo_common.h"

int main(int argc, char** argv)
{
	rule_vm_demo::machine origin, restored;
	constexpr std::string_view source = R"(
defvar 0 {
 var a 0:0:0:0:8
}
defcmd 0 {
 mov a, 42
 ret
}
start defcmd 0
)";
	if (!rule_vm_demo::load(origin, source))
		return 1;
	rule_vm_demo::machine::position_type position;
	bool ended = false;

	origin.get_kernel().begin(position, origin.entry(), ended);

	origin.get_kernel().step(position, ended);

	if (ended)
		return 1;
	const std::filesystem::path path = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::current_path() / "rule_vm_new_demo_state.rvm";

	if (std::filesystem::exists(path))
		return 2;
	if (!origin.get_kernel().save_file(position.get_ip(), rule_design::SNAPSHOT_VERSION, path))
		return 3;
	rule_vm::result<rule_vm_demo::machine::ip_type> loaded = restored.get_kernel().load_file(path, rule_design::SNAPSHOT_VERSION);
	std::error_code cleanup;

	std::filesystem::remove(path, cleanup);

	if (!loaded || cleanup)
		return 4;
	position = {};

	position.set_ip(*loaded);

	if (!restored.resume(position))
		return 5;
	return rule_vm_demo::expect("save_load_resume", rule_vm_demo::read_qword(restored, 0, 0) == 42) ? 0 : 1;
}
~~~

对应文件：[example/demo_serialize.cpp](example/demo_serialize.cpp)。

#### 示例 6：快照复制与移动

先用 `copy_to` 复制已装载状态并执行副本。副本结果为 42，原对象仍为 0。再用 `move_to` 把副本转入第三个实例，第三个实例用同一个入口执行，移出的副本命令池为空。

~~~cpp
#include "demo_common.h"

int main()
{
	rule_vm_demo::machine origin, clone, moved;
	constexpr std::string_view source = R"(
defvar 0 {
 var a 0:0:0:0:8
}
defcmd 0 {
 mov a, 42
 ret
}
start defcmd 0
)";
	if (!rule_vm_demo::load(origin, source) || !origin.copy_to(clone) || !clone.run_start())
		return 1;

	const bool copied = rule_vm_demo::expect("copy_snapshot", rule_vm_demo::read_qword(clone, 0, 0) == 42 && rule_vm_demo::read_qword(origin, 0, 0) == 0);

	if (!clone.move_to(moved) || !moved.run_start())
		return 1;

	const bool transferred = rule_vm_demo::expect("move_snapshot", rule_vm_demo::read_qword(moved, 0, 0) == 42 && clone.get_kernel().get_commands().empty());

	return copied && transferred ? 0 : 1;
}
~~~

对应文件：[example/demo_copy.cpp](example/demo_copy.cpp)。

#### 示例 7：错误处理

验证未闭合文本块返回行列诊断，再验证运行时除零，目标值仍为 7。

~~~cpp
#include "demo_common.h"

int main()
{
	rule_vm_demo::machine vm;
	rule_vm_demo::machine::text_error error;

	if (vm.load_text("defvar 0 {\nvar a 0:0:0:0:8\n", error))
		return 1;
	if (!rule_vm_demo::expect("text_error_has_location", error.code != rule_design::rule_design_error::none && error.line != 0))
		return 1;
	constexpr std::string_view source = R"(
defvar 0 {
 var a 0:0:0:0:8 = 7
}
defcmd 0 {
 div a, a, 0
 ret
}
start defcmd 0
)";
	if (!rule_vm_demo::load(vm, source))
		return 1;
	return rule_vm_demo::expect("runtime_division_by_zero", !vm.run_start() && vm.status().error != rule_design::rule_design_error::none && rule_vm_demo::read_qword(vm, 0, 0) == 7) ? 0 : 1;
}
~~~

对应文件：[example/demo_error.cpp](example/demo_error.cpp)。

#### 示例 8：模板代码 + 自生成表达式

`example/programs/jit_expr.rule` 是一个更复杂的例子：

- `defcmd 1` 是**算术模板块**：保存 `add/sub/mul/div` 的模板命令；
- `defcmd 0` 是**生成器**：根据 `op1/op2` 选择模板，把类型和操作数复制到命令 100/101；
- 最后用 `jmp c(cmd_tgt:0:100...)` 执行生成出来的命令；
- 输入 `a=6, b=2, c=3, op1=add, op2=mul`，结果是 `(6 + 2) * 3 = 24`。

模板块的核心片段：

```text
defcmd 1 {
    add tmp, a, b
    sub tmp, a, b
    mul tmp, a, b
    div tmp, a, b
    add r, tmp, c
    sub r, tmp, c
    mul r, tmp, c
    div r, tmp, c
}
```

生成器的核心片段：

```text
defcmd 0 {
    alloc cmd 0:100:0:0:3
    alloc cmd 0:101:0:0:3

    cmp flag, op1, 0
    jmp s1_add, eq, flag
    ...

s1_add:
    mov c(cmd_type:0:100:0:0:0), c(cmd_type:1:0:0:0:0)
    mov c(cmd_val:0:100:0:0:3), c(cmd_val:1:0:0:0:3)
    ...

exec:
    jmp c(cmd_tgt:0:100:0:0:0)
}
```

它同时用到了：

|能力|在这个例子中的体现|
|---|---|
|模板代码|`defcmd 1` 保存 8 条算术模板|
|命令分配|`alloc cmd 0:100:0:0:3`、`0:101`|
|命令类型复制|`mov c(cmd_type:...)`|
|命令操作数复制|`mov c(cmd_val:...)`|
|自修改|改写命令 100/101 的内容|
|自生成|把模板复制成新的可执行命令|
|间接跳转|`jmp c(cmd_tgt:...)`|
|条件选择|`cmp` + `jmp ... eq ...`|

三阶段 [jit_expr3.rule](example/programs/jit_expr3.rule) 用同样的方式求得 (7 - 2) × 3 + 4 = 19。

~~~cpp
#include "demo_common.h"

int main(int argc, char** argv)
{
	rule_vm_demo::machine vm;
	rule_vm_demo::machine::text_error error;
	const std::filesystem::path path = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path(__FILE__).parent_path() / "programs/jit_expr.rule";

	if (!vm.load_text_file(path, error))
	{
		std::cerr << error.line << ':' << error.column << ' ' << error.message << '\n';

		return 1;
	}
	if (!vm.run_start())
	{
		std::cerr << "runtime error=" << static_cast<unsigned>(vm.status().error) << " steps=" << vm.status().steps << " index=" << (vm.status().location ? vm.status().location->command : 99999) << "\n";

		return 2;
	}
	const bool third = path.filename() == "jit_expr3.rule";
	const std::optional<std::uint64_t> value = rule_vm_demo::read_qword(vm, 0, third ? 6 : 4);

	return rule_vm_demo::expect("template_codegen", value == (third ? 19 : 24) && vm.get_kernel().get_command(0, 100).has_value() && vm.get_kernel().get_command(0, 101).has_value()) ? 0 : 1;
}
~~~

对应文件：[demo_template.cpp](example/demo_template.cpp)。

#### 功能与示例对照

|功能|示例|
|---|---|
|模板代码 + 自生成表达式|[示例 8](#示例-8模板代码--自生成表达式)|
|文本装载与执行|[示例 1](#示例-1文本程序装载与运行)|
|类汇编直接构造|[示例 2](#示例-2c-直接构造类汇编程序)|
|自修改命令|[示例 3](#示例-3自修改)|
|自动生成命令|[示例 4](#示例-4指令自动生成)|
|显式 `alloc`|[示例 8](#示例-8模板代码--自生成表达式)|
|文件序列化|[示例 5](#示例-5序列化现场保存与恢复)|
|现场保存与 `resume`|[示例 5](#示例-5序列化现场保存与恢复)|
|快照复制与移动|[示例 6](#示例-6快照复制与移动)|
|文本错误|[示例 7](#示例-7错误处理)|
|运行时错误|[示例 7](#示例-7错误处理)|

### rule_desg 公开接口对照

| 接口 | 返回类型 | 参数与行为 |
|---|---|---|
| **`explicit rule_desg(const allocator_t& allocator = {})`** | — | 绑定内部 `execution_state` 并预先注册示例指令。 |
| **`get_kernel() noexcept`** | `machine_type&` | 取得底层 `rule_kit`，用于手工构建、查询或存档。 |
| **`status() const noexcept`** | `const execution_state&` | 借用宿主的运行诊断，后续运行会重置该状态。 |
| **`set_step_limit(std::size_t limit) noexcept`** | `void` | 改变单轮运行允许的最大 handler 步数。 |
| **`entry() const noexcept`** | `ip_type` | 按值返回文本装载时确定的绝对入口。 |
| **`load_text(std::string_view source, text_error& error)`** | `bool` | 接收 UTF-8 文本内容，失败时填入调用方的错误对象。 |
| **`load_text_file(const std::filesystem::path& path, text_error& error)`** | `bool` | 读取有上限的文本文件，再走同一装载路径。 |
| **`run(const ip_type& ip) / run_start()`** | `bool` | 从显式位置或已装载的入口启动，返回运行是否成功。 |
| **`resume(position_type& position)`** | `bool` | 使用外部执行位置继续，保留调用栈。 |
| **`copy_from(const rule_desg& source)`** | `bool` | 复制门面状态和文本入口，保持目标的宿主对象绑定。 |
| **`copy_to(rule_desg& other) const`** | `bool` | 把门面状态和文本入口复制到目标。 |
| **`move_from(rule_desg&& source)`** | `bool` | 接收源门面状态和文本入口，重置双方的运行诊断和工作区。 |
| **`move_to(rule_desg& other)`** | `bool` | 把当前门面状态和文本入口转给目标，源可重新装载。 |

手工装配通过 `get_kernel().add_variable` 和 `get_kernel().add_command`。二进制存档通过 `get_kernel().save` 和 `get_kernel().load` 或文件重载。文本装载与二进制加载有各自的输入和错误类型。

## 异常捕获

|异常|来源|捕获方式|
|---|---|---|
|**kernel_error_throw**|无法回滚的内核失败|`catch (const kernel_error_throw& error)`；读取 `error.error_code` / `error.error_msg`|
|**rule_design_error_throw**|示例文本解析中不可恢复的失败|`catch (const rule_design_error_throw& error)`；读取 `error.error_code` / `error.error_msg`|
|**std::bad_alloc**|容器扩容/缓冲分配失败|`catch (const std::exception& error)`|
|**std::filesystem_error**|路径/文件状态错误|`catch (const std::exception& error)`|
|**std::ios_base::failure**|流读写错误|`catch (const std::exception& error)`|
|**其它 std::exception**|标准库或分配器|`catch (const std::exception& error)`|

示例侧可以分别捕获 rule_design::rule_design_error_throw、kernel_error_throw 和标准库异常；正常业务诊断仍使用各接口返回值。

正确顺序：

```cpp
try
{
    kit.run({0, 0});
}
catch (const kernel_error_throw& error)
{
    kernel_error code = error.error_code;
    const std::string& message = error.error_msg;
}
catch (const std::exception& error)
{
    const char* message = error.what();
}
```

注意：

- `kernel_error_throw` 不是 `std::exception` 子类；
- 需单独捕获；
- `std::bad_alloc` 属于 `std::exception`；
- `save/load` 的 `std::filesystem::filesystem_error`/流异常属于 `std::exception`。

## 编译与测试

~~~powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
~~~

| 选项 | 默认值 | 用途 |
|---|---|---|
| RULE_VM_BUILD_EXAMPLES | ON | 构建 8 个示例，并注册 9 个运行检查 |
| RULE_VM_INSTALL | ON | 提供头文件安装和 find_package 配置 |

发布源码没有独立测试目录。两阶段、三阶段模板各有一个 CTest 用例。安装后可使用 rule_vm::rule_vm 和 rule_vm::rule_vm_example，外部 CMake 模板在 cmake/。

当前版本在 Windows x64、GCC 16.1.0、C++23、Ninja 下验证。独立发布构建 9/9，开发 Debug 和 Release 各 53/53，67 个内核头和 10 个示例头独立编译通过。安装前缀移动、find_package 与外部模板消费均通过。

## 从原项目迁移

| 原使用方式 | 当前方式 |
| --- | --- |
| rule_kit 长名称类型与参数包装 | rule_vm 命名空间中的 operand、目标、视图、position 等短别名 |
| 门面内部 op_cont 缓存 | 调用方传 parse_slot、preparation_slot 与 scratch |
| cmd_single<const_flag> | 单一可写视图，无 const 模板参数 |
| 改变容器后使用 ex 同步 | 通用 sync_ 系列额外接收引用位置 |
| 批量接口后缀 `_many` | `_mul`，例如 `parse_allocated_mul` 与 `sync_write_mul` |
| 错误依靠全局可变状态 | 结构化结果和诊断；执行错误交给回调 |
| 每次入口建立局部执行器 | actuator_ 成员构造时绑定并复用 |
| 旧长构建入口 | add_variable / add_command / get_command / get_variable |
| 旧 bridge 适配 handler | 直接注册 rule_kit_cmd_param& 的函数指针 |

原本的“存储是数据、绝对索引身份、宿主定义指令、自修改与可序列化”的设计保留。重构改变模块边界和工作区所有权；不是承诺原始源码无需改动即可重新编译。

### 文本示例迁移

example/rule_design 复用原项目的文本语法实现，替换旧 rule_kit 类型引用，改为 std::byte、新版指令结果和同步接口。宿主 runtime 重新接线，提供 `get_kernel()`、文本装载、执行和状态转移接口。

原 basic/manual/codegen/self_modify/copy/serialize/error/template 八类场景都有新的可执行示例。两个原始 JIT 程序继续运行。文本层增加输入/分配/执行预算、阶段提交和显式错误位置；修复原解析器中 \xHH 被按十进制读取及不完整转义被接受的问题。

内核 handler 的输入/输出没有新增长期缓存，示例工作区属于外部用户状态。默认示例算术用低字节优先字节数据；内核 transform 的协议字段和目标描述符仍用大端。迁移旧业务时不能把二者混为一谈。

### 存档

RVM2 的 48 字节头和段结构保留，CRC 算法已改为标准 CRC32。此前独立 serialize 的历史文件可能不兼容；应重新生成或编写有版本标识的迁移工具。外部业务版本必须由应用明确选择，不绕过版本核对来强行读取。

## 注意事项

- 宿主对象必须比绑定它的 `rule_kit` 存活更久。`rule` 和 `rule_kit` 通过已构造实例之间的四个复制、移动接口转移状态。
- 复制或移动要求同类型实例及相等的分配器。执行期间应在宿主侧暂停相关操作，再转移状态。`move_from` 和 `move_to` 成功后，源的程序状态为空。
- `span`、记录引用、迭代器与 `position_type` 中的游标可能借用内核存储或关联容器。修改容器、复制覆盖、移动或加载之后重新取得相关借用；要继续执行，先保存绝对 `ip`，再在目标重建执行位置。
- 解析输出缓冲区由调用者持有。解析结果中的视图借用底层数据；运行期自修改使用 `rule_kit_cmd_param` 或接收当前位置的 `sync_*` 接口，结构修改后按需重新解析操作数。
- 普通检查、解析和存档失败通过 `result` 报告。`run` 通过回调报告执行错误，抛出的 `kernel_error_throw` 与标准异常由宿主分别捕获。
- `load` 校验成功后才替换程序状态，失败时仍可继续使用原状态。加载前由宿主准备指令和回调，加载后使用返回的 `ip` 恢复执行。资源准备与批量写入的失败范围见相应接口。
- 内核不保证线程安全。由宿主串行安排同一实例的执行、转移和修改。

## 开源协议

MIT，详见 [`LICENSE`](LICENSE)。
