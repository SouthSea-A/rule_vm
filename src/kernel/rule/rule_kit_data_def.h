#pragma once
#include "rule_engine.h"
#include "rule_check.h"

namespace rule_vm
{

	template<typename user_t, typename allocator_t>
	class rule_kit_cmd_param
	{
	public:
		using context_type = rule_kit<user_t, allocator_t>;
		using position_type = typename storage_types<allocator_t>::execution_position;
		using ip_type = typename storage_types<allocator_t>::instruction_pointer;
		using result_type = rule_kit_cmd_res<allocator_t>;

	private:
		context_type& machine_;
		position_type& position_;
		const ip_type& executing_ip_;

	public:
		rule_kit_cmd_param(context_type& machine, position_type& position, const ip_type& executing_ip) noexcept :
		    machine_(machine), position_(position), executing_ip_(executing_ip)
		{
		}

	public:
		context_type& get_machine() noexcept
		{
			return this->machine_;
		}
		user_t& get_user() noexcept
		{
			return this->machine_.get_user();
		}
		position_type& get_position() noexcept
		{
			return this->position_;
		}
		const ip_type& get_ip() const noexcept
		{
			return this->executing_ip_;
		}
		operand_location get_location(operand_index index) const noexcept
		{
			return {this->get_ip().get_cmd_set_index(), this->get_ip().get_index(), index};
		}
		result<command_view> get_command()
		{
			if (this->position_.is_dirty())
				return std::unexpected(error{check_error{check_code::invalid_position}});

			return this->machine_.get_command(this->get_ip().get_cmd_set_index(), this->get_ip().get_index());
		}

	public:
		result<void> check_command(command_type type, std::size_t minimum_operands)
		{
			result<command_view> value = this->get_command();

			if (value.has_value() == false)
				return std::unexpected(value.error());

			return rule_vm::check_command(value.value(), type, minimum_operands);
		}
		result<void> check_operand(operand_index index, operand_kind kind, bool exclude = false)
		{
			result<command_view> value = this->get_command();

			if (value.has_value() == false)
				return std::unexpected(value.error());

			result<void> checked = rule_vm::check_operand(value.value(), index, kind, exclude);

			if (checked.has_value() == false)
				checked.error().source = this->get_location(index);

			return checked;
		}

	public:
		result<parsed_operand> parse(operand_index index)
		{
			if (this->position_.is_dirty())
				return std::unexpected(error{check_error{check_code::invalid_position}, this->get_location(index)});

			return this->machine_.parse(this->get_location(index));
		}
		result<std::span<parse_slot>> parse_operands(std::span<const operand_location> requests, std::span<parse_slot> output)
		{
			return this->machine_.parse_operands(requests, output);
		}
		result<parsed_operand> parse_allocated(operand_index index, bool increase_owner = true, bool increase_record = true)
		{
			return this->machine_.sync_parse_allocated(this->get_location(index), this->position_, increase_owner, increase_record);
		}
		result<std::span<parse_slot>> parse_allocated_mul(std::span<const allocation_request> requests, std::span<preparation_slot> scratch, std::span<parse_slot> output)
		{
			return this->machine_.sync_parse_allocated_mul(requests, scratch, output, this->position_);
		}

	public:
		template<typename target_param_t>
		result<void> allocate(const target_param_t& target, bool increase_owner = true, bool increase_record = true)
		{
			return this->machine_.sync_allocate(target, this->position_, increase_owner, increase_record);
		}
		template<typename target_param_t>
		result<void> release(const target_param_t& target)
		{
			return this->machine_.sync_release(target, this->position_);
		}

	public:
		result<write_report> erase(const erase_target& target)
		{
			return this->machine_.sync_erase(target, this->position_);
		}
		result<write_report> write(const parsed_operand& target, const parsed_operand& source, std::span<std::byte> scratch = {})
		{
			return this->machine_.sync_write(target, source, this->position_, scratch);
		}
		result<std::size_t> write_mul(std::span<const write_request> requests, std::span<std::byte> scratch = {})
		{
			return this->machine_.sync_write_mul(requests, this->position_, scratch);
		}

	public:
		static result_type fail(error failure)
		{
			return {control::error, std::nullopt, std::move(failure)};
		}
	};
}
