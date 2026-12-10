#pragma once
#include "../serialize_namespace.h"
#include <cstddef>
#include <cstdint>
#include <expected>
#include "../error/error_code.h"

namespace rule_serialize
{

	constexpr std::size_t SERIALIZE_EXTERNAL_VERSION_SIZE = 8;
	constexpr std::size_t SERIALIZE_HEADER_SIZE = 48;
	constexpr std::uint32_t SERIALIZE_FORMAT_FLAG = 0x52564D32u;

	constexpr std::size_t SERIALIZE_MAX_MANAGERS = 1u << 20;
	constexpr std::size_t SERIALIZE_MAX_ELEMENTS = 1u << 24;
	constexpr std::size_t SERIALIZE_MAX_BLOCKS = 1u << 24;
	constexpr std::size_t SERIALIZE_MAX_OPS = 1u << 24;
	constexpr std::size_t SERIALIZE_MAX_FILE_SIZE = 1ull << 34;

	constexpr std::size_t SERIALIZE_MAX_TARGET_BYTES = 64;

	using result = std::expected<void, kernel_error>;

	struct serialize_layout
	{
	public:
		std::uint32_t operand = 0;
		std::uint32_t imm_target = 0;
		std::uint32_t var_target = 0;
		std::uint32_t cmd_target = 0;
		std::uint32_t var_base = 0;

	public:
		template<typename self_this>
		decltype(auto) get_operand(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.operand);
		}
		template<typename self_this>
		decltype(auto) get_imm_target(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.imm_target);
		}
		template<typename self_this>
		decltype(auto) get_var_target(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.var_target);
		}
		template<typename self_this>
		decltype(auto) get_cmd_target(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.cmd_target);
		}
		template<typename self_this>
		decltype(auto) get_var_base(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.var_base);
		}

	public:
		void set_operand(std::uint32_t operand_v) noexcept
		{
			this->operand = operand_v;

			return;
		}
		void set_imm_target(std::uint32_t imm_target_v) noexcept
		{
			this->imm_target = imm_target_v;

			return;
		}
		void set_var_target(std::uint32_t var_target_v) noexcept
		{
			this->var_target = var_target_v;

			return;
		}
		void set_cmd_target(std::uint32_t cmd_target_v) noexcept
		{
			this->cmd_target = cmd_target_v;

			return;
		}
		void set_var_base(std::uint32_t var_base_v) noexcept
		{
			this->var_base = var_base_v;

			return;
		}

	public:
		friend bool operator==(const serialize_layout& left_v, const serialize_layout& right_v) noexcept
		{
			return left_v.operand == right_v.operand && left_v.imm_target == right_v.imm_target && left_v.var_target == right_v.var_target && left_v.cmd_target == right_v.cmd_target && left_v.var_base == right_v.var_base;
		}
		friend bool operator!=(const serialize_layout& left_v, const serialize_layout& right_v) noexcept
		{
			return (left_v == right_v) == false;
		}
	};
}
