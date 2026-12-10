#pragma once
#include "transform_data_def.h"
#include <optional>

namespace rule_transform
{
	template<typename type_t>
	requires scalar_type<type_t>
	type_t transform_val_bytes_order(type_t value) noexcept
	{
		if constexpr (std::endian::native == cmd_data::RAW_BYTES_ORDER || sizeof(type_t) == 1)
		{
			return value;
		}
		else if constexpr (std::is_integral_v<type_t>)
		{
			return std::byteswap(value);
		}
		else
		{
			static_assert(std::numeric_limits<type_t>::is_iec559);

			using bits = std::conditional_t<sizeof(type_t) == 4, std::uint32_t, std::uint64_t>;

			return std::bit_cast<type_t>(std::byteswap(std::bit_cast<bits>(value)));
		}
	}

	template<value_type type_t>
	result<void> encode(const type_t& input, std::span<std::byte> output)
	{
		constexpr std::size_t width = encoded_size<type_t>;

		if (output.size() < width)
			return std::unexpected(error{error_code::buffer_too_small, width, std::nullopt});

		const type_t value = input;
		std::array<std::byte, width> prepared{};

		if constexpr (scalar_type<type_t>)
		{
			const type_t wire = transform_val_bytes_order(value);

			std::memcpy(prepared.data(), &wire, sizeof(type_t));
		}
		else if constexpr (std::is_same_v<type_t, std::byte>)
		{
			prepared[0] = value;
		}
		else if constexpr (std::is_same_v<type_t, cmd_data::var_target> || std::is_same_v<type_t, cmd_data::cmd_target>)
		{
			std::expected<void, rule_target_codec::error> encoded = rule_target_codec::encode(value, prepared);

			if (encoded.has_value() == false)
				return std::unexpected(detail::target_error(encoded.error(), width));
		}
		else if constexpr (std::is_same_v<type_t, cmd_data::imm_target>)
		{
			if (static_cast<std::uint64_t>(value.type) >= static_cast<std::uint64_t>(cmd_data::imm_type::invalid))
				return std::unexpected(error{error_code::invalid_mode, width, std::nullopt});

			detail::write_field(static_cast<std::uint64_t>(value.type), prepared);
			std::memcpy(prepared.data() + 8, value.data.data(), value.data.size());
		}
		else
		{
			if (value.valueless_by_exception() == true || value.index() > 2)
				return std::unexpected(error{error_code::invalid_operand_tag, width, std::nullopt});

			detail::write_field(value.index(), prepared);

			result<void> encoded = std::visit([&](const auto& target)
			{
				return encode(target, std::span<std::byte>(prepared).subspan(8));
			}, value);

			if (encoded.has_value() == false)
				return std::unexpected(encoded.error());
		}

		std::memmove(output.data(), prepared.data(), width);

		return {};
	}

	template<value_type type_t>
	result<type_t> decode(std::span<const std::byte> input)
	{
		constexpr std::size_t width = encoded_size<type_t>;

		if (input.size() < width)
			return std::unexpected(error{error_code::buffer_too_small, width, std::nullopt});

		if constexpr (scalar_type<type_t>)
		{
			type_t wire{};

			std::memcpy(&wire, input.data(), sizeof(type_t));

			return transform_val_bytes_order(wire);
		}
		else if constexpr (std::is_same_v<type_t, std::byte>)
		{
			return input[0];
		}
		else if constexpr (std::is_same_v<type_t, cmd_data::var_target> || std::is_same_v<type_t, cmd_data::cmd_target>)
		{
			std::expected<type_t, rule_target_codec::error> decoded = [&]
			{
				if constexpr (std::is_same_v<type_t, cmd_data::var_target>)
					return rule_target_codec::decode_var(input);
				else
					return rule_target_codec::decode_cmd(input);
			}();

			if (decoded.has_value() == false)
				return std::unexpected(detail::target_error(decoded.error(), width));

			return decoded.value();
		}
		else if constexpr (std::is_same_v<type_t, cmd_data::imm_target>)
		{
			const std::uint64_t mode = detail::read_field(input);

			if (mode >= static_cast<std::uint64_t>(cmd_data::imm_type::invalid))
				return std::unexpected(error{error_code::invalid_mode, width, std::nullopt});

			std::array<std::byte, cmd_data::imm_width_byte_max> bytes{};

			std::memcpy(bytes.data(), input.data() + 8, bytes.size());

			return cmd_data::imm_target(static_cast<cmd_data::imm_type>(mode), bytes);
		}
		else
		{
			const std::uint64_t tag = detail::read_field(input);

			if (tag > 2)
				return std::unexpected(error{error_code::invalid_operand_tag, width, std::nullopt});

			std::span<const std::byte> payload = input.subspan(8);

			if (tag == 0)
			{
				result<cmd_data::imm_target> value = decode<cmd_data::imm_target>(payload);

				if (!value)
					return std::unexpected(value.error());

				return type_t(value.value());
			}
			if (tag == 1)
			{
				result<cmd_data::var_target> value = decode<cmd_data::var_target>(payload);

				if (!value)
					return std::unexpected(value.error());

				return type_t(value.value());
			}

			result<cmd_data::cmd_target> value = decode<cmd_data::cmd_target>(payload);

			if (!value)
				return std::unexpected(value.error());

			return type_t(value.value());
		}
	}

	template<value_type type_t>
	result<void> transform_raw_bytes_to(std::span<const std::byte> input, type_t& output)
	{
		static_assert(std::is_nothrow_copy_assignable_v<type_t>);

		result<type_t> decoded = decode<type_t>(input);

		if (!decoded)
			return std::unexpected(decoded.error());

		output = decoded.value();

		return {};
	}
	template<value_type type_t>
	result<void> transform_tgt_to_raw_bytes(const type_t& input, std::span<std::byte> output)
	{
		return encode(input, output);
	}
}
