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
