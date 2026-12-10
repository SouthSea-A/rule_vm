#pragma once
#include "../command/cmd_data_def.h"
#include "../error/error_code.h"
#include "../target_codec/target_codec.h"
#include <expected>
#include <optional>
#include <variant>
#include <functional>
#include <span>

namespace rule_parse
{
	struct operand_location
	{
	public:
		cmd_data::cmd_mgr_index owner;
		cmd_data::cmd_index command;
		cmd_data::cmd_op_index operand;
	};

	enum class error_code
	{
		invalid_mode,
		invalid_indirect_mode,
		resource_missing,
		record_missing,
		operand_out_of_range,
		content_unavailable,
		range_overflow,
		decode_failed,
		output_too_small,
		allocation_failed,
	};

	enum class phase
	{
		input,
		direct,
		pointer_slot,
		indirect,
		prepare,
		batch,
	};

	struct error
	{
	public:
		error_code code;
		phase at;
		std::optional<operand_location> source;
		std::optional<kernel_error> kernel;
		std::optional<rule_target_codec::error> codec;
	};

	template<typename type_t>
	using result = std::expected<type_t, error>;

	struct erase_target
	{
	public:
		std::variant<std::reference_wrapper<cmd_data::var_target>, std::reference_wrapper<cmd_data::cmd_target>> target;
	};

	using access_view = std::variant<std::span<std::byte>, std::span<cmd_data::cmd_type>, std::span<cmd_data::var_target>, std::span<cmd_data::cmd_target>, std::span<cmd_data::cmd_op_single>, erase_target>;
	using indirect_target = std::variant<cmd_data::var_target, cmd_data::cmd_target>;

	struct parsed_operand
	{
	public:
		std::reference_wrapper<cmd_data::cmd_op_single> source;
		access_view access;
		std::optional<std::span<std::byte>> pointer_slot;
		std::optional<indirect_target> indirect;
	};

	using output_slot = std::optional<parsed_operand>;

	namespace detail
	{
		inline error make_error(error_code code, phase at, std::optional<kernel_error> kernel = std::nullopt)
		{
			return {code, at, std::nullopt, kernel, std::nullopt};
		}
		inline error with_source(error failure, operand_location source)
		{
			failure.source = source;

			return failure;
		}
		inline error make_codec_error(rule_target_codec::error cause, phase at)
		{
			return {error_code::decode_failed, at, std::nullopt, std::nullopt, cause};
		}
		inline void clear_output(std::span<output_slot> output) noexcept
		{
			for (output_slot& slot : output)
				slot.reset();
		}

		class output_transaction
		{
		private:
			std::span<output_slot> output;
			bool committed = false;

		public:
			explicit output_transaction(std::span<output_slot> output_value) noexcept :
			    output(output_value)
			{
				clear_output(this->output);
			}
			output_transaction(const output_transaction&) = delete;
			~output_transaction() noexcept
			{
				if (this->committed == false)
					clear_output(this->output);
			}

		public:
			std::span<output_slot> commit(std::size_t count) noexcept
			{
				this->committed = true;

				return this->output.first(count);
			}

		public:
			output_transaction& operator=(const output_transaction&) = delete;
		};
	}
}
