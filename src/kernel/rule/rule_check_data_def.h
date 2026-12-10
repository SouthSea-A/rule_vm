#pragma once
#include <cstddef>

namespace rule_vm
{
	enum class check_code
	{
		command_type_mismatch,
		operand_count_mismatch,
		operand_kind_mismatch,
		invalid_position,
		invalid_handler,
		allocator_mismatch,
	};
	struct check_error
	{
	public:
		check_code code;
		std::size_t expected = 0;
		std::size_t actual = 0;
	};
}
