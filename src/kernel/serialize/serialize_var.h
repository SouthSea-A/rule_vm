#pragma once
#include "../resource/rc_data_def.h"
#include "../variable/var_data_def.h"
#include "../serialize_namespace.h"
#include <cstdint>
#include <cstring>
#include <span>
#include <limits>
#include "serialize_data_def.h"
#include "serialize_io.h"
#include "serialize_var_data_def.h"

namespace rule_serialize_var
{

	template<typename var_set_t>
	rule_serialize::result write(rule_serialize::stream_writer& writer_v, const var_set_t& var_set_v)
	{
		using manager_type = typename var_set_t::resource_type;
		using value_type = typename manager_type::value_type;
		using allocator_type = typename manager_type::allocator_type;
		using block_type = vcont::var_block<value_type, allocator_type>;

		writer_v.put_u64(static_cast<std::uint64_t>(var_set_v.size()));

		for (typename var_set_t::const_iterator owner_it = var_set_v.begin(); owner_it != var_set_v.end(); ++owner_it)
		{
			const manager_type& var_mgr_v = owner_it->get_content();
			const rule_serialize_var_data_def::var_owner_record owner_record_v(
			    static_cast<std::uint64_t>(owner_it->get_index()),
			    static_cast<std::uint64_t>(owner_it->get_ref()),
			    static_cast<std::uint64_t>(var_mgr_v.size()));

			writer_v.put_u64(owner_record_v.get_ownership());
			writer_v.put_u64(owner_record_v.get_ref());
			writer_v.put_u64(owner_record_v.get_element_count());

			for (typename manager_type::const_iterator element_it = var_mgr_v.begin(); element_it != var_mgr_v.end(); ++element_it)
			{
				const var_data::var_sgl<value_type, allocator_type>& element_v = *element_it;
				const vcont::var_content<value_type, allocator_type>& content_v = element_v.get_content();
				const std::span<const block_type> blocks_v = content_v.get_blocks();
				const rule_serialize_var_data_def::var_record element_record_v(
				    static_cast<std::uint64_t>(element_v.get_index()),
				    static_cast<std::uint64_t>(element_v.get_type()),
				    static_cast<std::uint64_t>(element_v.get_ref()),
				    static_cast<std::uint64_t>(blocks_v.size()));

				writer_v.put_u64(element_record_v.get_index());
				writer_v.put_u64(element_record_v.get_type());
				writer_v.put_u64(element_record_v.get_ref());
				writer_v.put_u64(element_record_v.get_block_count());

				for (const block_type& block_v : blocks_v)
				{
					const rule_serialize_var_data_def::var_block_record block_record_v(
					    static_cast<std::uint64_t>(block_v.get_start()),
					    static_cast<std::uint64_t>(block_v.get_length()));
					const std::vector<value_type, allocator_type>& data_v = block_v.get_data();

					writer_v.put_u64(block_record_v.get_pos());
					writer_v.put_u64(block_record_v.get_length());
					writer_v.put_bytes(std::span<const std::byte>(reinterpret_cast<const std::byte*>(data_v.data()), data_v.size() * sizeof(value_type)));
				}
			}
		}

		if (writer_v.good() == false)
			return std::unexpected(kernel_error::serialize__io_error);

		return {};
	}

	template<typename var_set_t>
	rule_serialize::result read(rule_serialize::stream_reader& reader_v, var_set_t& var_set_v)
	{
		using manager_type = typename var_set_t::resource_type;
		using index_type = typename manager_type::index_type;
		using value_type = typename manager_type::value_type;
		using allocator_type = typename manager_type::allocator_type;
		std::uint64_t owner_count_v = 0;

		if (reader_v.get_u64(owner_count_v) == false)
			return std::unexpected(kernel_error::serialize__truncated);

		if (owner_count_v > rule_serialize::SERIALIZE_MAX_MANAGERS)
			return std::unexpected(kernel_error::serialize__limit_exceeded);

		for (std::uint64_t owner_index = 0; owner_index < owner_count_v; owner_index++)
		{
			rule_serialize_var_data_def::var_owner_record owner_record_v;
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

			rc_data::rc_res_inst_ref<typename var_set_t::value_type> owner_res_v = var_set_v.add(static_cast<index_type>(owner_record_v.get_ownership()), false);

			if (owner_res_v.has_value() == false)
				return std::unexpected(kernel_error::serialize__manager_restore_failed);

			for (std::uint64_t ref_index = 1; ref_index < owner_record_v.get_ref(); ref_index++)
				if (var_set_v.add(static_cast<index_type>(owner_record_v.get_ownership()), true).has_value() == false)
					return std::unexpected(kernel_error::serialize__manager_restore_failed);

			rc_data::rc_res_inst_ref<typename var_set_t::value_type> owner_now_res = var_set_v.get(static_cast<index_type>(owner_record_v.get_ownership()));

			if (owner_now_res.has_value() == false)
				return std::unexpected(kernel_error::serialize__manager_restore_failed);

			manager_type& var_mgr_v = owner_now_res.value().get().get_content();

			for (std::uint64_t element_index = 0; element_index < owner_record_v.get_element_count(); element_index++)
			{
				rule_serialize_var_data_def::var_record element_record_v;
				std::uint64_t index_v = 0;
				std::uint64_t type_v = 0;
				std::uint64_t ref_v = 0;
				std::uint64_t block_count_v = 0;

				if (!reader_v.get_u64(index_v) || !reader_v.get_u64(type_v) || !reader_v.get_u64(ref_v) || !reader_v.get_u64(block_count_v))
					return std::unexpected(kernel_error::serialize__truncated);

				element_record_v.set_index(index_v);
				element_record_v.set_type(type_v);
				element_record_v.set_ref(ref_v);
				element_record_v.set_block_count(block_count_v);

				if (element_record_v.get_block_count() > rule_serialize::SERIALIZE_MAX_BLOCKS)
					return std::unexpected(kernel_error::serialize__limit_exceeded);

				if (var_mgr_v.restore_var(static_cast<var_cont_data::var_index>(element_record_v.get_index()), static_cast<var_cont_data::var_type>(element_record_v.get_type()), static_cast<var_cont_data::var_ref>(element_record_v.get_ref())) == false)
					return std::unexpected(kernel_error::serialize__var_restore_failed);

				var_data::var_mgr_res_var_sgl<value_type, allocator_type> element_res_v = var_mgr_v.get(static_cast<var_cont_data::var_index>(element_record_v.get_index()));

				if (element_res_v.has_value() == false)
					return std::unexpected(kernel_error::serialize__var_restore_failed);

				vcont::var_content<value_type, allocator_type>& content_v = element_res_v.value().get().get_content();

				for (std::uint64_t block_index = 0; block_index < element_record_v.get_block_count(); block_index++)
				{
					rule_serialize_var_data_def::var_block_record block_record_v;
					std::uint64_t pos_v = 0;
					std::uint64_t length_v = 0;

					if (!reader_v.get_u64(pos_v) || !reader_v.get_u64(length_v))
						return std::unexpected(kernel_error::serialize__truncated);

					block_record_v.set_pos(pos_v);
					block_record_v.set_length(length_v);

					if (block_record_v.get_pos() > std::numeric_limits<std::size_t>::max() || block_record_v.get_length() > std::numeric_limits<std::size_t>::max())
						return std::unexpected(kernel_error::serialize__limit_exceeded);

					if (block_record_v.get_length() == 0)
					{
						if (content_v.restore_block_empty(static_cast<var_cont_data::var_pos>(block_record_v.get_pos())) == false)
							return std::unexpected(kernel_error::serialize__var_restore_failed);

						continue;
					}

					std::span<value_type> block_span_v = content_v.restore_block_create(static_cast<var_cont_data::var_pos>(block_record_v.get_pos()), static_cast<std::size_t>(block_record_v.get_length()));

					if (block_span_v.empty() == true)
						return std::unexpected(kernel_error::serialize__var_restore_failed);

					std::span<std::byte> block_bytes_v(reinterpret_cast<std::byte*>(block_span_v.data()), block_span_v.size() * sizeof(typename decltype(block_span_v)::element_type));

					if (reader_v.get_bytes(block_bytes_v) == false)
						return std::unexpected(kernel_error::serialize__truncated);
				}
			}
		}

		return {};
	}
}
