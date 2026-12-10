#pragma once
#include "../allocation/alloc_position.h"
#include "parse_alloc.h"

namespace rule_parse
{
	template<typename variables, typename commands, typename iterator, typename decoder = rule_target_codec::decoder>
	prepared_result<parsed_operand> sync_parse_allocated(variables& vars, commands& cmds, operand_location source, act_data::act_position<commands, iterator>& position, bool increase_owner = true, bool increase_record = true, const decoder& codec = {})
	{
		return detail::parse_prepared(vars, cmds, source, [&](const auto& target, bool owner_flag, bool record_flag)
		{
			return rule_alloc::sync_alloc_rc(vars, cmds, target, position, owner_flag, record_flag);
		}, increase_owner, increase_record, codec);
	}
	template<typename variables, typename commands, typename iterator, typename decoder = rule_target_codec::decoder>
	prepared_result<std::span<output_slot>> sync_parse_allocated_mul(variables& vars, commands& cmds, std::span<const allocation_request> requests, std::span<preparation_slot> scratch, std::span<output_slot> output, act_data::act_position<commands, iterator>& position, const decoder& codec = {})
	{
		return detail::parse_prepared_mul(vars, cmds, requests, scratch, output, [&](const auto& target, bool owner_flag, bool record_flag)
		{
			return rule_alloc::sync_alloc_rc(vars, cmds, target, position, owner_flag, record_flag);
		}, codec);
	}
}
