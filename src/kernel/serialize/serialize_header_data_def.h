#pragma once
#include "serialize_data_def.h"

namespace rule_serialize_header_data_def
{
	struct serialize_header_info
	{
	private:
		std::uint64_t external_version = 0;
		std::uint64_t payload_size = 0;
		std::uint32_t crc = 0;
		rule_serialize::serialize_layout layout;

	public:
		serialize_header_info() = default;
		serialize_header_info(std::uint64_t external_version_v, std::uint64_t payload_size_v, std::uint32_t crc_v, const rule_serialize::serialize_layout& layout_v) :
		    external_version(external_version_v), payload_size(payload_size_v), crc(crc_v), layout(layout_v)
		{
		}

	public:
		template<typename self_this>
		decltype(auto) get_external_version(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.external_version);
		}
		template<typename self_this>
		decltype(auto) get_payload_size(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.payload_size);
		}
		template<typename self_this>
		decltype(auto) get_crc(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.crc);
		}
		template<typename self_this>
		decltype(auto) get_layout(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.layout);
		}

	public:
		void set_external_version(std::uint64_t external_version_v) noexcept
		{
			this->external_version = external_version_v;

			return;
		}
		void set_payload_size(std::uint64_t payload_size_v) noexcept
		{
			this->payload_size = payload_size_v;

			return;
		}
		void set_crc(std::uint32_t crc_v) noexcept
		{
			this->crc = crc_v;

			return;
		}
		void set_layout(const rule_serialize::serialize_layout& layout_v) noexcept
		{
			this->layout = layout_v;

			return;
		}
	};
}
