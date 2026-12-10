#pragma once
#include "../resource/rc_data_def.h"
#include "parse_data_def.h"
#include <limits>
#include <iterator>

namespace rule_parse::detail
{
	template<typename variables>
	result<std::reference_wrapper<typename std::iterator_traits<typename variables::resource_type::iterator>::value_type>> find_variable(variables& pool, const cmd_data::var_target& target, phase at)
	{
		rc_data::rc_res_inst_ref<typename variables::value_type> owner = pool.get(target.ownership);

		if (owner.has_value() == false)
			return std::unexpected(make_error(error_code::resource_missing, at, owner.error()));

		auto record = owner.value().get().get_content().get(target.index);

		if (record.has_value() == false)
			return std::unexpected(make_error(error_code::record_missing, at, record.error()));

		return record.value();
	}

	template<typename commands, typename target_type>
	result<cmd_data::cmd_single> find_command(commands& pool, const target_type& target, phase at)
	{
		rc_data::rc_res_inst_ref<typename commands::value_type> owner = pool.get(target.ownership);

		if (owner.has_value() == false)
			return std::unexpected(make_error(error_code::resource_missing, at, owner.error()));

		cmd_data::cmd_mgr_res_cmd<cmd_data::cmd_single> record = owner.value().get().get_content().get(target.index);

		if (record.has_value() == false)
			return std::unexpected(make_error(error_code::record_missing, at, record.error()));

		return record.value();
	}

	template<typename variables>
	result<std::span<std::byte>> read_variable(variables& pool, const cmd_data::var_target& target, std::uint64_t width, phase at)
	{
		if (width > std::numeric_limits<std::size_t>::max() || target.begin > std::numeric_limits<std::size_t>::max() - width)
			return std::unexpected(make_error(error_code::range_overflow, at));

		auto record = find_variable(pool, target, at);

		if (record.has_value() == false)
			return std::unexpected(record.error());

		var_cont_data::var_cont_res_span<typename variables::resource_type::value_type> bytes = record.value().get().get_content().read(target.begin, width);

		if (bytes.has_value() == false)
			return std::unexpected(make_error(error_code::content_unavailable, at, bytes.error()));

		return bytes.value();
	}

	inline result<std::span<cmd_data::cmd_op_single>> command_range(std::span<cmd_data::cmd_op_single> operands, std::uint64_t begin, std::uint64_t width, phase at)
	{
		if (width > std::numeric_limits<std::size_t>::max() || begin > operands.size() || width > operands.size() - static_cast<std::size_t>(begin))
			return std::unexpected(make_error(error_code::range_overflow, at));

		return operands.subspan(static_cast<std::size_t>(begin), static_cast<std::size_t>(width));
	}

	template<typename commands>
	result<std::reference_wrapper<cmd_data::cmd_op_single>> locate_operand(commands& pool, operand_location source)
	{
		cmd_data::cmd_target target(cmd_data::op_cmd_type::cmd_val, source.owner, source.command, 0, source.operand, 1);

		result<cmd_data::cmd_single> command = find_command(pool, target, phase::input);

		if (command.has_value() == false)
			return std::unexpected(with_source(command.error(), source));

		if (source.operand >= command.value().content.size())
			return std::unexpected(with_source(make_error(error_code::operand_out_of_range, phase::input), source));

		return std::ref(command.value().content[static_cast<std::size_t>(source.operand)]);
	}
}
