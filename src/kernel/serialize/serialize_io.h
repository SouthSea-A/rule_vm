#pragma once
#include "serialize_data_def.h"
#include <cstdint>
#include <cstring>
#include <istream>
#include <ostream>
#include <span>

namespace rule_serialize
{
	inline std::uint32_t crc32_update(std::uint32_t crc_v, std::uint8_t byte_v) noexcept
	{
		crc_v ^= static_cast<std::uint32_t>(byte_v);

		for (unsigned bit = 0; bit < 8; ++bit)
			crc_v = (crc_v >> 1) ^ (0xEDB88320u & (0u - (crc_v & 1u)));

		return crc_v;
	}
	inline std::uint32_t crc32_finish(std::uint32_t crc_v) noexcept
	{
		return ~crc_v;
	}

	inline void write_u32_raw(std::ostream& out_v, std::uint32_t value_v)
	{
		char bytes_v[4] =
		    {
		        static_cast<char>((value_v >> 24) & 0xff),
		        static_cast<char>((value_v >> 16) & 0xff),
		        static_cast<char>((value_v >> 8) & 0xff),
		        static_cast<char>(value_v & 0xff),
		};

		out_v.write(bytes_v, 4);

		return;
	}
	inline void write_u64_raw(std::ostream& out_v, std::uint64_t value_v)
	{
		char bytes_v[8] = {};

		for (std::size_t byte_index = 0; byte_index < 8; byte_index++)
			bytes_v[byte_index] = static_cast<char>((value_v >> ((7 - byte_index) * 8)) & 0xff);

		out_v.write(bytes_v, 8);

		return;
	}
	inline bool read_u32_raw(std::istream& in_v, std::uint32_t& value_save)
	{
		unsigned char bytes_v[4] = {};

		if (!in_v.read(reinterpret_cast<char*>(bytes_v), 4))
			return false;

		value_save = (static_cast<std::uint32_t>(bytes_v[0]) << 24) | (static_cast<std::uint32_t>(bytes_v[1]) << 16) | (static_cast<std::uint32_t>(bytes_v[2]) << 8) | static_cast<std::uint32_t>(bytes_v[3]);

		return true;
	}
	inline bool read_u64_raw(std::istream& in_v, std::uint64_t& value_save)
	{
		unsigned char bytes_v[8] = {};

		if (!in_v.read(reinterpret_cast<char*>(bytes_v), 8))
			return false;

		value_save = 0;

		for (std::size_t byte_index = 0; byte_index < 8; byte_index++)
			value_save = (value_save << 8) | static_cast<std::uint64_t>(bytes_v[byte_index]);

		return true;
	}

	class stream_writer
	{
	private:
		std::ostream& out;
		std::uint32_t crc = 0xFFFFFFFFu;
		std::uint64_t count = 0;

	public:
		explicit stream_writer(std::ostream& out_v) noexcept :
		    out(out_v)
		{
		}

	public:
		std::uint64_t get_count() const noexcept
		{
			return this->count;
		}
		std::uint32_t get_crc() const noexcept
		{
			return crc32_finish(this->crc);
		}
		bool good() const noexcept
		{
			return this->out.good();
		}

	public:
		void put_u8(std::uint8_t value_v)
		{
			const char byte_v = static_cast<char>(value_v);

			this->crc = crc32_update(this->crc, value_v);
			this->count++;
			this->out.write(&byte_v, 1);

			return;
		}
		void put_u32(std::uint32_t value_v)
		{
			for (std::size_t byte_index = 0; byte_index < 4; byte_index++)
				this->put_u8(static_cast<std::uint8_t>(value_v >> ((3 - byte_index) * 8)));

			return;
		}
		void put_u64(std::uint64_t value_v)
		{
			for (std::size_t byte_index = 0; byte_index < 8; byte_index++)
				this->put_u8(static_cast<std::uint8_t>(value_v >> ((7 - byte_index) * 8)));

			return;
		}
		void put_bytes(std::span<const std::byte> bytes_v)
		{
			for (const std::byte byte_v : bytes_v)
				this->put_u8(static_cast<std::uint8_t>(byte_v));

			return;
		}
	};

	class stream_reader
	{
	private:
		std::istream& in;
		std::uint32_t crc = 0xFFFFFFFFu;
		std::uint64_t count = 0;

	public:
		explicit stream_reader(std::istream& in_v) noexcept :
		    in(in_v)
		{
		}

	public:
		std::uint64_t get_count() const noexcept
		{
			return this->count;
		}
		std::uint32_t get_crc() const noexcept
		{
			return crc32_finish(this->crc);
		}
		bool good() const noexcept
		{
			return this->in.good();
		}

	public:
		bool get_u8(std::uint8_t& value_save)
		{
			char byte_v = 0;

			if (!this->in.read(&byte_v, 1))
				return false;

			value_save = static_cast<std::uint8_t>(byte_v);
			this->crc = crc32_update(this->crc, value_save);
			this->count++;

			return true;
		}
		bool get_u32(std::uint32_t& value_save)
		{
			value_save = 0;

			for (std::size_t byte_index = 0; byte_index < 4; byte_index++)
			{
				std::uint8_t byte_v = 0;

				if (this->get_u8(byte_v) == false)
					return false;

				value_save = (value_save << 8) | static_cast<std::uint32_t>(byte_v);
			}

			return true;
		}
		bool get_u64(std::uint64_t& value_save)
		{
			value_save = 0;

			for (std::size_t byte_index = 0; byte_index < 8; byte_index++)
			{
				std::uint8_t byte_v = 0;

				if (this->get_u8(byte_v) == false)
					return false;

				value_save = (value_save << 8) | static_cast<std::uint64_t>(byte_v);
			}

			return true;
		}
		bool get_bytes(std::span<std::byte> bytes_save)
		{
			for (std::byte& byte_v : bytes_save)
			{
				std::uint8_t value_v = 0;

				if (this->get_u8(value_v) == false)
					return false;

				byte_v = static_cast<std::byte>(value_v);
			}

			return true;
		}
	};
}
