#pragma once
#include "../serialize_namespace.h"
#include <cstdint>
#include <utility>

namespace rule_serialize_cmd_data_def
{

	struct cmd_owner_record
	{
	private:
		std::uint64_t ownership = 0;
		std::uint64_t ref = 0;
		std::uint64_t element_count = 0;

	public:
		cmd_owner_record() = default;
		cmd_owner_record(std::uint64_t ownership_v, std::uint64_t ref_v, std::uint64_t element_count_v) :
		    ownership(ownership_v), ref(ref_v), element_count(element_count_v)
		{
		}

	public:
		template<typename self_this>
		decltype(auto) get_ownership(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.ownership);
		}
		template<typename self_this>
		decltype(auto) get_ref(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.ref);
		}
		template<typename self_this>
		decltype(auto) get_element_count(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.element_count);
		}

	public:
		void set_ownership(std::uint64_t ownership_v) noexcept
		{
			this->ownership = ownership_v;

			return;
		}
		void set_ref(std::uint64_t ref_v) noexcept
		{
			this->ref = ref_v;

			return;
		}
		void set_element_count(std::uint64_t element_count_v) noexcept
		{
			this->element_count = element_count_v;

			return;
		}
	};

	struct cmd_record
	{
	private:
		std::uint64_t index = 0;
		std::uint64_t type = 0;
		std::uint64_t ref = 0;
		std::uint64_t op_count = 0;

	public:
		cmd_record() = default;
		cmd_record(std::uint64_t index_v, std::uint64_t type_v, std::uint64_t ref_v, std::uint64_t op_count_v) :
		    index(index_v), type(type_v), ref(ref_v), op_count(op_count_v)
		{
		}

	public:
		template<typename self_this>
		decltype(auto) get_index(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.index);
		}
		template<typename self_this>
		decltype(auto) get_type(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.type);
		}
		template<typename self_this>
		decltype(auto) get_ref(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.ref);
		}
		template<typename self_this>
		decltype(auto) get_op_count(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.op_count);
		}

	public:
		void set_index(std::uint64_t index_v) noexcept
		{
			this->index = index_v;

			return;
		}
		void set_type(std::uint64_t type_v) noexcept
		{
			this->type = type_v;

			return;
		}
		void set_ref(std::uint64_t ref_v) noexcept
		{
			this->ref = ref_v;

			return;
		}
		void set_op_count(std::uint64_t op_count_v) noexcept
		{
			this->op_count = op_count_v;

			return;
		}
	};
}
