#pragma once
#include "../transformation/transform.h"
#include <algorithm>
#include <functional>

namespace rule_write
{
	enum class operation
	{
		copy,
		encode,
		decode
	};
	enum class error_code
	{
		type_mismatch,
		source_too_small,
		target_too_small,
		size_overflow,
		assignment_may_throw,
		scratch_too_small,
		scratch_alias,
		transform_failed,
	};
	struct error
	{
	public:
		error_code code;
		std::size_t element = 0;
		std::size_t required = 0;
		std::optional<rule_transform::error> transform = std::nullopt;
	};
	template<typename type_t>
	using result = std::expected<type_t, error>;
	struct write_plan
	{
	public:
		operation action = operation::copy;
		std::size_t elements = 0;
		std::size_t source_bytes = 0;
		std::size_t target_bytes = 0;
		std::size_t encoded_width = 0;
	};
	using view = std::variant<std::span<std::byte>, std::span<cmd_data::cmd_type>, std::span<cmd_data::imm_target>, std::span<cmd_data::var_target>, std::span<cmd_data::cmd_target>, std::span<cmd_data::cmd_op_single>>;

	namespace detail
	{
		inline bool overlaps(const void* left, std::size_t left_size, const void* right, std::size_t right_size) noexcept
		{
			if (left_size == 0 || right_size == 0)
				return false;

			const std::uintptr_t a = reinterpret_cast<std::uintptr_t>(left);
			const std::uintptr_t b = reinterpret_cast<std::uintptr_t>(right);

			return a <= b ? b - a < left_size : a - b < right_size;
		}
		inline result<std::size_t> multiply(std::size_t count, std::size_t width)
		{
			if (count > std::numeric_limits<std::size_t>::max() / width)
				return std::unexpected(error{error_code::size_overflow});

			return count * width;
		}
	}
}
