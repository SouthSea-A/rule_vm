#pragma once
#include "rule_kit_data_def.h"
#include <utility>

namespace rule_vm
{
	template<typename user_t, typename allocator_t>
	class rule_kit : public rule<allocator_t>
	{
	private:
		struct binding;
		struct callback_set;

	public:
		using rule_type = rule<allocator_t>;
		using allocator_type = allocator_t;
		using ip_type = typename rule_type::ip_type;
		using position_type = typename rule_type::position_type;
		using rule_kit_cmd_param_type = rule_kit_cmd_param<user_t, allocator_t>;
		using rule_kit_cmd_res_type = rule_kit_cmd_res<allocator_t>;
		using handler_type = rule_kit_cmd_res_type (*)(rule_kit_cmd_param_type&);
		using low_parameter = act_data::act_run_param<typename rule_type::commands_type, rule_kit>;
		using low_result = act_data::act_run_int<typename rule_type::commands_type, std::optional<error>>;
		using definition_allocator = typename storage_types<allocator_t>::template allocator_for<std::pair<const command_type, binding>>;
		using definition_map = std::unordered_map<command_type, binding, std::hash<command_type>, std::equal_to<command_type>, definition_allocator>;

	private:
		using actuator_type = act_ns::actuator<typename rule_type::commands_type, typename rule_type::stack_type, definition_map, callback_set, rule_kit>;

	public:
		struct call_back_set
		{
		public:
			void (*on_interrupt)(rule_kit_cmd_param_type&, rule_kit_cmd_res_type&, bool&) = nullptr;
			void (*on_error)(rule_kit&, position_type&, execution_error, std::optional<kernel_error>, bool&) = nullptr;
			hook_action (*on_hook)(rule_kit_cmd_param_type&) = nullptr;
		};

	private:
		struct binding
		{
		public:
			handler_type function = nullptr;

		public:
			bool operator==(std::nullptr_t) const noexcept
			{
				return this->function == nullptr;
			}
			low_result operator()(low_parameter& parameter) const
			{
				const handler_type function = this->function;
				const ip_type current = parameter.get_ip();
				rule_kit_cmd_param_type call(*parameter.get_data_outer(), parameter.get_position(), current);

				rule_kit_cmd_res_type outcome = function(call);

				return low_result(outcome.action, current, outcome.target, outcome.diagnostic);
			}
		};
		struct callback_set
		{
		public:
			struct interrupt_adapter;
			struct resource_error_adapter;
			struct execution_error_adapter;
			struct hook_adapter;
			using call_back_interrupt_info_type = std::optional<error>;
			using call_back_interrupt_type = interrupt_adapter;
			using call_back_error_resource_type = resource_error_adapter;
			using call_back_error_type = execution_error_adapter;
			using call_back_hook_type = hook_adapter;

		public:
			struct interrupt_adapter
			{
			public:
				void operator()(low_parameter& parameter, low_result& outcome, bool& ended)
				{
					rule_kit& owner = *parameter.get_data_outer();
					rule_kit_cmd_param_type call(owner, parameter.get_position(), outcome.get_ip_current());
					rule_kit_cmd_res_type value{outcome.type, outcome.ip_target, outcome.info};

					if (owner.callbacks_.on_interrupt != nullptr)
					{
						owner.callbacks_.on_interrupt(call, value, ended);
					}
					else if (value.action == control::error)
					{
						ended = true;
					}

					outcome.set_type(value.action);
					outcome.set_ip_target(value.target);
					outcome.set_info(value.diagnostic);
				}
			};
			struct resource_error_adapter
			{
			public:
				void operator()(act_data::act_err_param<typename rule_type::commands_type, kernel_error, rule_kit> parameter, bool& ended)
				{
					act_data::act_err_param_base<typename rule_type::commands_type, rule_kit>& base = parameter.get_base();
					rule_kit& owner = *base.get_data_outer();

					owner.report_error(base.get_position(), base.get_error(), parameter.get_error_outer(), ended);
				}
			};
			struct execution_error_adapter
			{
			public:
				void operator()(act_data::act_err_param_base<typename rule_type::commands_type, rule_kit> parameter, bool& ended)
				{
					rule_kit& owner = *parameter.get_data_outer();

					owner.report_error(parameter.get_position(), parameter.get_error(), std::nullopt, ended);
				}
			};
			struct hook_adapter
			{
			public:
				rule_kit* owner;

			public:
				hook_action (*get_cb_outer() const noexcept)(rule_kit_cmd_param_type&)
				{
					return this->owner->callbacks_.on_hook;
				}

			public:
				hook_action operator()(act_data::act_hook_param<typename rule_type::commands_type, rule_kit> parameter)
				{
					const ip_type current = parameter.get_ip();
					rule_kit_cmd_param_type call(*this->owner, parameter.get_position(), current);

					return this->owner->callbacks_.on_hook(call);
				}
			};

		public:
			interrupt_adapter interrupt;
			resource_error_adapter resource_error;
			execution_error_adapter execution_error;
			hook_adapter hook;

		public:
			interrupt_adapter& get_call_back_interrupt() noexcept
			{
				return this->interrupt;
			}
			resource_error_adapter& get_call_back_error_rc() noexcept
			{
				return this->resource_error;
			}
			execution_error_adapter& get_call_back_error() noexcept
			{
				return this->execution_error;
			}
			hook_adapter& get_call_back_hook() noexcept
			{
				return this->hook;
			}
		};

	private:
		user_t& user_;
		definition_map definitions_;
		call_back_set callbacks_;
		callback_set callback_adapters_;
		actuator_type actuator_;

	public:
		explicit rule_kit(user_t& user, const allocator_t& allocator = {}) :
		    rule_type(allocator), user_(user), definitions_(definition_allocator(allocator)), callback_adapters_{{}, {}, {}, {this}}, actuator_(this->get_commands(), this->get_stack(), this->definitions_, this->callback_adapters_, this)
		{
		}
		rule_kit(const rule_kit&) = delete;
		rule_kit(rule_kit&&) = delete;

	private:
		void rebind_actuator() noexcept
		{
			this->callback_adapters_.hook.owner = this;
			this->actuator_.rebind(this->get_commands(), this->get_stack(), this->definitions_, this->callback_adapters_, this);
		}
		void report_error(position_type& position, execution_error failure, std::optional<kernel_error> cause, bool& ended)
		{
			if (this->callbacks_.on_error != nullptr)
			{
				this->callbacks_.on_error(*this, position, failure, cause, ended);
			}
			else
			{
				ended = true;
			}
		}
		static rule_serialize::serialize_layout layout() noexcept
		{
			return rule_serialize::make_layout<operand, immediate, variable_target, command_target, std::byte>();
		}
		template<typename load_t>
		result<ip_type> load_prepared(load_t&& load)
		{
			rule_type prepared(this->get_allocator());
			ip_type ip;

			rule_serialize::result loaded = load(prepared, ip);

			if (loaded.has_value() == false)
				return std::unexpected(error{loaded.error()});

			this->swap_state(prepared);

			return ip;
		}

	public:
		user_t& get_user() noexcept
		{
			return this->user_;
		}
		const user_t& get_user() const noexcept
		{
			return this->user_;
		}
		rule_type& get_state() noexcept
		{
			return *this;
		}
		const rule_type& get_state() const noexcept
		{
			return *this;
		}
		call_back_set& get_callbacks() noexcept
		{
			return this->callbacks_;
		}
		const definition_map& get_definitions() const noexcept
		{
			return this->definitions_;
		}

	public:
		result<void> register_instruction(command_type type, handler_type handler)
		{
			if (handler == nullptr)
				return std::unexpected(error{check_error{check_code::invalid_handler}});

			this->definitions_.insert_or_assign(type, binding{handler});

			return {};
		}
		void unregister_instruction(command_type type)
		{
			this->definitions_.erase(type);
		}

	public:
		void begin(position_type& position, const ip_type& ip, bool& ended, bool clear_stack = true)
		{
			this->actuator_.begin(position, ip, clear_stack, ended);
		}
		void step(position_type& position, bool& ended)
		{
			this->actuator_.step(position, ended);
		}
		void run(position_type& position, const ip_type& ip, bool clear_stack = true)
		{
			this->actuator_.run(position, ip, clear_stack);
		}
		position_type run(const ip_type& ip)
		{
			position_type position;

			this->run(position, ip);

			return position;
		}
		void resume(position_type& position)
		{
			this->actuator_.resume(position);
		}

	public:
		result<void> save(const ip_type& ip, std::uint64_t version, std::ostream& output)
		{
			return detail::adapt(rule_serialize::serialize_state(this->get_variables(), this->get_commands(), this->get_stack(), ip, version, layout(), output));
		}
		result<ip_type> load(std::istream& input, std::uint64_t version)
		{
			return this->load_prepared([&](rule_type& prepared, ip_type& ip)
			{
				return rule_serialize::deserialize_state(prepared.get_variables(), prepared.get_commands(), prepared.get_stack(), ip, this->definitions_, version, layout(), input);
			});
		}
		result<void> save_file(const ip_type& ip, std::uint64_t version, const std::filesystem::path& path)
		{
			return detail::adapt(rule_serialize_file::save_file(this->get_variables(), this->get_commands(), this->get_stack(), ip, version, layout(), path));
		}
		result<ip_type> load_file(const std::filesystem::path& path, std::uint64_t version)
		{
			return this->load_prepared([&](rule_type& prepared, ip_type& ip)
			{
				return rule_serialize_file::load_file(prepared.get_variables(), prepared.get_commands(), prepared.get_stack(), ip, this->definitions_, version, layout(), path);
			});
		}

	public:
		result<void> copy_from(const rule_kit& other)
		{
			if (this == &other)
				return {};

			rule_kit prepared(this->user_, this->get_allocator());
			result<void> copied = prepared.get_state().copy_from(other.get_state());

			if (copied.has_value() == false)
				return copied;

			prepared.definitions_.insert(other.definitions_.begin(), other.definitions_.end());

			this->swap_state(prepared);
			this->definitions_.swap(prepared.definitions_);
			this->callbacks_ = other.callbacks_;

			this->rebind_actuator();

			return {};
		}
		result<void> copy_to(rule_kit& other) const
		{
			return other.copy_from(*this);
		}
		result<void> move_from(rule_kit&& other)
		{
			if (this == &other)
				return {};

			result<void> moved = rule_type::move_from(std::move(other));

			if (moved.has_value() == false)
				return moved;

			this->definitions_.swap(other.definitions_);
			other.definitions_.clear();
			this->callbacks_ = std::exchange(other.callbacks_, call_back_set{});

			this->rebind_actuator();
			other.rebind_actuator();

			return {};
		}
		result<void> move_to(rule_kit& other)
		{
			return other.move_from(std::move(*this));
		}

	public:
		rule_kit& operator=(const rule_kit&) = delete;
		rule_kit& operator=(rule_kit&&) = delete;
	};
}
