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
