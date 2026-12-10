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
