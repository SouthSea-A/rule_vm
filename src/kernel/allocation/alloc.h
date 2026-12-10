#pragma once
#include "../resource/rc_data_def.h"
#include "alloc_data_def.h"
#include <limits>
#include <type_traits>

namespace rule_alloc
{
	namespace detail
	{
		template<typename type_t>
		concept target_type = std::is_same_v<type_t, cmd_data::var_target> || std::is_same_v<type_t, cmd_data::cmd_target>;

		template<target_type type_t>
		result fail(operation action, stage phase, const type_t& request, std::optional<kernel_error> cause = std::nullopt)
		{
			return std::unexpected(error{action, phase, request, cause});
		}

		template<typename commands>
		bool valid_cursor(commands& pool, const command_cursor<commands>& cursor)
		{
			rc_data::rc_res_inst_ref<typename commands::value_type> owner = pool.get(cursor.owner);

			if (owner.has_value() == false)
				return false;

			typename commands::resource_type& manager = owner.value().get().get_content();

			return manager.is_valid(cursor.iterator) == true || cursor.iterator == manager.end();
		}

		template<bool is_command, typename pool_type, typename cursor_type>
		rc_data::rc_res_inst_ref<typename pool_type::value_type> acquire(pool_type& pool, typename pool_type::index_type index, bool increase, bool& created, cursor_type* cursor)
		{
			if constexpr (is_command == true)
			{
				if (cursor != nullptr)
					return pool.sync_add(index, increase, cursor->owner, cursor->iterator, created);
			}

			return pool.add(index, increase, created);
		}

		template<bool is_command, typename pool_type, typename cursor_type>
		rc_data::rc_res release(pool_type& pool, typename pool_type::index_type index, cursor_type* cursor)
		{
			if constexpr (is_command == true)
			{
				if (cursor != nullptr)
					return pool.sync_destroy(index, cursor->owner, cursor->iterator);
			}

			return pool.destroy(index);
		}

		template<bool is_command, typename pool_type, target_type type_t, typename cursor_type>
		result allocate(pool_type& pool, const type_t& request, std::uint64_t width, bool increase_owner, bool increase_record, cursor_type* cursor)
		{
			if (request.index == std::numeric_limits<typename pool_type::resource_type::index_type>::max() || request.ownership == pool_type::resource_type::index_this_invalid_value)
				return fail(operation::allocate, stage::target, request);

			if (width > std::numeric_limits<std::size_t>::max() || request.begin > std::numeric_limits<std::size_t>::max() - width)
				return fail(operation::allocate, stage::range, request);

			bool created = false;

			rc_data::rc_res_inst_ref<typename pool_type::value_type> owner = acquire<is_command>(pool, request.ownership, increase_owner, created, cursor);

			if (owner.has_value() == false)
				return fail(operation::allocate, stage::resource_acquire, request, owner.error());

			typename pool_type::resource_type& manager = owner.value().get().get_content();
			std::expected<void, kernel_error> added = [&]
			{
				if constexpr (is_command == true)
				{
					if (cursor != nullptr)
						return manager.sync_add_set(request.index, request.type, request.begin, width, cursor->iterator, increase_record);

					return manager.add_set(request.index, request.type, request.begin, width, increase_record);
				}
				else
				{
					return manager.add_set(request.index, request.type, request.begin, width, increase_record, false);
				}
			}();

			if (added.has_value() == true)
				return {};

			const kernel_error cause = added.error();

			if (created == true || increase_owner == true)
			{
				rc_data::rc_res undone = release<is_command>(pool, request.ownership, cursor);

				if (undone.has_value() == false)
					throw kernel_error_throw(undone.error(), "kernel | allocation | detail | allocate | 资源回滚失败，错误不可恢复");
			}

			return fail(operation::allocate, stage::record_acquire, request, cause);
		}

		template<bool is_command, typename pool_type, target_type type_t, typename cursor_type>
		result deallocate(pool_type& pool, const type_t& request, bool range, cursor_type* cursor)
		{
			rc_data::rc_res_inst_ref<typename pool_type::value_type> owner = pool.get(request.ownership);

			if (owner.has_value() == false)
				return fail(operation::deallocate, stage::resource_release, request, owner.error());

			typename pool_type::resource_type& manager = owner.value().get().get_content();
			std::expected<void, kernel_error> removed = [&]
			{
				if constexpr (is_command == true)
				{
					if (range == true)
					{
						if (cursor != nullptr)
							return manager.sync_del(request.index, request.begin, request.width, cursor->iterator, false);

						return manager.del(request.index, request.begin, request.width, false);
					}

					if (cursor != nullptr)
						return manager.sync_del(request.index, cursor->iterator);
				}

				return manager.del(request.index);
			}();

			if (removed.has_value() == false)
				return fail(operation::deallocate, stage::record_release, request, removed.error());

			rc_data::rc_res released = release<is_command>(pool, request.ownership, cursor);

			if (released.has_value() == false)
				throw kernel_error_throw(released.error(), "kernel | allocation | detail | deallocate | 记录已删除，资源释放失败，错误不可恢复");

			return {};
		}

		template<typename variables, typename commands, target_type type_t>
		result dispatch(variables& vars, commands& cmds, const type_t& input, operation action, bool increase_owner, bool increase_record, command_cursor<commands>* cursor)
		{
			static_assert(std::is_same_v<typename variables::resource_type::value_type, cmd_data::cmd_var_base_type>, "分配目标必须指向字节变量资源");

			const type_t request = input;
			bool command_storage = false;
			bool range = false;
			std::uint64_t width = 0;

			if constexpr (std::is_same_v<type_t, cmd_data::var_target>)
			{
				switch (request.handle_type)
				{
				case cmd_data::op_var_type::var_type:
				case cmd_data::op_var_type::var_self:
				case cmd_data::op_var_type::var_tgt:
				{
					return {};
				}
				case cmd_data::op_var_type::var_val:
				{
					width = request.width;
					break;
				}
				case cmd_data::op_var_type::var_ptr:
				{
					width = cmd_data::RAW_BYTES_SIZE_VAR_TARGET;
					break;
				}
				default:
				{
					return fail(action, stage::target, request);
				}
				}
			}
			else
			{
				switch (request.handle_type)
				{
				case cmd_data::op_cmd_type::cmd_type:
				case cmd_data::op_cmd_type::cmd_self:
				{
					return {};
				}
				case cmd_data::op_cmd_type::cmd_tgt:
				{
					if (action == operation::allocate)
						return {};

					command_storage = true;
					break;
				}
				case cmd_data::op_cmd_type::cmd_val:
				{
					command_storage = true;
					range = true;
					width = request.width;
					break;
				}
				case cmd_data::op_cmd_type::cmd_ptr:
				{
					width = cmd_data::RAW_BYTES_SIZE_CMD_TARGET;
					break;
				}
				default:
				{
					return fail(action, stage::target, request);
				}
				}
			}

			if (cursor != nullptr && valid_cursor(cmds, *cursor) == false)
				return fail(action, stage::cursor, request);

			if constexpr (std::is_same_v<type_t, cmd_data::cmd_target>)
			{
				if (command_storage == true)
				{
					if (action == operation::allocate)
						return allocate<true>(cmds, request, width, increase_owner, increase_record, cursor);

					return deallocate<true>(cmds, request, range, cursor);
				}
			}

			if (action == operation::allocate)
				return allocate<false>(vars, request, width, increase_owner, increase_record, cursor);

			return deallocate<false>(vars, request, false, cursor);
		}
	}

	template<typename variables, typename commands, detail::target_type type_t>
	result alloc_rc(variables& vars, commands& cmds, const type_t& request, bool increase_owner = true, bool increase_record = true)
	{
		return detail::dispatch(vars, cmds, request, operation::allocate, increase_owner, increase_record, static_cast<command_cursor<commands>*>(nullptr));
	}
	template<typename variables, typename commands, detail::target_type type_t>
	result sync_alloc_rc(variables& vars, commands& cmds, const type_t& request, command_cursor<commands>& cursor, bool increase_owner = true, bool increase_record = true)
	{
		return detail::dispatch(vars, cmds, request, operation::allocate, increase_owner, increase_record, &cursor);
	}
	template<typename variables, typename commands, detail::target_type type_t>
	result dealloc_rc(variables& vars, commands& cmds, const type_t& request)
	{
		return detail::dispatch(vars, cmds, request, operation::deallocate, true, true, static_cast<command_cursor<commands>*>(nullptr));
	}
	template<typename variables, typename commands, detail::target_type type_t>
	result sync_dealloc_rc(variables& vars, commands& cmds, const type_t& request, command_cursor<commands>& cursor)
	{
		return detail::dispatch(vars, cmds, request, operation::deallocate, true, true, &cursor);
	}
}
