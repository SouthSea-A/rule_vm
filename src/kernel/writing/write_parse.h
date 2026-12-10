#pragma once
#include "write.h"
#include "../resource/rc.h"
#include "../parsing/parse.h"
#include "../parsing/parse_view.h"

namespace rule_write
{
	inline result<write_plan> write_access(const rule_parse::access_view& target, const rule_parse::access_view& source, std::span<std::byte> scratch = {})
	{
		return std::visit([&](const auto& to, const auto& from) -> result<write_plan>
		{
			if constexpr (std::is_same_v<std::decay_t<decltype(to)>, rule_parse::erase_target> || std::is_same_v<std::decay_t<decltype(from)>, rule_parse::erase_target>)
				return std::unexpected(error{error_code::type_mismatch});
			else
				return write_span(to, from, scratch);
		}, target, source);
	}
}
