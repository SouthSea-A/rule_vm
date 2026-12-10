#pragma once
#include "../resource/rc.h"
#include "../command/cmd.h"
#include "../actuator/act.h"
#include "../parsing/parse.h"
#include "../parsing/parse_view.h"
#include "../parsing/parse_alloc.h"
#include "../parsing/parse_position.h"
#include "../writing/write_position.h"
#include "../serialize/serialize_file.h"
#include <cstddef>
#include <memory>
#include <unordered_map>
#include "rule_check_data_def.h"

namespace rule_vm
{
	using operand = cmd_data::cmd_op_single;
	using immediate = cmd_data::imm_target;
	using immediate_kind = cmd_data::imm_type;
	using variable_target = cmd_data::var_target;
	using variable_mode = cmd_data::op_var_type;
	using command_target = cmd_data::cmd_target;
	using command_mode = cmd_data::op_cmd_type;
	using command_type = cmd_data::cmd_type;
	using command_view = cmd_data::cmd_single;
	using owner_index = cmd_data::cmd_mgr_index;
	using command_index = cmd_data::cmd_index;
	using operand_index = cmd_data::cmd_op_index;
	using operand_kind = cmd_data::cmd_op_type;
	using variable_index = var_cont_data::var_index;
	using variable_type = var_cont_data::var_type;
	using operand_location = rule_parse::operand_location;
	using parsed_operand = rule_parse::parsed_operand;
	using access_view = rule_parse::access_view;
	using parse_slot = rule_parse::output_slot;
	using preparation_slot = rule_parse::preparation_slot;
	using allocation_request = rule_parse::allocation_request;
		using write_request = rule_write::write_request;
	using write_report = rule_write::write_report;
	using write_plan = rule_write::write_plan;
	using erase_target = rule_parse::erase_target;
	using control = act_data::act_run_int_t;
	using hook_action = act_data::act_hook_t;
	using execution_error = act_data::act_err_t;
	using kernel_error = ::kernel_error;
	using parse_error = rule_parse::error;
	using preparation_error = rule_parse::prepared_error;
	using allocation_error = rule_alloc::error;
	using write_error = rule_write::error;
	using resource_write_error = rule_write::resource_error;
	using transform_error = rule_transform::error;
	using codec_error = rule_target_codec::error;
	namespace transform = ::rule_transform;
	namespace codec = ::rule_target_codec;
	namespace writing = ::rule_write;

	struct variable_view
	{
	public:
		owner_index owner;
		variable_index index;
		std::reference_wrapper<variable_type> type;
		std::span<std::byte> content;
		var_cont_data::var_ref references;
	};

	using error_cause = std::variant<kernel_error, rule_parse::error, rule_parse::prepared_error, rule_alloc::error, rule_write::error, rule_write::resource_error, check_error>;
	struct error
	{
	public:
		error_cause cause;
		std::optional<operand_location> source = std::nullopt;
	};
	template<typename type_t>
	using result = std::expected<type_t, error>;

	template<typename allocator_t = std::allocator<std::byte>>
	struct storage_types
	{
	public:
		using allocator_type = allocator_t;
		template<typename type_t>
		using allocator_for = typename std::allocator_traits<allocator_t>::template rebind_alloc<type_t>;
		using variables_type = rc_ns::rc_variable<std::byte, allocator_for<std::byte>>;
		using commands_type = rc_ns::rc_command<allocator_for<operand>>;
		using instruction_pointer = act_data::act_cmd_ip<commands_type>;
		using execution_position = act_data::act_position<commands_type, typename commands_type::resource_type::iterator>;
		using stack_type = std::vector<instruction_pointer, allocator_for<instruction_pointer>>;
	};
	using instruction_pointer = storage_types<>::instruction_pointer;
	using execution_position = storage_types<>::execution_position;

	template<typename allocator_t = std::allocator<std::byte>>
	class rule;
	template<typename user_t = std::monostate, typename allocator_t = std::allocator<std::byte>>
	class rule_kit;
	template<typename user_t, typename allocator_t>
	class rule_kit_cmd_param;

	template<typename allocator_t = std::allocator<std::byte>>
	struct rule_kit_cmd_res
	{
	public:
		control action = control::next;
		std::optional<typename storage_types<allocator_t>::instruction_pointer> target = std::nullopt;
		std::optional<error> diagnostic = std::nullopt;
	};

	namespace detail
	{
		template<typename type_t, typename error_t>
		result<type_t> adapt(std::expected<type_t, error_t> outcome)
		{
			if (outcome.has_value() == false)
				return std::unexpected(error{outcome.error()});

			if constexpr (std::is_void_v<type_t>)
			{
				return {};
			}
			else
			{
				return std::move(outcome).value();
			}
		}
		inline void clear_output(std::span<parse_slot> output) noexcept
		{
			for (parse_slot& slot : output)
				slot.reset();
		}
	}
}
