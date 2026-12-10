#pragma once
#include "../command/cmd_data_def.h"
#include <expected>
#include <span>
#include <array>
#include <type_traits>

namespace rule_target_codec
{
	static_assert(cmd_data::RAW_BYTES_SIZE_FIELD_BASE == 8 && cmd_data::RAW_BYTES_SIZE_VAR_TARGET == 48 && cmd_data::RAW_BYTES_SIZE_CMD_TARGET == 48 && cmd_data::RAW_BYTES_ORDER == std::endian::big);

	enum class error
	{
		buffer_too_small,
		invalid_mode,
	};

	namespace detail
	{
		inline std::uint64_t read_field(std::span<const std::byte> bytes, std::size_t field) noexcept
		{
			std::uint64_t value = 0;

			for (std::size_t byte_index = 0; byte_index < 8; ++byte_index)
				value = (value << 8) | std::to_integer<unsigned>(bytes[field * 8 + byte_index]);

			return value;
		}
		template<typename type_t>
		std::expected<type_t, error> decode(std::span<const std::byte> bytes)
		{
			if (bytes.size() < 48)
				return std::unexpected(error::buffer_too_small);

			using mode_type = decltype(type_t{}.handle_type);
			const std::uint64_t mode = read_field(bytes, 0);

			if (mode >= static_cast<std::uint64_t>(mode_type::invalid))
				return std::unexpected(error::invalid_mode);

			return type_t(static_cast<mode_type>(mode), read_field(bytes, 1), read_field(bytes, 2), read_field(bytes, 3), read_field(bytes, 4), read_field(bytes, 5));
		}
	}

	inline std::expected<cmd_data::var_target, error> decode_var(std::span<const std::byte> bytes)
	{
		return detail::decode<cmd_data::var_target>(bytes);
	}
	inline std::expected<cmd_data::cmd_target, error> decode_cmd(std::span<const std::byte> bytes)
	{
		return detail::decode<cmd_data::cmd_target>(bytes);
	}

	template<typename type_t>
	requires(std::is_same_v<type_t, cmd_data::var_target> || std::is_same_v<type_t, cmd_data::cmd_target>)
	std::expected<void, error> encode(const type_t& target, std::span<std::byte> bytes)
	{
		if (bytes.size() < 48)
			return std::unexpected(error::buffer_too_small);

		using mode_type = decltype(target.handle_type);

		if (static_cast<std::uint64_t>(target.handle_type) >= static_cast<std::uint64_t>(mode_type::invalid))
			return std::unexpected(error::invalid_mode);

		const std::array<std::uint64_t, 6> fields{static_cast<std::uint64_t>(target.handle_type), target.ownership, target.index, target.type, target.begin, target.width};

		for (std::size_t field = 0; field < fields.size(); ++field)
		{
			for (std::size_t byte_index = 0; byte_index < 8; ++byte_index)
				bytes[field * 8 + byte_index] = static_cast<std::byte>((fields[field] >> ((7 - byte_index) * 8)) & 0xff);
		}

		return {};
	}

	struct decoder
	{
	public:
		std::expected<cmd_data::var_target, error> decode_var(std::span<const std::byte> bytes) const
		{
			return rule_target_codec::decode_var(bytes);
		}
		std::expected<cmd_data::cmd_target, error> decode_cmd(std::span<const std::byte> bytes) const
		{
			return rule_target_codec::decode_cmd(bytes);
		}
	};
}
