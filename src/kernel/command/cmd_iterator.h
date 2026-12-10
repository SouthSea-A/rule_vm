#pragma once
#include <iterator>
#include <utility>
#include "cmd_view.h"

namespace rule_cmd
{
	template<typename base_iterator>
	class cmd_mgr_iterator
	{
	public:
		struct arrow_proxy;
		using iterator_category = std::random_access_iterator_tag;
		using iterator_concept = std::random_access_iterator_tag;
		using value_type = cmd_data::cmd_single;
		using difference_type = typename std::iterator_traits<base_iterator>::difference_type;
		using reference = value_type;
		using content_span_type = std::span<cmd_data::cmd_op_single>;
		using pointer = arrow_proxy;

	public:
		struct arrow_proxy
		{
		public:
			value_type view;

		public:
			value_type* operator->() noexcept
			{
				return &this->view;
			}
			const value_type* operator->() const noexcept
			{
				return &this->view;
			}
		};

	private:
		static_assert(std::is_const_v<std::remove_reference_t<decltype(*std::declval<base_iterator&>())>> == false, "命令迭代器使用可修改的底层记录");

	private:
		base_iterator it;

	public:
		cmd_mgr_iterator() = default;
		explicit cmd_mgr_iterator(const base_iterator& value) noexcept :
		    it(value)
		{
		}

	public:
		template<typename self_this>
		decltype(auto) get_base_iterator(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.it);
		}
		bool is_valid() const noexcept
		{
			return this->it.is_valid();
		}
		void invalidate() noexcept
		{
			this->it.invalidate();

			return;
		}

	public:
		cmd_mgr_iterator& operator++()
		{
			++this->it;

			return *this;
		}
		cmd_mgr_iterator operator++(int)
		{
			cmd_mgr_iterator previous(*this);

			++(*this);

			return previous;
		}
		cmd_mgr_iterator& operator--()
		{
			--this->it;

			return *this;
		}
		cmd_mgr_iterator operator--(int)
		{
			cmd_mgr_iterator previous(*this);

			--(*this);

			return previous;
		}
		cmd_mgr_iterator& operator+=(difference_type offset)
		{
			this->it += offset;

			return *this;
		}
		cmd_mgr_iterator& operator-=(difference_type offset)
		{
			this->it -= offset;

			return *this;
		}
		cmd_mgr_iterator operator+(difference_type offset) const
		{
			cmd_mgr_iterator result(*this);

			result += offset;

			return result;
		}
		cmd_mgr_iterator operator-(difference_type offset) const
		{
			cmd_mgr_iterator result(*this);

			result -= offset;

			return result;
		}
		difference_type operator-(const cmd_mgr_iterator& other) const
		{
			return this->it - other.it;
		}
		bool operator==(const cmd_mgr_iterator& other) const noexcept
		{
			return this->it == other.it;
		}
		bool operator!=(const cmd_mgr_iterator& other) const noexcept
		{
			return (*this == other) == false;
		}
		bool operator<(const cmd_mgr_iterator& other) const
		{
			return this->it < other.it;
		}
		bool operator>(const cmd_mgr_iterator& other) const
		{
			return other < *this;
		}
		bool operator<=(const cmd_mgr_iterator& other) const
		{
			return (other < *this) == false;
		}
		bool operator>=(const cmd_mgr_iterator& other) const
		{
			return (*this < other) == false;
		}
		reference operator*() const
		{
			cmd_data::cmd_mgr_res_cmd<value_type> result = detail::make_cmd_view(*this->it);

			if (result.has_value() == false)
				throw kernel_error_throw(result.error(), "kernel | command | cmd_mgr_iterator | operator* | 指令内容获取失败");

			return result.value();
		}
		reference operator[](difference_type offset) const
		{
			return *(*this + offset);
		}
		pointer operator->() const
		{
			return pointer{**this};
		}
	};

	template<typename base_iterator>
	cmd_mgr_iterator<base_iterator> operator+(typename cmd_mgr_iterator<base_iterator>::difference_type offset, const cmd_mgr_iterator<base_iterator>& position)
	{
		return position + offset;
	}
}
