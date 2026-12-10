#pragma once
#include "rule_data_def.h"
#include <utility>

namespace rule_vm
{

	template<typename allocator_t>
	class rule
	{
	public:
		using types = storage_types<allocator_t>;
		using allocator_type = allocator_t;
		using variables_type = typename types::variables_type;
		using commands_type = typename types::commands_type;
		using stack_type = typename types::stack_type;
		using ip_type = typename types::instruction_pointer;
		using position_type = typename types::execution_position;

	private:
		template<typename, typename>
		friend class rule_kit;

	private:
		allocator_type allocator_;
		variables_type variables_;
		commands_type commands_;
		stack_type stack_;

	public:
		explicit rule(const allocator_type& allocator = {}) :
		    allocator_(allocator), variables_(typename types::template allocator_for<std::byte>(allocator)), commands_(typename types::template allocator_for<operand>(allocator)), stack_(typename types::template allocator_for<ip_type>(allocator))
		{
		}
		rule(const rule&) = delete;
		rule(rule&&) = delete;

	private:
		template<typename pool_t, typename modify_t>
		result<void> build(pool_t& pool, owner_index owner, modify_t&& modify)
		{
			bool created = false;
			rc_data::rc_res_inst_ref<typename pool_t::value_type> acquired = pool.add(owner, false, created);

			if (acquired.has_value() == false)
				return std::unexpected(error{acquired.error()});

			auto rollback = [&]
			{
				if (created)
				{
					rc_data::rc_res released = pool.destroy(owner);

					if (released.has_value() == false)
						throw kernel_error_throw(released.error(), "kernel | rule | rule | build | 构建回滚失败，错误不可恢复");
				}
			};

			std::expected<void, kernel_error> changed = [&]
			{
				try
				{
					return modify(acquired->get().content);
				}
				catch (...)
				{
					rollback();

					throw;
				}
			}();

			if (changed.has_value() == false)
			{
				rollback();

				return std::unexpected(error{changed.error()});
			}

			return {};
		}

	public:
		const allocator_type& get_allocator() const noexcept
		{
			return this->allocator_;
		}
		variables_type& get_variables() noexcept
		{
			return this->variables_;
		}
		const variables_type& get_variables() const noexcept
		{
			return this->variables_;
		}
		commands_type& get_commands() noexcept
		{
			return this->commands_;
		}
		const commands_type& get_commands() const noexcept
		{
			return this->commands_;
		}
		stack_type& get_stack() noexcept
		{
			return this->stack_;
		}
		const stack_type& get_stack() const noexcept
		{
			return this->stack_;
		}
		std::span<ip_type> get_stack_view() noexcept
		{
			return this->stack_;
		}
		std::span<const ip_type> get_stack_view() const noexcept
		{
			return this->stack_;
		}
		result<command_view> get_command(owner_index owner, command_index index)
		{
			rc_data::rc_res_inst_ref<typename commands_type::value_type> found = this->commands_.get(owner);

			if (found.has_value() == false)
				return std::unexpected(error{found.error()});

			return detail::adapt(found->get().content.get(index));
		}
		result<variable_view> get_variable(owner_index owner, variable_index index, var_cont_data::var_pos begin, var_cont_data::var_read_width width)
		{
			rc_data::rc_res_inst_ref<typename variables_type::value_type> pool = this->variables_.get(owner);

			if (pool.has_value() == false)
				return std::unexpected(error{pool.error()});

			var_data::var_mgr_res_var_sgl<std::byte, typename variables_type::allocator_type> record = pool->get().content.get(index);

			if (record.has_value() == false)
				return std::unexpected(error{record.error()});

			var_cont_data::var_cont_res_span<std::byte> bytes = record->get().content.read(begin, width);

			if (bytes.has_value() == false)
				return std::unexpected(error{bytes.error()});

			return variable_view{owner, index, std::ref(record->get().type), bytes.value(), record->get().ref};
		}

	public:
		void clear() noexcept
		{
			this->variables_.clear();
			this->commands_.clear();
			this->stack_.clear();
		}
		result<void> add_command(owner_index owner, command_index index, command_type type, std::span<const operand> input, bool increase_reference = false)
		{
			return this->build(this->commands_, owner, [&](typename commands_type::resource_type& manager)
			{
				return manager.add_set(index, type, 0, input, increase_reference);
			});
		}
		result<void> add_variable(owner_index owner, variable_index index, var_cont_data::var_type type, var_cont_data::var_pos begin, std::span<const std::byte> input, bool increase_reference = false)
		{
			return this->build(this->variables_, owner, [&](typename variables_type::resource_type& manager)
			{
				return manager.add_set(index, type, begin, input, increase_reference);
			});
		}

	public:
		result<parsed_operand> parse(operand_location source)
		{
			return detail::adapt(rule_parse::parse_at(this->variables_, this->commands_, source));
		}
		result<parsed_operand> parse_operand(operand& source)
		{
			return detail::adapt(rule_parse::parse_operand(this->variables_, this->commands_, source));
		}
		result<std::span<parse_slot>> parse_operands(std::span<const operand_location> requests, std::span<parse_slot> output)
		{
			return detail::adapt(rule_parse::parse_mul(this->variables_, this->commands_, requests, output));
		}
		result<parsed_operand> parse_allocated(operand_location source, bool increase_owner = true, bool increase_record = true)
		{
			return detail::adapt(rule_parse::parse_allocated(this->variables_, this->commands_, source, increase_owner, increase_record));
		}
		result<std::span<parse_slot>> parse_allocated_mul(std::span<const allocation_request> requests, std::span<preparation_slot> scratch, std::span<parse_slot> output)
		{
			return detail::adapt(rule_parse::parse_allocated_mul(this->variables_, this->commands_, requests, scratch, output));
		}
		template<typename target_param_t>
		result<void> allocate(const target_param_t& target, bool increase_owner = true, bool increase_record = true)
		{
			return detail::adapt(rule_alloc::alloc_rc(this->variables_, this->commands_, target, increase_owner, increase_record));
		}
		template<typename target_param_t>
		result<void> release(const target_param_t& target)
		{
			return detail::adapt(rule_alloc::dealloc_rc(this->variables_, this->commands_, target));
		}
		result<write_report> write(const parsed_operand& target, const parsed_operand& source, std::span<std::byte> scratch = {})
		{
			return detail::adapt(rule_write::write_parsed(this->variables_, this->commands_, target, source, scratch));
		}
		result<write_report> erase(const erase_target& target)
		{
			return detail::adapt(rule_write::erase(this->variables_, this->commands_, target));
		}
		result<std::size_t> write_mul(std::span<const write_request> requests, std::span<std::byte> scratch = {})
		{
			return detail::adapt(rule_write::write_mul(this->variables_, this->commands_, requests, scratch));
		}

	public:
		result<parsed_operand> sync_parse_allocated(operand_location source, position_type& position, bool increase_owner = true, bool increase_record = true)
		{
			return detail::adapt(rule_parse::sync_parse_allocated(this->variables_, this->commands_, source, position, increase_owner, increase_record));
		}
		result<std::span<parse_slot>> sync_parse_allocated_mul(std::span<const allocation_request> requests, std::span<preparation_slot> scratch, std::span<parse_slot> output, position_type& position)
		{
			return detail::adapt(rule_parse::sync_parse_allocated_mul(this->variables_, this->commands_, requests, scratch, output, position));
		}
		template<typename target_param_t>
		result<void> sync_allocate(const target_param_t& target, position_type& position, bool increase_owner = true, bool increase_record = true)
		{
			return detail::adapt(rule_alloc::sync_alloc_rc(this->variables_, this->commands_, target, position, increase_owner, increase_record));
		}
		template<typename target_param_t>
		result<void> sync_release(const target_param_t& target, position_type& position)
		{
			return detail::adapt(rule_alloc::sync_dealloc_rc(this->variables_, this->commands_, target, position));
		}
		result<write_report> sync_write(const parsed_operand& target, const parsed_operand& source, position_type& position, std::span<std::byte> scratch = {})
		{
			return detail::adapt(rule_write::sync_write_parsed(this->variables_, this->commands_, target, source, position, scratch));
		}
		result<write_report> sync_erase(const erase_target& target, position_type& position)
		{
			return detail::adapt(rule_write::sync_erase(this->variables_, this->commands_, target, position));
		}
		result<std::size_t> sync_write_mul(std::span<const write_request> requests, position_type& position, std::span<std::byte> scratch = {})
		{
			return detail::adapt(rule_write::sync_write_mul(this->variables_, this->commands_, requests, position, scratch));
		}

	private:
		void swap_state(rule& other) noexcept
		{
			this->variables_.swap(other.variables_);
			this->commands_.swap(other.commands_);
			this->stack_.swap(other.stack_);
		}

	public:
		result<void> shrink_to_fit()
		{
			rc_data::rc_res vars = this->variables_.shrink_to_fit();

			if (vars.has_value() == false)
				return std::unexpected(error{vars.error()});

			rc_data::rc_res cmds = this->commands_.shrink_to_fit();

			if (cmds.has_value() == false)
				return std::unexpected(error{cmds.error()});

			this->stack_.shrink_to_fit();

			return {};
		}
		result<void> copy_from(const rule& other)
		{
			if (this == &other)
				return {};
			if (this->allocator_ != other.allocator_)
				return std::unexpected(error{check_error{check_code::allocator_mismatch}});

			rule prepared(this->allocator_);

			prepared.variables_ = other.variables_;
			prepared.commands_ = other.commands_;
			prepared.stack_.assign(other.stack_.begin(), other.stack_.end());

			this->swap_state(prepared);

			return {};
		}
		result<void> copy_to(rule& other) const
		{
			return other.copy_from(*this);
		}
		result<void> move_from(rule&& other)
		{
			if (this == &other)
				return {};
			if (this->allocator_ != other.allocator_)
				return std::unexpected(error{check_error{check_code::allocator_mismatch}});

			this->swap_state(other);
			other.clear();

			return {};
		}
		result<void> move_to(rule& other)
		{
			return other.move_from(std::move(*this));
		}

	public:
		rule& operator=(const rule&) = delete;
		rule& operator=(rule&&) = delete;
	};
}
