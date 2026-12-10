#pragma once
#include "../actuator_namespace.h"
#include <cstdint>
#include <utility>
#include <type_traits>
#include <concepts>
#include <optional>
#include <functional>
#include <expected>
#include "../error/error_code.h"

namespace rule_act_data_def
{
	using act_data_type_base_8 = std::uint8_t;
	using act_data_type_base_16 = std::uint16_t;
	using act_data_type_base_32 = std::uint32_t;
	using act_data_type_base_64 = std::uint64_t;

	enum class act_run_int_t : act_data_type_base_8
	{
		invalid,
		next,
		invoke_end,
		invoke,
		error,
		exit,
	};

	enum class act_err_t : act_data_type_base_8
	{
		invalid_ip,
		invalid_ip_end,
		invalid_ip_begin,
		invalid_ip_invoke,
		invalid_ip_stack,
		invalid_ip_update,
		invalid_cmd_type,
	};

	enum class act_hook_t : act_data_type_base_8
	{
		pass,
		ip_change,
		exit,
	};

	template<typename rc_cmd>
	struct act_cmd_ip
	{
	public:
		using command_set_index = typename rc_cmd::index_type;
		using command_index = typename rc_cmd::resource_type::index_type;

	public:
		command_set_index cmd_set_index;
		command_index index;

	public:
		act_cmd_ip() noexcept :
		    cmd_set_index(), index()
		{
		}
		act_cmd_ip(command_set_index cmd_set_index_v, command_index index_v) noexcept :
		    cmd_set_index(cmd_set_index_v), index(index_v)
		{
		}

	public:
		template<typename self_this>
		decltype(auto) get_cmd_set_index(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.cmd_set_index);
		}
		template<typename self_this>
		decltype(auto) get_index(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.index);
		}

	public:
		void set_cmd_set_index(command_set_index cmd_set_index_v)
		{
			this->cmd_set_index = cmd_set_index_v;

			return;
		}
		void set_index(command_index index_v)
		{
			this->index = index_v;

			return;
		}
	};

	template<typename rc_cmd, typename cmd_sgl_it_t>
	class act_position
	{
	public:
		using cmd_set_t = typename rc_cmd::resource_type;
		using cmd_sgl_t = typename cmd_set_t::command_type;
		using ip_type = act_cmd_ip<rc_cmd>;

	private:
		ip_type ip_value;
		cmd_sgl_it_t it_value;
		cmd_set_t* cmd_set_value;
		bool is_dirty_value;

	public:
		act_position() noexcept :
		    ip_value(), it_value(), cmd_set_value(nullptr), is_dirty_value(false)
		{
		}
		explicit act_position(cmd_set_t& cmd_set_v) noexcept :
		    ip_value(), it_value(), cmd_set_value(&cmd_set_v), is_dirty_value(false)
		{
		}

	public:
		template<typename self_this>
		decltype(auto) get_ip(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.ip_value);
		}
		template<typename self_this>
		decltype(auto) get_cmd_it(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.it_value);
		}
		cmd_set_t* get_cmd_set_ptr() const noexcept
		{
			return this->cmd_set_value;
		}
		bool is_dirty() const noexcept
		{
			return this->is_dirty_value;
		}

	public:
		void set_ip(const ip_type& ip_v) noexcept
		{
			this->ip_value = ip_v;
			this->is_dirty_value = true;

			return;
		}
		void set_cmd_set(cmd_set_t& cmd_set_v) noexcept
		{
			this->cmd_set_value = &cmd_set_v;

			return;
		}
		void set_cmd_set(cmd_set_t* cmd_set_v) noexcept
		{
			this->cmd_set_value = cmd_set_v;

			return;
		}
		void set_cmd_it(const cmd_sgl_it_t& it_v) noexcept
		{
			this->it_value = it_v;
			this->is_dirty_value = false;

			this->refresh_index();

			return;
		}
		void settle_cmd_it(const ip_type& ip_v, const cmd_sgl_it_t& it_v) noexcept
		{
			this->ip_value = ip_v;
			this->it_value = it_v;
			this->is_dirty_value = false;

			return;
		}
		void refresh_index() noexcept
		{
			if (this->it_value.is_valid() == false)
				return;

			this->ip_value.set_index(static_cast<typename ip_type::command_index>(this->it_value->get_index()));

			return;
		}
	};

	template<typename rc_cmd, typename outer>
	struct act_run_param
	{
	public:
		using cmd_sgl_it_t = typename rc_cmd::resource_type::iterator;
		using outer_ptr = outer*;
		using position_type = act_position<rc_cmd, cmd_sgl_it_t>;

	public:
		std::reference_wrapper<position_type> position;
		outer_ptr data_outer;

	public:
		act_run_param() = delete;
		act_run_param(position_type& position_v, outer_ptr data_outer_v) :
		    position(position_v), data_outer(data_outer_v)
		{
		}

	public:
		template<typename self_this>
		decltype(auto) get_ip(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.position.get().get_ip());
		}
		template<typename self_this>
		decltype(auto) get_cmd_it(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.position.get().get_cmd_it());
		}
		template<typename self_this>
		decltype(auto) get_position(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.position.get());
		}
		template<typename self_this>
		decltype(auto) get_data_outer(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.data_outer);
		}

	public:
		template<typename ip_type>
		void set_ip(const ip_type& ip_v)
		{
			this->position.get().set_ip(ip_v);

			return;
		}
		void set_cmd_it(const cmd_sgl_it_t& it_v)
		{
			this->position.get().set_cmd_it(it_v);

			return;
		}
		void set_data_outer(outer_ptr data_outer_v)
		{
			this->data_outer = data_outer_v;

			return;
		}
	};

	template<typename rc_cmd, typename outer>
	struct act_err_param_base
	{
	public:
		using outer_ptr = outer*;
		using cmd_sgl_it_t = typename rc_cmd::resource_type::iterator;
		using position_type = act_position<rc_cmd, cmd_sgl_it_t>;

	public:
		act_err_t error;
		std::reference_wrapper<position_type> position;
		outer_ptr data_outer;

	public:
		act_err_param_base() = delete;
		act_err_param_base(act_err_t error_v, position_type& position_v, outer_ptr data_outer_v) :
		    error(error_v), position(position_v), data_outer(data_outer_v)
		{
		}

	public:
		template<typename self_this>
		decltype(auto) get_error(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.error);
		}
		template<typename self_this>
		decltype(auto) get_ip(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.position.get().get_ip());
		}
		template<typename self_this>
		decltype(auto) get_position(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.position.get());
		}
		template<typename self_this>
		decltype(auto) get_data_outer(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.data_outer);
		}

	public:
		void set_error(act_err_t error_v)
		{
			this->error = error_v;

			return;
		}

	public:
		template<typename ip_type>
		void set_ip(const ip_type& ip_v)
		{
			this->position.get().set_ip(ip_v);

			return;
		}
		void set_data_outer(outer_ptr data_outer_v)
		{
			this->data_outer = data_outer_v;

			return;
		}
	};

	template<typename rc_cmd, typename err_code_outer_t, typename outer>
	struct act_err_param
	{
	public:
		using outer_ptr = outer*;
		using position_type = typename act_err_param_base<rc_cmd, outer>::position_type;

	public:
		act_err_param_base<rc_cmd, outer> base;
		err_code_outer_t error_outer;

	public:
		act_err_param() = delete;
		act_err_param(act_err_t error_v, err_code_outer_t error_outer_v, outer_ptr data_outer_v, position_type& position_v) :
		    base(error_v, position_v, data_outer_v), error_outer(error_outer_v)
		{
		}

	public:
		template<typename self_this>
		decltype(auto) get_base(this self_this&& self)
		{
			return std::forward_like<self_this>(self.base);
		}
		template<typename self_this>
		decltype(auto) get_error_outer(this self_this&& self)
		{
			return std::forward_like<self_this>(self.error_outer);
		}
		template<typename self_this>
		decltype(auto) get_ip(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.base.get_ip());
		}
		template<typename self_this>
		decltype(auto) get_position(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.base.get_position());
		}

	public:
		template<typename ip_type>
		void set_ip(const ip_type& ip_v)
		{
			this->base.set_ip(ip_v);

			return;
		}
		void set_error(act_err_t error_v)
		{
			this->base.set_error(error_v);

			return;
		}
	};

	template<typename rc_cmd, typename outer>
	struct act_hook_param
	{
	public:
		using outer_ptr = outer*;
		using command_single_it_type = typename rc_cmd::resource_type::iterator;
		using cmd_sgl_it_t = command_single_it_type;
		using position_type = act_position<rc_cmd, cmd_sgl_it_t>;

	public:
		std::reference_wrapper<position_type> position;
		std::optional<typename rc_cmd::resource_type::command_type> cmd_sgl;
		outer_ptr data_outer;

	public:
		act_hook_param() = delete;
		act_hook_param(position_type& position_v, const std::optional<typename rc_cmd::resource_type::command_type>& cmd_sgl_v, outer_ptr data_outer_v) :
		    position(position_v), cmd_sgl(cmd_sgl_v), data_outer(data_outer_v)
		{
		}

	public:
		template<typename self_this>
		decltype(auto) get_ip(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.position.get().get_ip());
		}
		template<typename self_this>
		decltype(auto) get_cmd_it(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.position.get().get_cmd_it());
		}
		template<typename self_this>
		decltype(auto) get_position(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.position.get());
		}
		template<typename self_this>
		decltype(auto) get_cmd_sgl(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.cmd_sgl);
		}
		template<typename self_this>
		decltype(auto) get_data_outer(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.data_outer);
		}

	public:
		template<typename ip_type>
		void set_ip(const ip_type& ip_v)
		{
			this->position.get().set_ip(ip_v);

			return;
		}
		void set_cmd_it(const cmd_sgl_it_t& it_v)
		{
			this->position.get().set_cmd_it(it_v);

			return;
		}
		void set_data_outer(outer_ptr data_outer_v)
		{
			this->data_outer = data_outer_v;

			return;
		}
	};

	template<typename rc_cmd, typename type_t>
	struct act_run_int
	{
	public:
		act_run_int_t type;
		act_cmd_ip<rc_cmd> ip_current;
		std::optional<act_cmd_ip<rc_cmd>> ip_target;
		type_t info;

	public:
		act_run_int() :
		    type(act_run_int_t::invalid), ip_current(), ip_target(std::nullopt), info()
		{
		}
		act_run_int(act_run_int_t type_v, const std::optional<act_cmd_ip<rc_cmd>>& ip_target_v) :
		    type(type_v), ip_current(), ip_target(ip_target_v), info()
		{
		}
		act_run_int(act_run_int_t type_v, const act_cmd_ip<rc_cmd>& ip_current_v, const std::optional<act_cmd_ip<rc_cmd>>& ip_target_v, const type_t& info_v) :
		    type(type_v), ip_current(ip_current_v), ip_target(ip_target_v), info(info_v)
		{
		}

	public:
		template<typename self_this>
		decltype(auto) get_type(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.type);
		}
		template<typename self_this>
		decltype(auto) get_ip_current(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.ip_current);
		}
		template<typename self_this>
		decltype(auto) get_ip_target(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.ip_target);
		}
		template<typename self_this>
		decltype(auto) get_info(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.info);
		}

	public:
		void set_type(act_run_int_t type_v)
		{
			this->type = type_v;

			return;
		}
		template<typename ip_type>
		void set_ip_current(const ip_type& ip_current_v)
		{
			this->ip_current = ip_current_v;

			return;
		}
		template<typename ip_type>
		void set_ip_target(const std::optional<ip_type>& ip_target_v)
		{
			this->ip_target = ip_target_v;

			return;
		}
		void set_info(const type_t& info_v)
		{
			this->info = info_v;

			return;
		}
	};
}
