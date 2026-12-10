#pragma once
#include "parse.h"
#include "../resource/rc.h"
#include "../allocation/alloc.h"

namespace rule_parse
{
	struct allocation_request
	{
	public:
		operand_location source;
		bool allocate = true;
		bool increase_owner = true;
		bool increase_record = true;
	};

	struct prepared_error
	{
	public:
		error parsing;
		std::optional<rule_alloc::error> allocation;
	};

	template<typename type_t>
	using prepared_result = std::expected<type_t, prepared_error>;

	using preparation_slot = std::optional<cmd_data::cmd_op_single>;

	namespace detail
	{
		inline prepared_error from_parse(error failure)
		{
			return {failure, std::nullopt};
		}
		inline prepared_error from_allocation(operand_location source, rule_alloc::error failure)
		{
			return {with_source(make_error(error_code::allocation_failed, phase::prepare, failure.cause), source), failure};
		}

		template<typename prepare>
		rule_alloc::result prepare_operand(const cmd_data::cmd_op_single& operand, bool increase_owner, bool increase_record, prepare&& allocate)
		{
			return std::visit([&](const auto& target) -> rule_alloc::result
			{
				using type_t = std::remove_cvref_t<decltype(target)>;

				if constexpr (std::is_same_v<type_t, cmd_data::imm_target>)
				{
					return {};
				}
				else
				{
					if constexpr (std::is_same_v<type_t, cmd_data::var_target>)
					{
						if (target.handle_type == cmd_data::op_var_type::var_del)
							return {};
					}
					else
					{
						if (target.handle_type == cmd_data::op_cmd_type::cmd_del)
							return {};
					}

					return allocate(target, increase_owner, increase_record);
				}
			}, operand);
		}

		template<typename variables, typename commands, typename prepare, typename decoder>
		prepared_result<parsed_operand> parse_prepared(variables& vars, commands& cmds, operand_location source, prepare&& allocate, bool increase_owner, bool increase_record, const decoder& codec)
		{
			result<std::reference_wrapper<cmd_data::cmd_op_single>> operand = locate_operand(cmds, source);

			if (operand.has_value() == false)
				return std::unexpected(from_parse(operand.error()));

			const cmd_data::cmd_op_single snapshot = operand.value().get();

			rule_alloc::result prepared = prepare_operand(snapshot, increase_owner, increase_record, allocate);

			if (prepared.has_value() == false)
				return std::unexpected(from_allocation(source, prepared.error()));

			result<parsed_operand> parsed = parse_at(vars, cmds, source, codec);

			if (parsed.has_value() == false)
				return std::unexpected(from_parse(parsed.error()));

			return parsed.value();
		}

		template<typename variables, typename commands, typename prepare, typename decoder>
		prepared_result<std::span<output_slot>> parse_prepared_mul(variables& vars, commands& cmds, std::span<const allocation_request> requests, std::span<preparation_slot> scratch, std::span<output_slot> output, prepare&& allocate, const decoder& codec)
		{
			output_transaction transaction(output);

			if (output.size() < requests.size() || scratch.size() < requests.size())
				return std::unexpected(from_parse(make_error(error_code::output_too_small, phase::batch)));

			for (std::size_t request_index = 0; request_index < requests.size(); ++request_index)
			{
				result<std::reference_wrapper<cmd_data::cmd_op_single>> operand = locate_operand(cmds, requests[request_index].source);

				if (operand.has_value() == false)
					return std::unexpected(from_parse(operand.error()));

				scratch[request_index] = operand.value().get();
			}

			for (std::size_t request_index = 0; request_index < requests.size(); ++request_index)
			{
				if (requests[request_index].allocate == false)
					continue;

				rule_alloc::result prepared = prepare_operand(scratch[request_index].value(), requests[request_index].increase_owner, requests[request_index].increase_record, allocate);

				if (prepared.has_value() == false)
					return std::unexpected(from_allocation(requests[request_index].source, prepared.error()));
			}

			for (std::size_t request_index = 0; request_index < requests.size(); ++request_index)
			{
				result<parsed_operand> parsed = parse_at(vars, cmds, requests[request_index].source, codec);

				if (parsed.has_value() == false)
				{
					return std::unexpected(from_parse(parsed.error()));
				}

				output[request_index] = parsed.value();
			}

			return transaction.commit(requests.size());
		}
	}

	template<typename variables, typename commands, typename decoder = rule_target_codec::decoder>
	prepared_result<parsed_operand> parse_allocated(variables& vars, commands& cmds, operand_location source, bool increase_owner = true, bool increase_record = true, const decoder& codec = {})
	{
		return detail::parse_prepared(vars, cmds, source, [&](const auto& target, bool owner_flag, bool record_flag)
		{
			return rule_alloc::alloc_rc(vars, cmds, target, owner_flag, record_flag);
		}, increase_owner, increase_record, codec);
	}
	template<typename variables, typename commands, typename decoder = rule_target_codec::decoder>
	prepared_result<parsed_operand> sync_parse_allocated(variables& vars, commands& cmds, operand_location source, rule_alloc::command_cursor<commands>& cursor, bool increase_owner = true, bool increase_record = true, const decoder& codec = {})
	{
		return detail::parse_prepared(vars, cmds, source, [&](const auto& target, bool owner_flag, bool record_flag)
		{
			return rule_alloc::sync_alloc_rc(vars, cmds, target, cursor, owner_flag, record_flag);
		}, increase_owner, increase_record, codec);
	}
	template<typename variables, typename commands, typename decoder = rule_target_codec::decoder>
	prepared_result<std::span<output_slot>> parse_allocated_mul(variables& vars, commands& cmds, std::span<const allocation_request> requests, std::span<preparation_slot> scratch, std::span<output_slot> output, const decoder& codec = {})
	{
		return detail::parse_prepared_mul(vars, cmds, requests, scratch, output, [&](const auto& target, bool owner_flag, bool record_flag)
		{
			return rule_alloc::alloc_rc(vars, cmds, target, owner_flag, record_flag);
		}, codec);
	}
	template<typename variables, typename commands, typename decoder = rule_target_codec::decoder>
	prepared_result<std::span<output_slot>> sync_parse_allocated_mul(variables& vars, commands& cmds, std::span<const allocation_request> requests, std::span<preparation_slot> scratch, std::span<output_slot> output, rule_alloc::command_cursor<commands>& cursor, const decoder& codec = {})
	{
		return detail::parse_prepared_mul(vars, cmds, requests, scratch, output, [&](const auto& target, bool owner_flag, bool record_flag)
		{
			return rule_alloc::sync_alloc_rc(vars, cmds, target, cursor, owner_flag, record_flag);
		}, codec);
	}
}
