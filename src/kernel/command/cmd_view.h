#pragma once
#include "cmd_data_def.h"

namespace rule_cmd::detail
{
	template<typename record_type>
	cmd_data::cmd_mgr_res_cmd<cmd_data::cmd_single> make_cmd_view(record_type& record)
	{
		static_assert(std::is_const_v<record_type> == false, "可写命令视图必须来自可修改的记录");

		auto content = record.get_content().get();

		if (content.has_value() == false)
			return std::unexpected(content.error());

		return cmd_data::cmd_single{
		    static_cast<cmd_data::cmd_index>(record.get_index()),
		    record.get_type(),
		    std::span<cmd_data::cmd_op_single>(content.value().get())};
	}
}
