#pragma once
#include "../allocation/alloc_position.h"
#include "write_resource.h"

namespace rule_write
{
	template<typename variables, typename commands, typename iterator>
	resource_result<write_report> sync_erase(variables& vars, commands& cmds, const rule_parse::erase_target& target, act_data::act_position<commands, iterator>& position)
	{
		return detail::erase_with(target, [&](const auto& request)
		{
			return rule_alloc::sync_dealloc_rc(vars, cmds, request, position);
		});
	}
	template<typename variables, typename commands, typename iterator>
	resource_result<write_report> sync_write_parsed(variables& vars, commands& cmds, const rule_parse::parsed_operand& target, const rule_parse::parsed_operand& source, act_data::act_position<commands, iterator>& position, std::span<std::byte> scratch = {})
	{
		return detail::write_with(target, source, scratch, [&](const auto& request)
		{
			return rule_alloc::sync_dealloc_rc(vars, cmds, request, position);
		});
	}
	template<typename variables, typename commands, typename iterator>
	resource_result<std::size_t> sync_write_mul(variables& vars, commands& cmds, std::span<const write_request> requests, act_data::act_position<commands, iterator>& position, std::span<std::byte> scratch = {})
	{
		return detail::write_mul_with(vars, cmds, requests, scratch, [&](const auto& request)
		{
			return rule_alloc::sync_dealloc_rc(vars, cmds, request, position);
		});
	}
}
