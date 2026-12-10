#pragma once
#include "../serialize_namespace.h"
#include <cstdint>
#include <istream>
#include <ostream>
#include <limits>
#include "serialize_data_def.h"
#include "serialize_io.h"
#include "serialize_header.h"
#include "serialize_header_data_def.h"
#include "serialize_var.h"
#include "serialize_cmd.h"
#include "serialize_stack.h"

namespace rule_serialize
{

	template<typename operand_t, typename imm_t, typename var_t, typename cmd_t, typename base_t>
	serialize_layout make_layout() noexcept
	{
		serialize_layout layout_v;

		layout_v.set_operand(static_cast<std::uint32_t>(sizeof(operand_t)));
		layout_v.set_imm_target(static_cast<std::uint32_t>(sizeof(imm_t)));
		layout_v.set_var_target(static_cast<std::uint32_t>(sizeof(var_t)));
		layout_v.set_cmd_target(static_cast<std::uint32_t>(sizeof(cmd_t)));
		layout_v.set_var_base(static_cast<std::uint32_t>(sizeof(base_t)));

		return layout_v;
	}

	template<typename var_set_t, typename cmd_set_t, typename stack_t, typename ip_t, typename layout_t>
	result serialize_state(var_set_t& var_set_v, cmd_set_t& cmd_set_v, stack_t& stack_v, const ip_t& ip_v, std::uint64_t external_version_v, const layout_t& layout_v, std::ostream& out_v)
	{
		const std::streampos header_pos_v = out_v.tellp();

		if (header_pos_v == std::streampos(-1))
			return std::unexpected(kernel_error::serialize__io_error);

		const ::rule_serialize_header_data_def::serialize_header_info header_placeholder_v(external_version_v, 0, 0, layout_v);

		if (rule_serialize_header::write(out_v, header_placeholder_v).has_value() == false)
			return std::unexpected(kernel_error::serialize__io_error);

		stream_writer writer_v(out_v);
		result var_result_v = rule_serialize_var::write(writer_v, var_set_v);

		if (var_result_v.has_value() == false)
			return var_result_v;

		result cmd_result_v = rule_serialize_cmd::write(writer_v, cmd_set_v);

		if (cmd_result_v.has_value() == false)
			return cmd_result_v;

		result stack_result_v = rule_serialize_stack::write(writer_v, stack_v, ip_v);

		if (stack_result_v.has_value() == false)
			return stack_result_v;

		if (writer_v.good() == false)
			return std::unexpected(kernel_error::serialize__io_error);

		const std::streampos end_pos_v = out_v.tellp();

		if (end_pos_v == std::streampos(-1))
			return std::unexpected(kernel_error::serialize__io_error);

		out_v.seekp(header_pos_v);

		if (out_v.good() == false)
			return std::unexpected(kernel_error::serialize__io_error);

		const ::rule_serialize_header_data_def::serialize_header_info header_final_v(external_version_v, writer_v.get_count(), writer_v.get_crc(), layout_v);

		if (rule_serialize_header::write(out_v, header_final_v).has_value() == false)
			return std::unexpected(kernel_error::serialize__io_error);

		out_v.seekp(end_pos_v);
		out_v.flush();

		if (out_v.good() == false)
			return std::unexpected(kernel_error::serialize__io_error);

		return {};
	}

	template<typename var_set_t, typename cmd_set_t, typename stack_t, typename ip_t, typename cmd_def_set_t, typename layout_t>
	result deserialize_state(var_set_t& var_set_v, cmd_set_t& cmd_set_v, stack_t& stack_v, ip_t& ip_out, const cmd_def_set_t& cmd_def_set_v, std::uint64_t external_version_v, const layout_t& layout_v, std::istream& in_v)
	{
		std::uint64_t file_version_v = 0;
		std::uint64_t payload_size_v = 0;
		std::uint32_t crc_v = 0;
		serialize_layout file_layout_v;

		result header_result_v = rule_serialize_header::read(in_v, file_layout_v, payload_size_v, crc_v, file_version_v);

		if (header_result_v.has_value() == false)
			return header_result_v;

		if (file_version_v != external_version_v)
			return std::unexpected(kernel_error::serialize__external_version_mismatch);

		if (file_layout_v != layout_v)
			return std::unexpected(kernel_error::serialize__layout_mismatch);

		stream_reader reader_v(in_v);
		result var_result_v = rule_serialize_var::read(reader_v, var_set_v);

		if (var_result_v.has_value() == false)
			return var_result_v;

		result cmd_result_v = rule_serialize_cmd::read(reader_v, cmd_set_v, cmd_def_set_v);

		if (cmd_result_v.has_value() == false)
			return cmd_result_v;

		result stack_result_v = rule_serialize_stack::read(reader_v, stack_v, ip_out);

		if (stack_result_v.has_value() == false)
			return stack_result_v;

		if (reader_v.good() == false)
			return std::unexpected(kernel_error::serialize__io_error);

		if (reader_v.get_count() != payload_size_v)
			return std::unexpected(kernel_error::serialize__payload_size_mismatch);

		if (reader_v.get_crc() != crc_v)
			return std::unexpected(kernel_error::serialize__crc_mismatch);

		return {};
	}
}
