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
