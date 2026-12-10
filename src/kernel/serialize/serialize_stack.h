#pragma once
#include "../serialize_namespace.h"
#include <cstdint>
#include <vector>
#include "serialize_data_def.h"
#include "serialize_io.h"
#include "serialize_stack_data_def.h"

namespace rule_serialize_stack
{

	template<typename stack_t, typename ip_t>
	rule_serialize::result write(rule_serialize::stream_writer& writer_v, const stack_t& stack_v, const ip_t& ip_v)
	{
		writer_v.put_u64(static_cast<std::uint64_t>(stack_v.size()));

		for (const typename stack_t::value_type& ip_entry_v : stack_v)
		{
			const rule_serialize_stack_data_def::stack_record frame(static_cast<std::uint64_t>(ip_entry_v.get_cmd_set_index()), static_cast<std::uint64_t>(ip_entry_v.get_index()));

			writer_v.put_u64(frame.get_ownership());
			writer_v.put_u64(frame.get_index());
		}

		const rule_serialize_stack_data_def::stack_record current(static_cast<std::uint64_t>(ip_v.get_cmd_set_index()), static_cast<std::uint64_t>(ip_v.get_index()));

		writer_v.put_u64(current.get_ownership());
		writer_v.put_u64(current.get_index());

		if (writer_v.good() == false)
			return std::unexpected(kernel_error::serialize__io_error);

		return {};
	}

	template<typename stack_t, typename ip_t>
	rule_serialize::result read(rule_serialize::stream_reader& reader_v, stack_t& stack_v, ip_t& ip_out)
	{
		using frame_ip_t = typename stack_t::value_type;
		std::uint64_t frame_count_v = 0;

		if (reader_v.get_u64(frame_count_v) == false)
			return std::unexpected(kernel_error::serialize__truncated);

		if (frame_count_v > rule_serialize::SERIALIZE_MAX_ELEMENTS)
			return std::unexpected(kernel_error::serialize__limit_exceeded);

		std::vector<frame_ip_t> frames_v;

		try
		{
			frames_v.reserve(static_cast<std::size_t>(frame_count_v));
		}
		catch (...)
		{
			return std::unexpected(kernel_error::serialize__stack_restore_failed);
		}

		for (std::uint64_t frame_index = 0; frame_index < frame_count_v; frame_index++)
		{
			std::uint64_t ownership_v = 0;
			std::uint64_t index_v = 0;

			if (!reader_v.get_u64(ownership_v) || !reader_v.get_u64(index_v))
				return std::unexpected(kernel_error::serialize__truncated);

			const rule_serialize_stack_data_def::stack_record frame(ownership_v, index_v);

			frames_v.emplace_back(static_cast<typename frame_ip_t::command_set_index>(frame.get_ownership()), static_cast<typename frame_ip_t::command_index>(frame.get_index()));
		}

		std::uint64_t ip_ownership_v = 0;
		std::uint64_t ip_index_v = 0;

		if (!reader_v.get_u64(ip_ownership_v) || !reader_v.get_u64(ip_index_v))
			return std::unexpected(kernel_error::serialize__truncated);

		const rule_serialize_stack_data_def::stack_record current(ip_ownership_v, ip_index_v);

		stack_v.assign(frames_v.begin(), frames_v.end());
		ip_out = ip_t(static_cast<typename ip_t::command_set_index>(current.get_ownership()), static_cast<typename ip_t::command_index>(current.get_index()));

		return {};
	}
}
