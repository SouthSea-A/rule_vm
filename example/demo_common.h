#pragma once
#include "rule_design.h"
#include <iostream>

namespace rule_vm_demo
{
	using machine = rule_design::rule_desg<>;
	inline bool expect(const char* name, bool condition)
	{
		std::cout << name << (condition ? " PASS\n" : " FAIL\n");

		return condition;
	}
	inline bool load(machine& vm, std::string_view source)
	{
		machine::text_error error;

		if (vm.load_text(source, error))
			return true;
		std::cerr << "line=" << error.line << " column=" << error.column << " " << error.message << '\n';

		return false;
	}
	inline std::optional<std::uint64_t> read_qword(machine& vm, rule_vm::owner_index owner, rule_vm::variable_index index)
	{
		rule_vm::result<rule_vm::variable_view> value = vm.get_kernel().get_variable(owner, index, 0, 8);

		if (!value)
			return std::nullopt;
		return rule_design::read_unsigned(value->content);
	}
}
