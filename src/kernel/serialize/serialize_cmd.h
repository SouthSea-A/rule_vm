#pragma once
#include "../resource/rc_data_def.h"
#include "../serialize_namespace.h"
#include <cstdint>
#include <cstring>
#include <span>
#include <variant>
#include <array>
#include <limits>
#include <type_traits>
#include "../command/cmd_data_def.h"
#include "serialize_data_def.h"
#include "serialize_io.h"
#include "serialize_cmd_data_def.h"

namespace rule_serialize_cmd
{
	namespace detail
	{
		constexpr std::size_t OPERAND_FIELD_COUNT = 6;
		constexpr std::size_t OPERAND_FIELD_BYTES = 8;
		constexpr std::size_t OPERAND_TAG_BYTES = 8;

		inline void write_field(std::span<std::byte> bytes_v, std::uint64_t value_v) noexcept
		{
			for (std::size_t byte_index = 0; byte_index < OPERAND_FIELD_BYTES; byte_index++)
				bytes_v[byte_index] = static_cast<std::byte>((value_v >> ((7 - byte_index) * 8)) & 0xff);

			return;
		}
		inline std::uint64_t read_field(std::span<const std::byte> bytes_v) noexcept
		{
			std::uint64_t value_v = 0;

			for (std::size_t byte_index = 0; byte_index < OPERAND_FIELD_BYTES; byte_index++)
				value_v = (value_v << 8) | static_cast<std::uint64_t>(bytes_v[byte_index]);

			return value_v;
		}

		template<typename target_t>
		constexpr std::size_t target_bytes() noexcept
		{
			if constexpr (std::is_same_v<target_t, cmd_data::imm_target>)
				return OPERAND_FIELD_BYTES * 2;

			return OPERAND_FIELD_BYTES * OPERAND_FIELD_COUNT;
		}

		template<typename target_t>
		void write_target(std::span<std::byte> bytes_v, const target_t& target_v) noexcept
		{
			write_field(bytes_v, static_cast<std::uint64_t>(target_v.get_handle_type()));
			write_field(bytes_v.subspan(OPERAND_FIELD_BYTES * 1), static_cast<std::uint64_t>(target_v.get_ownership()));
			write_field(bytes_v.subspan(OPERAND_FIELD_BYTES * 2), static_cast<std::uint64_t>(target_v.get_index()));
			write_field(bytes_v.subspan(OPERAND_FIELD_BYTES * 3), static_cast<std::uint64_t>(target_v.get_type()));
			write_field(bytes_v.subspan(OPERAND_FIELD_BYTES * 4), static_cast<std::uint64_t>(target_v.get_begin()));
			write_field(bytes_v.subspan(OPERAND_FIELD_BYTES * 5), static_cast<std::uint64_t>(target_v.get_width()));

			return;
		}
		inline void write_target(std::span<std::byte> bytes_v, const cmd_data::imm_target& target_v) noexcept
		{
			write_field(bytes_v, static_cast<std::uint64_t>(target_v.get_type()));

			const std::array<cmd_data::cmd_var_base_type, cmd_data::imm_width_byte_max>& data_v = target_v.get_data();

			std::memcpy(bytes_v.data() + OPERAND_FIELD_BYTES, data_v.data(), data_v.size());

			return;
		}

		template<typename target_t>
		target_t read_target(std::span<const std::byte> bytes_v) noexcept
		{
			using mode_type = decltype(target_t{}.handle_type);

			return target_t(
			    static_cast<mode_type>(read_field(bytes_v)),
			    read_field(bytes_v.subspan(OPERAND_FIELD_BYTES * 1)),
			    read_field(bytes_v.subspan(OPERAND_FIELD_BYTES * 2)),
			    read_field(bytes_v.subspan(OPERAND_FIELD_BYTES * 3)),
			    read_field(bytes_v.subspan(OPERAND_FIELD_BYTES * 4)),
			    read_field(bytes_v.subspan(OPERAND_FIELD_BYTES * 5)));
		}
		inline cmd_data::imm_target read_target_imm(std::span<const std::byte> bytes_v) noexcept
		{
			std::array<cmd_data::cmd_var_base_type, cmd_data::imm_width_byte_max> data_v{};

			std::memcpy(data_v.data(), bytes_v.data() + OPERAND_FIELD_BYTES, data_v.size());

			return cmd_data::imm_target(static_cast<cmd_data::imm_type>(read_field(bytes_v)), data_v);
		}

		inline bool read_bytes(rule_serialize::stream_reader& reader_v, std::span<std::byte> bytes_v)
		{
			return reader_v.get_bytes(bytes_v);
		}

		template<typename op_t>
		rule_serialize::result write_op(rule_serialize::stream_writer& writer_v, const op_t& op_v)
		{
			if (op_v.valueless_by_exception() == true || op_v.index() > 2)
				return std::unexpected(kernel_error::serialize__invalid_section);

			std::array<std::byte, rule_serialize::SERIALIZE_MAX_TARGET_BYTES> buffer_v{};
			std::size_t payload_size_v = 0;

			std::visit([&](const auto& target_v)
			{
				using target_t = std::decay_t<decltype(target_v)>;

				payload_size_v = detail::target_bytes<target_t>();
				detail::write_target(std::span<std::byte>(buffer_v.data(), payload_size_v), target_v);
			}, op_v);

			writer_v.put_u8(static_cast<std::uint8_t>(op_v.index()));
			writer_v.put_bytes(std::span<const std::byte>(buffer_v.data(), payload_size_v));

			return {};
		}

		template<typename op_t>
		rule_serialize::result read_op(rule_serialize::stream_reader& reader_v, op_t& op_save)
		{
			std::uint8_t tag_v = 0;

			if (reader_v.get_u8(tag_v) == false)
				return std::unexpected(kernel_error::serialize__truncated);

			std::array<std::byte, rule_serialize::SERIALIZE_MAX_TARGET_BYTES> buffer_v{};

			switch (tag_v)
			{
			case 0:
			{
				const std::size_t size_v = detail::target_bytes<cmd_data::imm_target>();

				if (read_bytes(reader_v, std::span<std::byte>(buffer_v.data(), size_v)) == false)
					return std::unexpected(kernel_error::serialize__truncated);

				op_save.template emplace<cmd_data::imm_target>(detail::read_target_imm(std::span<const std::byte>(buffer_v.data(), size_v)));

				return {};
			}
			case 1:
			{
				const std::size_t size_v = detail::target_bytes<cmd_data::var_target>();

				if (read_bytes(reader_v, std::span<std::byte>(buffer_v.data(), size_v)) == false)
					return std::unexpected(kernel_error::serialize__truncated);

				op_save.template emplace<cmd_data::var_target>(detail::read_target<cmd_data::var_target>(std::span<const std::byte>(buffer_v.data(), size_v)));

				return {};
			}
			case 2:
			{
				const std::size_t size_v = detail::target_bytes<cmd_data::cmd_target>();

				if (read_bytes(reader_v, std::span<std::byte>(buffer_v.data(), size_v)) == false)
					return std::unexpected(kernel_error::serialize__truncated);

				op_save.template emplace<cmd_data::cmd_target>(detail::read_target<cmd_data::cmd_target>(std::span<const std::byte>(buffer_v.data(), size_v)));

				return {};
			}
			default:
			{
				return std::unexpected(kernel_error::serialize__invalid_section);
			}
			}
		}
	}

	template<typename cmd_set_t>
	rule_serialize::result write(rule_serialize::stream_writer& writer_v, cmd_set_t& cmd_set_v)
	{
		writer_v.put_u64(static_cast<std::uint64_t>(cmd_set_v.size()));

		for (typename cmd_set_t::iterator owner_it = cmd_set_v.begin(); owner_it != cmd_set_v.end(); ++owner_it)
		{
			typename cmd_set_t::resource_type& cmd_mgr_v = owner_it->get_content();
			const rule_serialize_cmd_data_def::cmd_owner_record owner_record_v(
			    static_cast<std::uint64_t>(owner_it->get_index()),
			    static_cast<std::uint64_t>(owner_it->get_ref()),
			    static_cast<std::uint64_t>(cmd_mgr_v.size()));

			writer_v.put_u64(owner_record_v.get_ownership());
			writer_v.put_u64(owner_record_v.get_ref());
			writer_v.put_u64(owner_record_v.get_element_count());

			for (typename cmd_set_t::resource_type::iterator element_it = cmd_mgr_v.begin(); element_it != cmd_mgr_v.end(); ++element_it)
			{
				const cmd_data::cmd_single element_v = *element_it;
				const std::span<cmd_data::cmd_op_single> content_v = element_v.get_content_span();
				cmd_data::cmd_mgr_res_size<typename cmd_set_t::resource_type::size_type> ref_res_v = cmd_mgr_v.get_ref(element_v.get_index());

				if (ref_res_v.has_value() == false)
					return std::unexpected(kernel_error::serialize__cmd_restore_failed);

				const rule_serialize_cmd_data_def::cmd_record element_record_v(
				    static_cast<std::uint64_t>(element_v.get_index()),
				    static_cast<std::uint64_t>(element_v.get_type().get()),
				    static_cast<std::uint64_t>(ref_res_v.value()),
				    static_cast<std::uint64_t>(content_v.size()));

				writer_v.put_u64(element_record_v.get_index());
				writer_v.put_u64(element_record_v.get_type());
				writer_v.put_u64(element_record_v.get_ref());
				writer_v.put_u64(element_record_v.get_op_count());

				for (const cmd_data::cmd_op_single& op_v : content_v)
				{
					rule_serialize::result written = detail::write_op(writer_v, op_v);

					if (written.has_value() == false)
						return written;
				}
			}
		}

		if (writer_v.good() == false)
			return std::unexpected(kernel_error::serialize__io_error);

		return {};
	}

	template<typename cmd_set_t, typename cmd_def_set_t>
	rule_serialize::result read(rule_serialize::stream_reader& reader_v, cmd_set_t& cmd_set_v, const cmd_def_set_t& cmd_def_set_v)
	{
		using owner_index_type = typename cmd_set_t::resource_type::index_type;
		using cmd_index_type = typename cmd_set_t::resource_type::index_type;
		using cmd_type_type = cmd_data::cmd_type;
		std::uint64_t owner_count_v = 0;

		if (reader_v.get_u64(owner_count_v) == false)
			return std::unexpected(kernel_error::serialize__truncated);

		if (owner_count_v > rule_serialize::SERIALIZE_MAX_MANAGERS)
			return std::unexpected(kernel_error::serialize__limit_exceeded);

		for (std::uint64_t owner_index = 0; owner_index < owner_count_v; owner_index++)
		{
			rule_serialize_cmd_data_def::cmd_owner_record owner_record_v;
			std::uint64_t ownership_v = 0;
			std::uint64_t owner_ref_v = 0;
			std::uint64_t element_count_v = 0;

			if (!reader_v.get_u64(ownership_v) || !reader_v.get_u64(owner_ref_v) || !reader_v.get_u64(element_count_v))
				return std::unexpected(kernel_error::serialize__truncated);

			owner_record_v.set_ownership(ownership_v);
			owner_record_v.set_ref(owner_ref_v);
			owner_record_v.set_element_count(element_count_v);

			if (owner_record_v.get_ref() == 0)
				return std::unexpected(kernel_error::serialize__limit_exceeded);

			if (owner_record_v.get_element_count() > rule_serialize::SERIALIZE_MAX_ELEMENTS)
				return std::unexpected(kernel_error::serialize__limit_exceeded);

			rc_data::rc_res_inst_ref<typename cmd_set_t::value_type> owner_res_v = cmd_set_v.add(static_cast<owner_index_type>(owner_record_v.get_ownership()), false);

			if (owner_res_v.has_value() == false)
				return std::unexpected(kernel_error::serialize__manager_restore_failed);

			for (std::uint64_t ref_index = 1; ref_index < owner_record_v.get_ref(); ref_index++)
				if (cmd_set_v.add(static_cast<owner_index_type>(owner_record_v.get_ownership()), true).has_value() == false)
					return std::unexpected(kernel_error::serialize__manager_restore_failed);

			rc_data::rc_res_inst_ref<typename cmd_set_t::value_type> owner_now_res = cmd_set_v.get(static_cast<owner_index_type>(owner_record_v.get_ownership()));

			if (owner_now_res.has_value() == false)
				return std::unexpected(kernel_error::serialize__manager_restore_failed);

			typename cmd_set_t::resource_type& cmd_mgr_v = owner_now_res.value().get().get_content();

			for (std::uint64_t element_index = 0; element_index < owner_record_v.get_element_count(); element_index++)
			{
				rule_serialize_cmd_data_def::cmd_record element_record_v;
				std::uint64_t index_v = 0;
				std::uint64_t type_v = 0;
				std::uint64_t ref_v = 0;
				std::uint64_t op_count_v = 0;

				if (!reader_v.get_u64(index_v) || !reader_v.get_u64(type_v) || !reader_v.get_u64(ref_v) || !reader_v.get_u64(op_count_v))
					return std::unexpected(kernel_error::serialize__truncated);

				element_record_v.set_index(index_v);
				element_record_v.set_type(type_v);
				element_record_v.set_ref(ref_v);
				element_record_v.set_op_count(op_count_v);

				if (element_record_v.get_ref() == 0)
					return std::unexpected(kernel_error::serialize__limit_exceeded);

				if (element_record_v.get_op_count() > rule_serialize::SERIALIZE_MAX_OPS)
					return std::unexpected(kernel_error::serialize__limit_exceeded);

				if (cmd_def_set_v.find(static_cast<typename cmd_def_set_t::key_type>(element_record_v.get_type())) == cmd_def_set_v.end())
					return std::unexpected(kernel_error::serialize__cmd_type_missing);

				if (cmd_mgr_v.add_set(static_cast<cmd_index_type>(element_record_v.get_index()), static_cast<cmd_type_type>(element_record_v.get_type()), 0, static_cast<cmd_data::cmd_op_width>(element_record_v.get_op_count()), false).has_value() == false)
					return std::unexpected(kernel_error::serialize__cmd_restore_failed);

				for (std::uint64_t ref_index = 1; ref_index < element_record_v.get_ref(); ref_index++)
					if (cmd_mgr_v.add_set(static_cast<cmd_index_type>(element_record_v.get_index()), static_cast<cmd_type_type>(element_record_v.get_type()), 0, static_cast<cmd_data::cmd_op_width>(element_record_v.get_op_count()), true).has_value() == false)
						return std::unexpected(kernel_error::serialize__cmd_restore_failed);

				if (element_record_v.get_op_count() == 0)
					continue;

				cmd_data::cmd_mgr_res_cmd<cmd_data::cmd_single> content_res_v = cmd_mgr_v.get(static_cast<cmd_index_type>(element_record_v.get_index()));

				if (content_res_v.has_value() == false)
					return std::unexpected(kernel_error::serialize__cmd_restore_failed);

				std::span<cmd_data::cmd_op_single> content_span_v = content_res_v.value().get_content_span();

				for (std::uint64_t op_index = 0; op_index < element_record_v.get_op_count(); op_index++)
				{
					rule_serialize::result read_res_v = detail::read_op(reader_v, content_span_v[static_cast<std::size_t>(op_index)]);

					if (read_res_v.has_value() == false)
						return read_res_v;
				}
			}
		}

		return {};
	}
}
