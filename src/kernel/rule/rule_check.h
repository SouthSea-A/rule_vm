#pragma once
#include "rule_data_def.h"

namespace rule_vm
{
	inline result<void> check_command(const command_view& value, command_type type, std::size_t minimum_operands)
	{
		if (value.type.get() != type)
			return std::unexpected(error{check_error{check_code::command_type_mismatch, type, value.type.get()}});
		if (value.content.size() < minimum_operands)
			return std::unexpected(error{check_error{check_code::operand_count_mismatch, minimum_operands, value.content.size()}});

		return {};
	}
	inline result<void> check_operand(const command_view& value, operand_index index, operand_kind kind, bool exclude = false)
	{
		if (index >= value.content.size())
			return std::unexpected(error{check_error{check_code::operand_count_mismatch, index, value.content.size()}});
		if (kind == operand_kind::both)
			return {};

		const std::size_t actual = value.content[index].index();
		const std::size_t expected = static_cast<std::size_t>(kind);

		if ((actual == expected) == exclude)
			return std::unexpected(error{check_error{check_code::operand_kind_mismatch, expected, actual}});

		return {};
	}
}
