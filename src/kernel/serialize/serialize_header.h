#pragma once
#include "../serialize_namespace.h"
#include <cstdint>
#include <istream>
#include <ostream>
#include "serialize_data_def.h"
#include "serialize_io.h"
#include "serialize_header_data_def.h"

namespace rule_serialize_header
{

	inline rule_serialize::result write(std::ostream& out_v, const rule_serialize_header_data_def::serialize_header_info& header_v)
	{
		rule_serialize::write_u64_raw(out_v, header_v.get_external_version());
		rule_serialize::write_u32_raw(out_v, rule_serialize::SERIALIZE_FORMAT_FLAG);
		rule_serialize::write_u32_raw(out_v, static_cast<std::uint32_t>(rule_serialize::SERIALIZE_HEADER_SIZE));
		rule_serialize::write_u32_raw(out_v, header_v.get_layout().get_operand());
		rule_serialize::write_u32_raw(out_v, header_v.get_layout().get_imm_target());
		rule_serialize::write_u32_raw(out_v, header_v.get_layout().get_var_target());
		rule_serialize::write_u32_raw(out_v, header_v.get_layout().get_cmd_target());
		rule_serialize::write_u32_raw(out_v, header_v.get_layout().get_var_base());
		rule_serialize::write_u64_raw(out_v, header_v.get_payload_size());
		rule_serialize::write_u32_raw(out_v, header_v.get_crc());

		if (out_v.good() == false)
			return std::unexpected(kernel_error::serialize__io_error);

		return {};
	}

	inline rule_serialize::result read(std::istream& in_v, rule_serialize::serialize_layout& layout_save, std::uint64_t& payload_size_save, std::uint32_t& crc_save, std::uint64_t& external_version_save)
	{
		std::uint64_t external_version_v = 0;
		std::uint32_t format_flag_v = 0;
		std::uint32_t header_size_v = 0;
		std::uint32_t operand_v = 0;
		std::uint32_t imm_target_v = 0;
		std::uint32_t var_target_v = 0;
		std::uint32_t cmd_target_v = 0;
		std::uint32_t var_base_v = 0;
		std::uint64_t payload_size_v = 0;
		std::uint32_t crc_v = 0;

		if (!rule_serialize::read_u64_raw(in_v, external_version_v) || !rule_serialize::read_u32_raw(in_v, format_flag_v) || !rule_serialize::read_u32_raw(in_v, header_size_v) || !rule_serialize::read_u32_raw(in_v, operand_v) || !rule_serialize::read_u32_raw(in_v, imm_target_v) || !rule_serialize::read_u32_raw(in_v, var_target_v) || !rule_serialize::read_u32_raw(in_v, cmd_target_v) || !rule_serialize::read_u32_raw(in_v, var_base_v) || !rule_serialize::read_u64_raw(in_v, payload_size_v) || !rule_serialize::read_u32_raw(in_v, crc_v))
			return std::unexpected(kernel_error::serialize__truncated);

		external_version_save = external_version_v;

		if (format_flag_v != rule_serialize::SERIALIZE_FORMAT_FLAG)
			return std::unexpected(kernel_error::serialize__magic_mismatch);

		if (header_size_v != static_cast<std::uint32_t>(rule_serialize::SERIALIZE_HEADER_SIZE))
			return std::unexpected(kernel_error::serialize__version_mismatch);

		layout_save.set_operand(operand_v);
		layout_save.set_imm_target(imm_target_v);
		layout_save.set_var_target(var_target_v);
		layout_save.set_cmd_target(cmd_target_v);
		layout_save.set_var_base(var_base_v);
		payload_size_save = payload_size_v;
		crc_save = crc_v;

		return {};
	}
}
