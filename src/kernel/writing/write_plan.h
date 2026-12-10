#pragma once
#include "write_data_def.h"

namespace rule_write
{
	template<typename target_type, typename source_type>
	result<write_plan> plan_write(std::size_t target_count, std::size_t source_count)
	{
		using target = std::remove_cv_t<target_type>;
		using source = std::remove_cv_t<source_type>;
		write_plan plan;

		if (target_count == 0 && source_count == 0)
			return plan;

		if constexpr (std::is_same_v<target, source>)
		{
			if (source_count < target_count)
				return std::unexpected(error{error_code::source_too_small, 0, target_count});

			plan.elements = target_count;
			if constexpr (rule_transform::value_type<target>)
				plan.encoded_width = rule_transform::encoded_size<target>;
		}
		else if constexpr (std::is_same_v<target, std::byte> && rule_transform::value_type<source>)
		{
			plan.action = operation::encode;
			plan.encoded_width = rule_transform::encoded_size<source>;

			if (target_count < plan.encoded_width)
				return std::unexpected(error{error_code::target_too_small, 0, plan.encoded_width});

			plan.elements = std::min(target_count / plan.encoded_width, source_count);
		}
		else if constexpr (std::is_same_v<source, std::byte> && rule_transform::value_type<target>)
		{
			plan.action = operation::decode;
			plan.encoded_width = rule_transform::encoded_size<target>;

			if (source_count < plan.encoded_width)
				return std::unexpected(error{error_code::source_too_small, 0, plan.encoded_width});

			plan.elements = std::min(source_count / plan.encoded_width, target_count);
		}
		else
		{
			return std::unexpected(error{error_code::type_mismatch});
		}

		result<std::size_t> source_bytes = detail::multiply(plan.elements, plan.action == operation::decode ? plan.encoded_width : sizeof(source));
		result<std::size_t> target_bytes = detail::multiply(plan.elements, plan.action == operation::encode ? plan.encoded_width : sizeof(target));

		if (source_bytes.has_value() == false)
			return std::unexpected(source_bytes.error());
		if (target_bytes.has_value() == false)
			return std::unexpected(target_bytes.error());

		plan.source_bytes = source_bytes.value();
		plan.target_bytes = target_bytes.value();

		return plan;
	}
}
