#pragma once
#include "../target_codec/target_codec.h"
#include <cstring>
#include <limits>
#include <optional>

namespace rule_transform
{
	enum class error_code
	{
		buffer_too_small,
		invalid_mode,
		invalid_operand_tag,
	};

	struct error
	{
	public:
		error_code code;
		std::size_t required;
		std::optional<rule_target_codec::error> target;
	};

	template<typename type_t>
	using result = std::expected<type_t, error>;

	template<typename type_t>
	inline constexpr bool scalar_type = std::is_same_v<type_t, std::int8_t> || std::is_same_v<type_t, std::uint8_t> || std::is_same_v<type_t, std::int16_t> || std::is_same_v<type_t, std::uint16_t> || std::is_same_v<type_t, std::int32_t> || std::is_same_v<type_t, std::uint32_t> || std::is_same_v<type_t, std::int64_t> || std::is_same_v<type_t, std::uint64_t> || std::is_same_v<type_t, float> || std::is_same_v<type_t, double>;

	template<typename type_t>
	concept value_type = scalar_type<type_t> || std::is_same_v<type_t, std::byte> || std::is_same_v<type_t, cmd_data::imm_target> || std::is_same_v<type_t, cmd_data::var_target> || std::is_same_v<type_t, cmd_data::cmd_target> || std::is_same_v<type_t, cmd_data::cmd_op_single>;

	template<value_type type_t>
	inline constexpr std::size_t encoded_size = []
	{
		if constexpr (std::is_same_v<type_t, cmd_data::cmd_op_single>)
			return cmd_data::RAW_BYTES_SIZE_CMD_OP;
		else if constexpr (std::is_same_v<type_t, cmd_data::imm_target>)
			return cmd_data::RAW_BYTES_SIZE_IMM_TARGET;
		else if constexpr (std::is_same_v<type_t, cmd_data::var_target>)
			return cmd_data::RAW_BYTES_SIZE_VAR_TARGET;
		else if constexpr (std::is_same_v<type_t, cmd_data::cmd_target>)
			return cmd_data::RAW_BYTES_SIZE_CMD_TARGET;
		else
			return sizeof(type_t);
	}();

	namespace detail
	{
		inline error target_error(rule_target_codec::error cause, std::size_t required)
		{
			return {cause == rule_target_codec::error::buffer_too_small ? error_code::buffer_too_small : error_code::invalid_mode, required, cause};
		}
		inline std::uint64_t read_field(std::span<const std::byte> bytes) noexcept
		{
			std::uint64_t value = 0;

			for (std::size_t byte_index = 0; byte_index < 8; ++byte_index)
				value = (value << 8) | std::to_integer<unsigned>(bytes[byte_index]);

			return value;
		}
		inline void write_field(std::uint64_t value, std::span<std::byte> bytes) noexcept
		{
			for (std::size_t byte_index = 0; byte_index < 8; ++byte_index)
				bytes[byte_index] = static_cast<std::byte>((value >> ((7 - byte_index) * 8)) & 0xff);
		}
	}
}
