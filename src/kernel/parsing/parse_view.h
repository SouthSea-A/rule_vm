#pragma once
#include "parse_data_def.h"

namespace rule_parse
{

	inline const access_view& get_view(const parsed_operand& parsed) noexcept
	{
		return parsed.access;
	}
	inline std::span<std::byte> get_pointer_slot(const parsed_operand& parsed) noexcept
	{
		return parsed.pointer_slot.value_or(std::span<std::byte>{});
	}
}
