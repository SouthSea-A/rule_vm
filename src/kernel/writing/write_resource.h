#pragma once
#include "write_parse.h"
#include "../resource/rc.h"
#include "../allocation/alloc.h"

namespace rule_write
{
	struct resource_error
	{
	public:
		std::variant<error, rule_parse::error, rule_alloc::error> cause;
		std::optional<std::size_t> request;
	};
	template<typename type_t>
	using resource_result = std::expected<type_t, resource_error>;
	struct write_request
	{
	public:
		rule_parse::operand_location target;
		rule_parse::operand_location source;
	};
	struct write_report
	{
	public:
		bool erased = false;
		write_plan plan;
	};

	namespace detail
	{
		template<typename release>
		resource_result<write_report> erase_with(const rule_parse::erase_target& target, release&& deallocate)
		{

			return std::visit([&](auto descriptor) -> resource_result<write_report>
			{
				auto request = descriptor.get();

				if constexpr (std::is_same_v<decltype(request), cmd_data::var_target>)
					request.set_handle_type(cmd_data::op_var_type::var_val);
				else
					request.set_handle_type(request.get_width() == 0 ? cmd_data::op_cmd_type::cmd_tgt : cmd_data::op_cmd_type::cmd_val);

				rule_alloc::result outcome = deallocate(request);

				if (outcome.has_value() == false)
					return std::unexpected(resource_error{outcome.error(), std::nullopt});

				return write_report{true, {}};
			}, target.target);
		}
		template<typename release>
		resource_result<write_report> write_with(const rule_parse::parsed_operand& target, const rule_parse::parsed_operand& source, std::span<std::byte> scratch, release&& deallocate)
		{
			if (const rule_parse::erase_target* erased = std::get_if<rule_parse::erase_target>(&target.access))
				return erase_with(*erased, deallocate);

			result<write_plan> outcome = write_access(target.access, source.access, scratch);

			if (outcome.has_value() == false)
				return std::unexpected(resource_error{outcome.error(), std::nullopt});

			return write_report{false, outcome.value()};
		}
		template<typename variables, typename commands, typename release>
		resource_result<std::size_t> write_mul_with(variables& vars, commands& cmds, std::span<const write_request> requests, std::span<std::byte> scratch, release&& deallocate)
		{
			for (std::size_t request_index = 0; request_index < requests.size(); ++request_index)
			{

				const write_request request = requests[request_index];
				rule_parse::result<rule_parse::parsed_operand> target = rule_parse::parse_at(vars, cmds, request.target);

				if (target.has_value() == false)
					return std::unexpected(resource_error{target.error(), request_index});

				resource_result<write_report> outcome = [&]() -> resource_result<write_report>
				{
					if (const rule_parse::erase_target* erased = std::get_if<rule_parse::erase_target>(&target->access))
						return erase_with(*erased, deallocate);

					rule_parse::result<rule_parse::parsed_operand> source = rule_parse::parse_at(vars, cmds, request.source);

					if (source.has_value() == false)
						return std::unexpected(resource_error{source.error(), request_index});

					return write_with(target.value(), source.value(), scratch, deallocate);
				}();

				if (outcome.has_value() == false)
				{
					resource_error failure = outcome.error();
					failure.request = request_index;

					return std::unexpected(failure);
				}
			}

			return requests.size();
		}
	}

	template<typename variables, typename commands>
	resource_result<write_report> erase(variables& vars, commands& cmds, const rule_parse::erase_target& target)
	{
		return detail::erase_with(target, [&](const auto& request)
		{
			return rule_alloc::dealloc_rc(vars, cmds, request);
		});
	}
	template<typename variables, typename commands>
	resource_result<write_report> write_parsed(variables& vars, commands& cmds, const rule_parse::parsed_operand& target, const rule_parse::parsed_operand& source, std::span<std::byte> scratch = {})
	{
		return detail::write_with(target, source, scratch, [&](const auto& request)
		{
			return rule_alloc::dealloc_rc(vars, cmds, request);
		});
	}
	template<typename variables, typename commands>
	resource_result<std::size_t> write_mul(variables& vars, commands& cmds, std::span<const write_request> requests, std::span<std::byte> scratch = {})
	{
		return detail::write_mul_with(vars, cmds, requests, scratch, [&](const auto& request)
		{
			return rule_alloc::dealloc_rc(vars, cmds, request);
		});
	}
	template<typename variables, typename commands, typename cursor>
	resource_result<write_report> sync_erase(variables& vars, commands& cmds, const rule_parse::erase_target& target, rule_alloc::command_cursor<cursor>& position)
	{
		return detail::erase_with(target, [&](const auto& request)
		{
			return rule_alloc::sync_dealloc_rc(vars, cmds, request, position);
		});
	}
	template<typename variables, typename commands, typename cursor>
	resource_result<write_report> sync_write_parsed(variables& vars, commands& cmds, const rule_parse::parsed_operand& target, const rule_parse::parsed_operand& source, rule_alloc::command_cursor<cursor>& position, std::span<std::byte> scratch = {})
	{
		return detail::write_with(target, source, scratch, [&](const auto& request)
		{
			return rule_alloc::sync_dealloc_rc(vars, cmds, request, position);
		});
	}
	template<typename variables, typename commands, typename cursor>
	resource_result<std::size_t> sync_write_mul(variables& vars, commands& cmds, std::span<const write_request> requests, rule_alloc::command_cursor<cursor>& position, std::span<std::byte> scratch = {})
	{
		return detail::write_mul_with(vars, cmds, requests, scratch, [&](const auto& request)
		{
			return rule_alloc::sync_dealloc_rc(vars, cmds, request, position);
		});
	}
}
