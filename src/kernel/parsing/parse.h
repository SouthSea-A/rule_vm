#pragma once
#include "parse_lookup.h"

namespace rule_parse
{
	namespace detail
	{
		inline parsed_operand parsed(cmd_data::cmd_op_single& operand, access_view access)
		{
			return {std::ref(operand), access, std::nullopt, std::nullopt};
		}

		inline result<parsed_operand> parse_imm(cmd_data::cmd_op_single& operand, cmd_data::imm_target& target)
		{
			if (target.type == cmd_data::imm_type::self)
				return parsed(operand, std::span<cmd_data::cmd_op_single>(&operand, 1));

			std::size_t width = 0;

			switch (target.type)
			{
			case cmd_data::imm_type::byte:
			{
				width = 1;
				break;
			}
			case cmd_data::imm_type::word:
			{
				width = 2;
				break;
			}
			case cmd_data::imm_type::dword:
			{
				width = 4;
				break;
			}
			case cmd_data::imm_type::qword:
			{
				width = 8;
				break;
			}
			default:
			{
				return std::unexpected(make_error(error_code::invalid_mode, phase::direct));
			}
			}

			return parsed(operand, std::span<std::byte>(target.data.data(), width));
		}

		template<typename variables, typename decoder>
		result<parsed_operand> parse_var_ptr(variables& vars, cmd_data::cmd_op_single& operand, const cmd_data::var_target& target, const decoder& codec)
		{
			result<std::span<std::byte>> slot = read_variable(vars, target, cmd_data::RAW_BYTES_SIZE_VAR_TARGET, phase::pointer_slot);

			if (slot.has_value() == false)
				return std::unexpected(slot.error());

			auto decoded = codec.decode_var(slot.value());

			if (decoded.has_value() == false)
				return std::unexpected(make_codec_error(decoded.error(), phase::pointer_slot));

			result<std::span<std::byte>> bytes = read_variable(vars, decoded.value(), decoded.value().width, phase::indirect);

			if (bytes.has_value() == false)
				return std::unexpected(bytes.error());

			return parsed_operand{std::ref(operand), bytes.value(), slot.value(), indirect_target(decoded.value())};
		}

		template<typename variables, typename decoder>
		result<parsed_operand> parse_var(variables& vars, cmd_data::cmd_op_single& operand, cmd_data::var_target& target, const decoder& codec)
		{
			switch (target.handle_type)
			{
			case cmd_data::op_var_type::var_self:
			{
				return parsed(operand, std::span<cmd_data::cmd_op_single>(&operand, 1));
			}
			case cmd_data::op_var_type::var_tgt:
			{
				return parsed(operand, std::span<cmd_data::var_target>(&target, 1));
			}
			case cmd_data::op_var_type::var_del:
			{
				return parsed(operand, erase_target{std::ref(target)});
			}
			case cmd_data::op_var_type::var_type:
			{
				auto record = find_variable(vars, target, phase::direct);

				if (record.has_value() == false)
					return std::unexpected(record.error());

				return parsed(operand, std::span<cmd_data::cmd_type>(&record.value().get().get_type(), 1));
			}
			case cmd_data::op_var_type::var_val:
			{
				result<std::span<std::byte>> bytes = read_variable(vars, target, target.width, phase::direct);

				if (bytes.has_value() == false)
					return std::unexpected(bytes.error());

				return parsed(operand, bytes.value());
			}
			case cmd_data::op_var_type::var_ptr:
			{
				return parse_var_ptr(vars, operand, target, codec);
			}
			default:
			{
				return std::unexpected(make_error(error_code::invalid_mode, phase::direct));
			}
			}
		}

		template<typename variables, typename commands, typename decoder>
		result<parsed_operand> parse_cmd_ptr(variables& vars, commands& cmds, cmd_data::cmd_op_single& operand, const cmd_data::cmd_target& target, const decoder& codec)
		{
			const cmd_data::var_target address(cmd_data::op_var_type::var_val, target.ownership, target.index, target.type, target.begin, cmd_data::RAW_BYTES_SIZE_CMD_TARGET);

			result<std::span<std::byte>> slot = read_variable(vars, address, cmd_data::RAW_BYTES_SIZE_CMD_TARGET, phase::pointer_slot);

			if (slot.has_value() == false)
				return std::unexpected(slot.error());

			auto decoded = codec.decode_cmd(slot.value());

			if (decoded.has_value() == false)
				return std::unexpected(make_codec_error(decoded.error(), phase::pointer_slot));

			const cmd_data::cmd_target& inner = decoded.value();
			access_view view = slot.value();

			switch (inner.handle_type)
			{
			case cmd_data::op_cmd_type::cmd_tgt:
			case cmd_data::op_cmd_type::cmd_ptr:
			{
				break;
			}
			case cmd_data::op_cmd_type::cmd_type:
			case cmd_data::op_cmd_type::cmd_self:
			case cmd_data::op_cmd_type::cmd_val:
			{
				result<cmd_data::cmd_single> command = find_command(cmds, inner, phase::indirect);

				if (command.has_value() == false)
					return std::unexpected(command.error());

				if (inner.handle_type == cmd_data::op_cmd_type::cmd_type)
				{
					view = std::span<cmd_data::cmd_type>(&command.value().type.get(), 1);
				}
				else
				{
					result<std::span<cmd_data::cmd_op_single>> operands = command_range(command.value().content, inner.begin, inner.handle_type == cmd_data::op_cmd_type::cmd_self ? 1 : inner.width, phase::indirect);

					if (operands.has_value() == false)
						return std::unexpected(operands.error());

					view = operands.value();
				}

				break;
			}
			default:
			{
				return std::unexpected(make_error(error_code::invalid_indirect_mode, phase::indirect));
			}
			}

			return parsed_operand{std::ref(operand), view, slot.value(), indirect_target(inner)};
		}

		template<typename variables, typename commands, typename decoder>
		result<parsed_operand> parse_cmd(variables& vars, commands& cmds, cmd_data::cmd_op_single& operand, cmd_data::cmd_target& target, const decoder& codec)
		{
			switch (target.handle_type)
			{
			case cmd_data::op_cmd_type::cmd_self:
			{
				return parsed(operand, std::span<cmd_data::cmd_op_single>(&operand, 1));
			}
			case cmd_data::op_cmd_type::cmd_tgt:
			{
				return parsed(operand, std::span<cmd_data::cmd_target>(&target, 1));
			}
			case cmd_data::op_cmd_type::cmd_del:
			{
				return parsed(operand, erase_target{std::ref(target)});
			}
			case cmd_data::op_cmd_type::cmd_type:
			case cmd_data::op_cmd_type::cmd_val:
			{
				result<cmd_data::cmd_single> command = find_command(cmds, target, phase::direct);

				if (command.has_value() == false)
					return std::unexpected(command.error());

				if (target.handle_type == cmd_data::op_cmd_type::cmd_type)
					return parsed(operand, std::span<cmd_data::cmd_type>(&command.value().type.get(), 1));

				result<std::span<cmd_data::cmd_op_single>> operands = command_range(command.value().content, target.begin, target.width, phase::direct);

				if (operands.has_value() == false)
					return std::unexpected(operands.error());

				return parsed(operand, operands.value());
			}
			case cmd_data::op_cmd_type::cmd_ptr:
			{
				return parse_cmd_ptr(vars, cmds, operand, target, codec);
			}
			default:
			{
				return std::unexpected(make_error(error_code::invalid_mode, phase::direct));
			}
			}
		}
	}

	template<typename variables, typename commands, typename decoder = rule_target_codec::decoder>
	result<parsed_operand> parse_operand(variables& vars, commands& cmds, cmd_data::cmd_op_single& operand, const decoder& codec = {})
	{
		static_assert(std::is_same_v<typename variables::resource_type::value_type, std::byte>);

		return std::visit([&](auto& target) -> result<parsed_operand>
		{
			using type_t = std::remove_cvref_t<decltype(target)>;

			if constexpr (std::is_same_v<type_t, cmd_data::imm_target>)
				return detail::parse_imm(operand, target);
			else if constexpr (std::is_same_v<type_t, cmd_data::var_target>)
				return detail::parse_var(vars, operand, target, codec);
			else
				return detail::parse_cmd(vars, cmds, operand, target, codec);
		}, operand);
	}

	template<typename variables, typename commands, typename decoder = rule_target_codec::decoder>
	result<parsed_operand> parse_at(variables& vars, commands& cmds, operand_location source, const decoder& codec = {})
	{
		result<std::reference_wrapper<cmd_data::cmd_op_single>> operand = detail::locate_operand(cmds, source);

		if (operand.has_value() == false)
			return std::unexpected(operand.error());

		result<parsed_operand> parsed = parse_operand(vars, cmds, operand.value().get(), codec);

		if (parsed.has_value() == false)
			return std::unexpected(detail::with_source(parsed.error(), source));

		return parsed;
	}

	template<typename variables, typename commands, typename decoder = rule_target_codec::decoder>
	result<std::span<output_slot>> parse_mul(variables& vars, commands& cmds, std::span<const operand_location> requests, std::span<output_slot> output, const decoder& codec = {})
	{
		detail::output_transaction transaction(output);

		if (output.size() < requests.size())
			return std::unexpected(detail::make_error(error_code::output_too_small, phase::batch));

		for (std::size_t request_index = 0; request_index < requests.size(); ++request_index)
		{
			result<parsed_operand> parsed = parse_at(vars, cmds, requests[request_index], codec);

			if (parsed.has_value() == false)
			{
				return std::unexpected(parsed.error());
			}

			output[request_index] = parsed.value();
		}

		return transaction.commit(requests.size());
	}
}
