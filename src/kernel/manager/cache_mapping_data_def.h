#pragma once
#include <expected>
#include "../error/error_code.h"

namespace rule_cache_mapping_data_def
{
	using cache_mapping_result = std::expected<void, kernel_error>;
	template<typename type_t>
	using cache_mapping_result_pos = std::expected<type_t, kernel_error>;
}
