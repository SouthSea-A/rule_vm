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
