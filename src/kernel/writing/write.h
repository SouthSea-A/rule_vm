#pragma once
#include "write_transfer.h"

namespace rule_write
{
	template<typename target_type, typename source_type, std::size_t target_extent, std::size_t source_extent>
	requires(!std::is_const_v<target_type> && !std::is_volatile_v<target_type> && !std::is_volatile_v<source_type>)
	result<write_plan> write_span(std::span<target_type, target_extent> target, std::span<source_type, source_extent> source, std::span<std::byte> scratch = {})
	{
		using source_value = std::remove_const_t<source_type>;

		result<write_plan> planned = plan_write<target_type, source_value>(target.size(), source.size());

		if (planned.has_value() == false)
			return std::unexpected(planned.error());

		const write_plan plan = planned.value();

		if (plan.elements == 0)
			return plan;

		result<void> transferred;

		if constexpr (std::is_same_v<target_type, source_value>)
			transferred = detail::copy_span(target, source, plan);
		else if constexpr ((std::is_same_v<target_type, std::byte> && rule_transform::value_type<source_value>) || (std::is_same_v<source_value, std::byte> && rule_transform::value_type<target_type>))
			transferred = detail::convert_span(target, source, plan, scratch);

		if (transferred.has_value() == false)
			return std::unexpected(transferred.error());

		return plan;
	}
	inline result<write_plan> write_views(const view& target, const view& source, std::span<std::byte> scratch = {})
	{
		return std::visit([&](auto to, auto from)
		{
			return write_span(to, from, scratch);
		}, target, source);
	}
}
