#pragma once
#include "../actuator_namespace.h"
#include <cstdint>
#include <utility>
#include <type_traits>
#include <concepts>
#include <optional>
#include <functional>
#include <expected>
#include "act_data_def.h"
#include "act_concept.h"

namespace rule_act
{

	template<typename rc_cmd, typename stk_t, typename cmd_def_set_t, typename cb_t, typename outer>
	requires act_conc::concept_rc_cmd<rc_cmd> && act_conc::concept_act_stk<stk_t, rc_cmd> && act_conc::concept_cmd_def_set<cmd_def_set_t, rc_cmd, typename cb_t::call_back_interrupt_info_type, outer> && act_conc::concept_call_back<cb_t, rc_cmd, outer>
	class actuator
	{
	private:
		using outer_ptr = outer*;
		using cmd_sgl_t = typename rc_cmd::resource_type;
		using cmd_sgl_it_t = typename cmd_sgl_t::iterator;
		using position_t = act_data::act_position<rc_cmd, cmd_sgl_it_t>;
		using ip_t = act_data::act_cmd_ip<rc_cmd>;
		using err_cb_rc_param_t = act_data::act_err_param<rc_cmd, typename rc_cmd::unexpected_error_type, outer>;
		using err_cb_param_t = act_data::act_err_param_base<rc_cmd, outer>;
		using hook_cb_param_t = act_data::act_hook_param<rc_cmd, outer>;
		using act_run_param_t = act_data::act_run_param<rc_cmd, outer>;
		using cmd_def_set_it_t = typename cmd_def_set_t::iterator;

	private:
		static_assert(std::is_same_v<typename rc_cmd::unexpected_error_type, typename rc_cmd::resource_type::unexpected_error_type>, "资源层与指令层的错误类型必须一致，才能共用同一个错误回调");

	private:
		std::reference_wrapper<rc_cmd> cmd_actuate_set;
		std::reference_wrapper<stk_t> stack;
		std::reference_wrapper<cmd_def_set_t> cmd_define_set;
		std::reference_wrapper<cb_t> call_back_set;
		outer_ptr data_outer;

	public:
		actuator() = delete;
		explicit actuator(rc_cmd& cmd_actuate_set_v, stk_t& stack_v, cmd_def_set_t& cmd_define_set_v, cb_t& call_back_set_v, outer_ptr data_outer_v) :
		    cmd_actuate_set(cmd_actuate_set_v), stack(stack_v), cmd_define_set(cmd_define_set_v), call_back_set(call_back_set_v), data_outer(data_outer_v)
		{
		}
		actuator(const actuator& other_v) :
		    cmd_actuate_set(other_v.cmd_actuate_set), stack(other_v.stack), cmd_define_set(other_v.cmd_define_set), call_back_set(other_v.call_back_set), data_outer(other_v.data_outer)
		{
		}

	private:
		std::expected<void, kernel_error> settle_impl(position_t& position_v)
		{
			std::expected<std::reference_wrapper<typename rc_cmd::value_type>, typename rc_cmd::unexpected_error_type> set_result = this->cmd_actuate_set.get().get(position_v.get_ip().get_cmd_set_index());

			if (set_result.has_value() == false)
				return std::unexpected(set_result.error());

			position_v.set_cmd_set(set_result.value().get().get_content());

			std::expected<cmd_sgl_it_t, typename cmd_sgl_t::unexpected_error_type> it_result = set_result.value().get().get_content().get_it(position_v.get_ip().get_index());

			if (it_result.has_value() == false)
				return std::unexpected(it_result.error());

			position_v.settle_cmd_it(position_v.get_ip(), it_result.value());

			return {};
		}
		void run_error_handle(act_data::act_err_t error_type, kernel_error error_outer, position_t& position_v, bool& is_end)
		{
			std::invoke(this->call_back_set.get().get_call_back_error_rc(), err_cb_rc_param_t(error_type, error_outer, this->data_outer, position_v), is_end);

			if (is_end == true)
				return;

			(void)this->settle_impl(position_v);

			return;
		}
		void run_error_report(act_data::act_err_t error_type, position_t& position_v, bool& is_end)
		{
			std::invoke(this->call_back_set.get().get_call_back_error(), err_cb_param_t(error_type, position_v, this->data_outer), is_end);

			return;
		}
		bool run_hook_handle(position_t& position_v, bool& is_end)
		{
			typename cb_t::call_back_hook_type& hook_cb_ref = this->call_back_set.get().get_call_back_hook();

			if (hook_cb_ref.get_cb_outer() == nullptr)
				return true;

			std::optional<typename cmd_sgl_t::command_type> cmd_sgl_opt = position_v.get_cmd_it().is_valid() == false ? std::nullopt : std::make_optional(*position_v.get_cmd_it());
			act_data::act_hook_t hook_res = hook_cb_ref(hook_cb_param_t(position_v, cmd_sgl_opt, this->data_outer));

			switch (hook_res)
			{
			case act_data::act_hook_t::exit:
			{
				is_end = true;

				return false;
			}
			case act_data::act_hook_t::ip_change:
			{

				std::expected<void, kernel_error> settled = this->settle_impl(position_v);

				if (settled.has_value() == false)
				{
					this->run_error_handle(act_data::act_err_t::invalid_ip_update, settled.error(), position_v, is_end);

					return false;
				}

				is_end = false;

				return false;
			}
			case act_data::act_hook_t::pass:
			{
				is_end = false;

				return true;
			}
			default:
			{
				is_end = true;

				return false;
			}
			}
		}
		void command_invoke_end_handle(position_t& position_v, bool& is_end)
		{
			while (this->stack.get().empty() == false)
			{
				ip_t ip_invoke_last = this->stack.get().back();

				this->stack.get().pop_back();
				position_v.set_ip(ip_invoke_last);

				std::expected<void, kernel_error> settled = this->settle_impl(position_v);

				if (settled.has_value() == false)
				{

					this->run_error_handle(act_data::act_err_t::invalid_ip_stack, settled.error(), position_v, is_end);

					return;
				}

				cmd_sgl_it_t& it_current = position_v.get_cmd_it();

				++it_current;

				if (it_current == position_v.get_cmd_set_ptr()->end())
					continue;

				position_v.refresh_index();
				is_end = false;

				return;
			}

			is_end = true;

			return;
		}
		void command_next_handle(position_t& position_v, bool& is_end)
		{
			cmd_sgl_it_t& it_current = position_v.get_cmd_it();

			if (position_v.get_cmd_set_ptr() == nullptr || position_v.get_cmd_set_ptr()->is_valid(it_current) == false)
			{
				this->command_invoke_end_handle(position_v, is_end);

				return;
			}

			if (it_current->get_index() == position_v.get_ip().get_index())
				++it_current;

			if (it_current == position_v.get_cmd_set_ptr()->end())
			{
				this->command_invoke_end_handle(position_v, is_end);

				return;
			}

			position_v.refresh_index();
			is_end = false;

			return;
		}
		void command_ip_target_handle(position_t& position_v, const ip_t& ip_target, bool& is_end)
		{
			position_v.set_ip(ip_target);

			std::expected<void, kernel_error> settled = this->settle_impl(position_v);

			if (settled.has_value() == false)
			{
				this->run_error_handle(act_data::act_err_t::invalid_ip_invoke, settled.error(), position_v, is_end);

				return;
			}

			is_end = false;

			return;
		}
		void run_interrupt_handle(position_t& position_v, cmd_def_set_it_t& cmd_define_it, bool& is_end)
		{
			act_run_param_t run_param(position_v, this->data_outer);
			act_data::act_run_int<rc_cmd, typename cb_t::call_back_interrupt_info_type> run_res = std::invoke(cmd_define_it->second, run_param);

			std::invoke(this->call_back_set.get().get_call_back_interrupt(), run_param, run_res, is_end);

			if (is_end == true)
				return;

			if (run_param.get_position().is_dirty() == true)
				run_res.set_ip_target(std::make_optional(run_param.get_ip()));

			switch (run_res.get_type())
			{
			case act_data::act_run_int_t::next:
			{
				if (run_res.get_ip_target().has_value() == false)
					command_next_handle(position_v, is_end);
				else
					command_ip_target_handle(position_v, run_res.get_ip_target().value(), is_end);

				return;
			}
			case act_data::act_run_int_t::invoke:
			{
				if (run_res.get_ip_target().has_value() == false)
				{
					command_next_handle(position_v, is_end);

					return;
				}

				ip_t ip_invoke_current = position_v.get_ip();

				command_ip_target_handle(position_v, run_res.get_ip_target().value(), is_end);

				if (is_end == false)
					this->stack.get().emplace_back(ip_invoke_current);

				return;
			}
			case act_data::act_run_int_t::invoke_end:
			{
				command_invoke_end_handle(position_v, is_end);

				return;
			}
			default:
			{
				is_end = true;

				return;
			}
			}
		}

	public:
		void set(rc_cmd& rc_cmd_v, stk_t& stack_v, cmd_def_set_t& cmd_define_set_v, cb_t& call_back_set_v, outer_ptr data_outer_v)
		{
			this->rebind(rc_cmd_v, stack_v, cmd_define_set_v, call_back_set_v, data_outer_v);
		}
		void rebind(rc_cmd& rc_cmd_v, stk_t& stack_v, cmd_def_set_t& cmd_define_set_v, cb_t& call_back_set_v, outer_ptr data_outer_v) noexcept
		{
			this->cmd_actuate_set = rc_cmd_v;
			this->stack = stack_v;
			this->cmd_define_set = cmd_define_set_v;
			this->call_back_set = call_back_set_v;
			this->data_outer = data_outer_v;

			return;
		}
		void set_rc_cmd(rc_cmd& rc_cmd_v)
		{
			this->cmd_actuate_set = rc_cmd_v;

			return;
		}
		void set_cmd_define_set(cmd_def_set_t& cmd_define_set_v)
		{
			this->cmd_define_set = cmd_define_set_v;

			return;
		}
		void set_call_back_set(cb_t& call_back_set_v)
		{
			this->call_back_set = call_back_set_v;

			return;
		}
		void set_stack(stk_t& stack_v)
		{
			this->stack = stack_v;

			return;
		}
		void set_data_outer(outer_ptr data_outer_v)
		{
			this->data_outer = data_outer_v;

			return;
		}

	public:
		template<typename self_type>
		decltype(auto) get_rc_command(this self_type&& self) noexcept
		{
			return std::forward_like<self_type>(self.cmd_actuate_set.get());
		}
		template<typename self_type>
		decltype(auto) get_command_define_set(this self_type&& self) noexcept
		{
			return std::forward_like<self_type>(self.cmd_define_set.get());
		}
		template<typename self_type>
		decltype(auto) get_call_back_set(this self_type&& self) noexcept
		{
			return std::forward_like<self_type>(self.call_back_set.get());
		}
		template<typename self_type>
		decltype(auto) get_run_stack_current(this self_type&& self) noexcept
		{
			return std::forward_like<self_type>(self.stack.get());
		}
		template<typename self_type>
		decltype(auto) get_data_outer(this self_type&& self) noexcept
		{
			return std::forward_like<self_type>(self.data_outer);
		}

	public:
		void begin(position_t& position_v, const ip_t& ip_begin, bool is_clear_stack, bool& is_end)
		{
			if (is_clear_stack == true)
				this->stack.get().clear();

			position_v.set_ip(ip_begin);

			std::expected<void, kernel_error> settled = this->settle_impl(position_v);

			if (settled.has_value() == false)
				this->run_error_handle(act_data::act_err_t::invalid_ip_begin, settled.error(), position_v, is_end);

			return;
		}
		void step(position_t& position_v, bool& is_end)
		{
			if (is_end == true)
				return;

			if (position_v.is_dirty() == true)
			{
				std::expected<void, kernel_error> settled = this->settle_impl(position_v);

				if (settled.has_value() == false)
				{
					this->run_error_handle(act_data::act_err_t::invalid_ip_update, settled.error(), position_v, is_end);

					return;
				}
			}

			if (position_v.get_cmd_set_ptr() == nullptr)
			{
				this->run_error_report(act_data::act_err_t::invalid_ip_update, position_v, is_end);

				return;
			}

			if (position_v.get_cmd_it() == position_v.get_cmd_set_ptr()->end())
			{
				this->run_error_report(act_data::act_err_t::invalid_ip_end, position_v, is_end);

				return;
			}

			cmd_def_set_it_t cmd_define_it = this->cmd_define_set.get().find(static_cast<typename cmd_def_set_t::key_type>(position_v.get_cmd_it()->get_type().get()));

			if (cmd_define_it == this->cmd_define_set.get().end())
			{
				this->run_error_report(act_data::act_err_t::invalid_cmd_type, position_v, is_end);

				return;
			}

			if (cmd_define_it->second == nullptr)
			{
				this->run_error_report(act_data::act_err_t::invalid_cmd_type, position_v, is_end);

				return;
			}

			if (this->run_hook_handle(position_v, is_end) == false)
				return;

			if (position_v.is_dirty())
			{
				std::expected<void, kernel_error> settled = this->settle_impl(position_v);

				if (settled.has_value() == false)
					this->run_error_handle(act_data::act_err_t::invalid_ip_update, settled.error(), position_v, is_end);

				return;
			}
			if (position_v.get_cmd_set_ptr() == nullptr || position_v.get_cmd_it().is_valid() == false || position_v.get_cmd_it()->get_index() != position_v.get_ip().get_index())
			{
				this->command_next_handle(position_v, is_end);

				return;
			}

			cmd_define_it = this->cmd_define_set.get().find(static_cast<typename cmd_def_set_t::key_type>(position_v.get_cmd_it()->get_type().get()));

			if (cmd_define_it == this->cmd_define_set.get().end() || cmd_define_it->second == nullptr)
			{
				this->run_error_report(act_data::act_err_t::invalid_cmd_type, position_v, is_end);

				return;
			}

			this->run_interrupt_handle(position_v, cmd_define_it, is_end);

			return;
		}
		void run(const ip_t& ip_begin, bool is_clear_stack = true)
		{
			position_t position;

			this->run(position, ip_begin, is_clear_stack);

			return;
		}
		void run(position_t& position_v, const ip_t& ip_begin, bool is_clear_stack = true)
		{
			bool is_end = false;

			this->begin(position_v, ip_begin, is_clear_stack, is_end);

			while (is_end == false)
				this->step(position_v, is_end);

			return;
		}
		void resume(position_t& position_v)
		{
			this->run(position_v, position_v.get_ip(), false);

			return;
		}

	public:
		actuator& operator=(const actuator& other_v)
		{
			if (this == &other_v)
				return *this;

			this->cmd_actuate_set = other_v.cmd_actuate_set;
			this->stack = other_v.stack;
			this->cmd_define_set = other_v.cmd_define_set;
			this->call_back_set = other_v.call_back_set;
			this->data_outer = other_v.data_outer;

			return *this;
		}
	};
}
