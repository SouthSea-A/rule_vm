#pragma once
#include "alloc.h"
#include "../actuator/act_data_def.h"

namespace rule_alloc
{
	namespace detail
	{
		template<typename commands, typename iterator>
		void refresh_cache(commands& pool, act_data::act_position<commands, iterator>& position)
		{
			rc_data::rc_res_inst_ref<typename commands::value_type> owner = pool.get(position.get_ip().get_cmd_set_index());

			if (owner.has_value() == true)
			{
				position.set_cmd_set(&owner.value().get().get_content());
			}
			else
			{
				position.set_cmd_set(nullptr);
				position.get_cmd_it().invalidate();
			}
		}

		template<typename variables, typename commands, target_type type_t, typename iterator>
		result dispatch_position(variables& vars, commands& cmds, const type_t& request, act_data::act_position<commands, iterator>& position, operation action, bool increase_owner, bool increase_record)
		{
			if (position.is_dirty() == true)
				return fail(action, stage::cursor, request);

			command_cursor<commands> cursor{position.get_ip().get_cmd_set_index(), position.get_cmd_it()};

			try
			{
				result outcome = dispatch(vars, cmds, request, action, increase_owner, increase_record, &cursor);

				refresh_cache(cmds, position);

				return outcome;
			}
			catch (...)
			{
				refresh_cache(cmds, position);

				throw;
			}
		}
	}

	template<typename variables, typename commands, detail::target_type type_t, typename iterator>
	result sync_alloc_rc(variables& vars, commands& cmds, const type_t& request, act_data::act_position<commands, iterator>& position, bool increase_owner = true, bool increase_record = true)
	{
		return detail::dispatch_position(vars, cmds, request, position, operation::allocate, increase_owner, increase_record);
	}
	template<typename variables, typename commands, detail::target_type type_t, typename iterator>
	result sync_dealloc_rc(variables& vars, commands& cmds, const type_t& request, act_data::act_position<commands, iterator>& position)
	{
		return detail::dispatch_position(vars, cmds, request, position, operation::deallocate, true, true);
	}
}
