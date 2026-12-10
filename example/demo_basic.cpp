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
