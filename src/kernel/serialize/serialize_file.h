#pragma once
#include "../serialize_namespace.h"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include "serialize_data_def.h"
#include "serialize_rule.h"

namespace rule_serialize_file
{

	template<typename var_set_t, typename cmd_set_t, typename stack_t, typename ip_t, typename layout_t>
	rule_serialize::result save_file(var_set_t& var_set_v, cmd_set_t& cmd_set_v, stack_t& stack_v, const ip_t& ip_v, std::uint64_t external_version_v, const layout_t& layout_v, const std::filesystem::path& path_v)
	{
		if (path_v.empty())
			return std::unexpected(kernel_error::serialize__io_error);

		std::error_code error_v;

		if (std::filesystem::exists(path_v, error_v) == true && std::filesystem::is_regular_file(path_v, error_v) == false)
			return std::unexpected(kernel_error::serialize__io_error);

		if (error_v)
			return std::unexpected(kernel_error::serialize__io_error);

		std::ofstream out_v(path_v, std::ios::binary | std::ios::trunc);

		if (out_v.good() == false)
			return std::unexpected(kernel_error::serialize__io_error);

		return rule_serialize::serialize_state(var_set_v, cmd_set_v, stack_v, ip_v, external_version_v, layout_v, out_v);
	}

	template<typename var_set_t, typename cmd_set_t, typename stack_t, typename ip_t, typename cmd_def_set_t, typename layout_t>
	rule_serialize::result load_file(var_set_t& var_set_v, cmd_set_t& cmd_set_v, stack_t& stack_v, ip_t& ip_out, const cmd_def_set_t& cmd_def_set_v, std::uint64_t external_version_v, const layout_t& layout_v, const std::filesystem::path& path_v)
	{
		if (path_v.empty())
			return std::unexpected(kernel_error::serialize__io_error);

		std::error_code error_v;

		if (std::filesystem::is_regular_file(path_v, error_v) == false)
			return std::unexpected(kernel_error::serialize__io_error);

		if (error_v)
			return std::unexpected(kernel_error::serialize__io_error);

		const std::uintmax_t file_size_v = std::filesystem::file_size(path_v, error_v);

		if (error_v)
			return std::unexpected(kernel_error::serialize__io_error);

		if (file_size_v > static_cast<std::uintmax_t>(rule_serialize::SERIALIZE_MAX_FILE_SIZE))
			return std::unexpected(kernel_error::serialize__limit_exceeded);

		std::ifstream in_v(path_v, std::ios::binary);

		if (in_v.good() == false)
			return std::unexpected(kernel_error::serialize__io_error);

		rule_serialize::result result_v = rule_serialize::deserialize_state(var_set_v, cmd_set_v, stack_v, ip_out, cmd_def_set_v, external_version_v, layout_v, in_v);

		if (result_v.has_value() == false)
		{
			var_set_v.clear();
			cmd_set_v.clear();
			stack_v.clear();
		}

		return result_v;
	}
}
