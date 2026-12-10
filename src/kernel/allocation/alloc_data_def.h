#pragma once
#include "../command/cmd_data_def.h"
#include "../error/error_code.h"
#include <expected>
#include <optional>
#include <variant>

namespace rule_alloc
{
	enum class operation
	{
		allocate,
		deallocate,
	};

	enum class stage
	{
		target,
		range,
		cursor,
		resource_acquire,
		record_acquire,
		record_release,
		resource_release,
	};

	using target = std::variant<cmd_data::var_target, cmd_data::cmd_target>;

	struct error
	{
	public:
		operation action;
		stage phase;
		target request;
		std::optional<kernel_error> cause;
	};

	using result = std::expected<void, error>;

	template<typename command_resource>
	struct command_cursor
	{
	public:
		typename command_resource::index_type owner;
		typename command_resource::resource_type::iterator& iterator;
	};
}
