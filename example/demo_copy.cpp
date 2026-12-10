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
