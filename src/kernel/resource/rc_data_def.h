#pragma once
#include <cstdint>
#include <cstddef>
#include <memory>
#include <utility>
#include <type_traits>
#include <functional>
#include <deque>
#include <expected>
#include "../manager/manager.h"
#include "../variable/var.h"
#include "../command/cmd.h"
#include "../resource_namespace.h"

namespace rule_rc_data_def
{
	using rc_data_type_base_8 = std::uint8_t;
	using rc_data_type_base_16 = std::uint16_t;
	using rc_data_type_base_32 = std::uint32_t;
	using rc_data_type_base_64 = std::uint64_t;

	using rc_index = rc_data_type_base_64;
	using rc_ref = rc_data_type_base_64;

	constexpr rc_index INVALID_RC_INDEX = std::numeric_limits<rc_index>::max();
	constexpr rc_ref INVALID_RC_REF = std::numeric_limits<rc_index>::max();

	template<typename type_t>
	struct rc_sgl
	{
	public:
		using value_type = type_t;
		using instance_type = value_type;
		using index_type = typename value_type::index_this_type;

	public:
		index_type index;
		rc_ref ref;
		type_t content;

	public:
		rc_sgl() :
		    index(INVALID_RC_INDEX), ref(0), content()
		{
		}
		rc_sgl(index_type index_v, rc_ref ref_v, const type_t& content_v) :
		    index(index_v), ref(ref_v), content(copy_content(content_v))
		{
		}

	private:
		static type_t copy_content(const type_t& content_src)
		{
			try
			{
				return type_t(content_src);
			}
			catch (const kernel_error_throw&)
			{
				throw;
			}
			catch (...)
			{
				throw kernel_error_throw(kernel_error::resource__rc_sgl__rc_sgl__copy_unexpected, "kernel | resource | rc_sgl | rc_sgl | 资源内容拷贝失败，错误不可恢复");
			}
		}

	public:
		template<typename self_this>
		decltype(auto) get_index(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.index);
		}
		template<typename self_this>
		decltype(auto) get_ref(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.ref);
		}
		template<typename self_this>
		decltype(auto) get_content(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.content);
		}

	public:
		void set_index(index_type index_v)
		{
			this->index = index_v;

			return;
		}
		void set_ref(rc_ref ref_v)
		{
			this->ref = ref_v;

			return;
		}
		void set_content(const type_t& content_v)
		{
			try
			{
				this->content = content_v;
			}
			catch (const kernel_error_throw&)
			{
				throw;
			}
			catch (...)
			{
				throw kernel_error_throw(kernel_error::resource__rc_sgl__set_content__copy_unexpected, "kernel | resource | rc_sgl | set_content | 资源内容拷贝失败，错误不可恢复");
			}

			return;
		}
	};

	using rc_res = std::expected<void, kernel_error>;
	template<typename type_t>
	using rc_res_index = std::expected<type_t, kernel_error>;
	template<typename type_t>
	using rc_res_inst = std::expected<type_t, kernel_error>;
	template<typename type_t>
	using rc_res_inst_ref = std::expected<std::reference_wrapper<type_t>, kernel_error>;
	template<typename type_t>
	using rc_res_inst_ref_const = std::expected<std::reference_wrapper<const type_t>, kernel_error>;
	template<typename type_t, typename allocator>
	using rc_res_inst_it = std::expected<typename mgr_ns::container_plus<type_t, allocator>::iterator, kernel_error>;
	template<typename type_t, typename allocator>
	using rc_res_inst_it_const = std::expected<typename mgr_ns::container_plus<type_t, allocator>::const_iterator, kernel_error>;
}
