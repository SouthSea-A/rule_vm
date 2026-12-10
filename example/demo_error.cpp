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
