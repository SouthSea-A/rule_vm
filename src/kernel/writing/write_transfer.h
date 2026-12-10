#pragma once
#include "write_plan.h"

namespace rule_write::detail
{
	template<typename target_type, typename source_type, std::size_t target_extent, std::size_t source_extent>
	result<void> copy_span(std::span<target_type, target_extent> target, std::span<source_type, source_extent> source, const write_plan& plan)
	{
		if constexpr (std::is_trivially_copyable_v<target_type>)
		{
			std::memmove(target.data(), source.data(), plan.target_bytes);
		}
		else if constexpr (std::is_nothrow_copy_assignable_v<target_type>)
		{
			const bool before = std::less<const void*>{}(target.data(), source.data());

			if (before || detail::overlaps(target.data(), plan.target_bytes, source.data(), plan.source_bytes) == false)
			{
				for (std::size_t element_index = 0; element_index < plan.elements; ++element_index)
					target[element_index] = source[element_index];
			}
			else
			{
				for (std::size_t element_index = plan.elements; element_index > 0; --element_index)
					target[element_index - 1] = source[element_index - 1];
			}
		}
		else
		{
			return std::unexpected(error{error_code::assignment_may_throw});
		}

		return {};
	}

	inline result<bool> check_scratch(const void* target, const void* source, const write_plan& plan, std::span<std::byte> scratch)
	{
		const bool overlapping = overlaps(target, plan.target_bytes, source, plan.source_bytes);
		const std::size_t required = plan.action == operation::encode ? plan.target_bytes : plan.source_bytes;

		if (overlapping == false)
			return false;
		if (scratch.size() < required)
			return std::unexpected(error{error_code::scratch_too_small, 0, required});
		if (overlaps(scratch.data(), required, source, plan.source_bytes) || overlaps(scratch.data(), required, target, plan.target_bytes))
			return std::unexpected(error{error_code::scratch_alias, 0, required});

		return true;
	}
	template<typename source_type, std::size_t source_extent>
	result<void> encode_span(std::span<std::byte> target, std::span<source_type, source_extent> source, const write_plan& plan, bool staged, std::span<std::byte> scratch)
	{
		using source_value = std::remove_const_t<source_type>;
		std::array<std::byte, rule_transform::encoded_size<source_value>> precheck{};
		std::span<std::byte> output = staged ? scratch.first(plan.target_bytes) : target.first(plan.target_bytes);

		for (std::size_t element_index = 0; element_index < plan.elements; ++element_index)
		{
			std::span<std::byte> bytes = staged ? output.subspan(element_index * plan.encoded_width, plan.encoded_width) : std::span<std::byte>(precheck);

			rule_transform::result<void> encoded = rule_transform::encode(source[element_index], bytes);

			if (encoded.has_value() == false)
				return std::unexpected(error{error_code::transform_failed, element_index, 0, encoded.error()});
		}

		if (staged)
		{
			std::memmove(target.data(), output.data(), plan.target_bytes);
		}
		else
		{

			for (std::size_t element_index = 0; element_index < plan.elements; ++element_index)
				(void)rule_transform::encode(source[element_index], output.subspan(element_index * plan.encoded_width, plan.encoded_width));
		}

		return {};
	}
	template<typename target_type, std::size_t target_extent>
	result<void> decode_span(std::span<target_type, target_extent> target, std::span<const std::byte> source, const write_plan& plan, bool staged, std::span<std::byte> scratch)
	{
		static_assert(std::is_nothrow_copy_assignable_v<target_type>);

		std::span<const std::byte> input = source.first(plan.source_bytes);

		if (staged)
		{
			std::memcpy(scratch.data(), input.data(), input.size());

			input = scratch.first(plan.source_bytes);
		}

		for (std::size_t element_index = 0; element_index < plan.elements; ++element_index)
		{
			rule_transform::result<target_type> decoded = rule_transform::decode<target_type>(input.subspan(element_index * plan.encoded_width, plan.encoded_width));

			if (decoded.has_value() == false)
				return std::unexpected(error{error_code::transform_failed, element_index, 0, decoded.error()});
		}

		for (std::size_t element_index = 0; element_index < plan.elements; ++element_index)
			target[element_index] = rule_transform::decode<target_type>(input.subspan(element_index * plan.encoded_width, plan.encoded_width)).value();

		return {};
	}
	template<typename target_type, typename source_type, std::size_t target_extent, std::size_t source_extent>
	result<void> convert_span(std::span<target_type, target_extent> target, std::span<source_type, source_extent> source, const write_plan& plan, std::span<std::byte> scratch)
	{
		result<bool> checked = check_scratch(target.data(), source.data(), plan, scratch);

		if (checked.has_value() == false)
			return std::unexpected(checked.error());

		if constexpr (std::is_same_v<target_type, std::byte>)
			return encode_span(std::span<std::byte>(target), source, plan, checked.value(), scratch);
		else
			return decode_span(target, std::span<const std::byte>(source), plan, checked.value(), scratch);
	}
}
