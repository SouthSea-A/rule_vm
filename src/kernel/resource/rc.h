#pragma once
#include <cstdint>
#include <utility>
#include <type_traits>
#include <limits>
#include <functional>
#include <deque>
#include <expected>
#include "../manager/manager.h"
#include "rc_data_def.h"

namespace rule_rc
{
	template<typename type_t>
	class resource
	{
	public:
		using allocator_type = typename type_t::allocator_type;
		using unexpected_error_type = kernel_error;
		using value_type = rc_data::rc_sgl<type_t>;
		using resource_type = type_t;
		using index_type = typename resource_type::index_this_type;
		using index_this_type = rc_data::rc_index;
		using size_type = std::size_t;

	private:
		using allocator_rc_traits = typename std::allocator_traits<allocator_type>;
		using allocator_rc_set = allocator_rc_traits::template rebind_alloc<value_type>;

	public:
		using iterator = typename mgr_ns::container_plus<value_type, allocator_rc_set>::iterator;
		using const_iterator = typename mgr_ns::container_plus<value_type, allocator_rc_set>::const_iterator;
		using reverse_iterator = typename mgr_ns::container_plus<value_type, allocator_rc_set>::reverse_iterator;
		using const_reverse_iterator = typename mgr_ns::container_plus<value_type, allocator_rc_set>::const_reverse_iterator;

	private:
		allocator_type alloc_;
		mgr_ns::container_plus<value_type, allocator_rc_set> set;

	public:
		resource() = default;
		explicit resource(const allocator_type& allocator_val) :
		    alloc_(allocator_val), set(allocator_rc_set(allocator_val))
		{
		}
		resource(const resource& other_val) :
		    alloc_(allocator_rc_traits::select_on_container_copy_construction(other_val.alloc_)), set(other_val.set)
		{
		}
		resource(resource&& other_val) :
		    alloc_(std::move(other_val.alloc_)), set(std::move(other_val.set))
		{
		}

	private:
		rc_data::rc_res_inst_it<value_type, allocator_rc_set> get_instance_by_rc_index(index_type index, bool is_save_lower)
		{
			if (index == rc_data::INVALID_RC_INDEX)
				return std::unexpected(kernel_error::resource__resource__get_instance_by_rc_index__index_invalid);

			iterator it_res = std::lower_bound(this->set.begin(), this->set.end(), index,
			    [](const value_type& left, index_type right) -> bool
			{
				return std::less<>{}(left.get_index(), right);
			});

			if (it_res == this->set.end())
				return std::unexpected(kernel_error::resource__resource__get_instance_by_rc_index__index_invalid);

			if (is_save_lower == false && it_res->get_index() != index)
				return std::unexpected(kernel_error::resource__resource__get_instance_by_rc_index__index_invalid);

			return it_res;
		}
		rc_data::rc_res_inst_it_const<value_type, allocator_rc_set> get_instance_const_by_rc_index(index_type index, bool is_save_lower) const
		{
			if (index == rc_data::INVALID_RC_INDEX)
				return std::unexpected(kernel_error::resource__resource__get_instance_const_by_rc_index__index_invalid);

			const_iterator it_res = std::lower_bound(this->set.begin(), this->set.end(), index,
			    [](const value_type& left, index_type right) -> bool
			{
				return std::less<>{}(left.get_index(), right);
			});

			if (it_res == this->set.end())
				return std::unexpected(kernel_error::resource__resource__get_instance_const_by_rc_index__index_invalid);

			if (is_save_lower == false && it_res->get_index() != index)
				return std::unexpected(kernel_error::resource__resource__get_instance_const_by_rc_index__index_invalid);

			return it_res;
		}
		rc_data::rc_res_inst_ref<value_type> add_impl(index_type index_new, bool is_increase_ref, bool& is_created)
		{
			is_created = false;

			if (index_new == type_t::index_this_invalid_value)
				return std::unexpected(kernel_error::resource__resource__add__index_invalid);

			rc_data::rc_res_inst_it<value_type, allocator_rc_set> where = this->get_instance_by_rc_index(index_new, true);

			if (where.has_value() == false)
			{
				mgr_data::manager_result_src_ref<value_type> result = this->set.emplace_back(index_new, 1, type_t(this->alloc_));

				if (result.has_value() == true)
					is_created = true;

				return result;
			}

			iterator& it_ref = where.value();

			if (it_ref->get_index() == index_new)
			{
				if (is_increase_ref == true && it_ref->get_ref() == std::numeric_limits<rc_data::rc_ref>::max())
					return std::unexpected(kernel_error::resource__resource__add__ref_overflow);

				if (is_increase_ref == true)
					++it_ref->get_ref();

				return *it_ref;
			}

			std::expected<iterator, kernel_error> result = this->set.insert(it_ref, index_new, 1, type_t(this->alloc_));

			if (result.has_value() == false)
				return std::unexpected(result.error());

			is_created = true;
			return *result.value();
		}

	public:
		rc_data::rc_res_inst_ref<value_type> get(index_type index)
		{
			rc_data::rc_res_inst_it<value_type, allocator_rc_set> found = this->get_instance_by_rc_index(index, false);

			if (found.has_value() == false)
				return std::unexpected(found.error());

			return *found.value();
		}
		rc_data::rc_res_inst_ref_const<value_type> get(index_type index) const
		{
			rc_data::rc_res_inst_it_const<value_type, allocator_rc_set> found = this->get_instance_const_by_rc_index(index, false);

			if (found.has_value() == false)
				return std::unexpected(found.error());

			return *found.value();
		}
		size_type size() const noexcept
		{
			return static_cast<size_type>(this->set.size());
		}
		bool empty() const noexcept
		{
			return this->set.empty() == true;
		}

	public:
		iterator begin() noexcept
		{
			return this->set.begin();
		}
		const_iterator begin() const noexcept
		{
			return this->set.begin();
		}
		iterator end() noexcept
		{
			return this->set.end();
		}
		const_iterator end() const noexcept
		{
			return this->set.end();
		}
		reverse_iterator rbegin() noexcept
		{
			return this->set.rbegin();
		}
		reverse_iterator rend() noexcept
		{
			return this->set.rend();
		}
		const_iterator cbegin() const noexcept
		{
			return this->set.cbegin();
		}
		const_iterator cend() const noexcept
		{
			return this->set.cend();
		}
		const_reverse_iterator crbegin() const noexcept
		{
			return this->set.crbegin();
		}
		const_reverse_iterator crend() const noexcept
		{
			return this->set.crend();
		}
		[[nodiscard]] bool is_valid(const iterator& it) const noexcept
		{
			return this->set.is_valid(it);
		}
		[[nodiscard]] bool is_valid(const const_iterator& it) const noexcept
		{
			return this->set.is_valid(it);
		}
		[[nodiscard]] bool is_valid(const reverse_iterator& it) const noexcept
		{
			return this->set.is_valid(it);
		}
		[[nodiscard]] bool is_valid(const const_reverse_iterator& it) const noexcept
		{
			return this->set.is_valid(it);
		}

	public:
		rc_data::rc_res_inst_ref<value_type> add(index_type index_new, bool is_increase_ref = true)
		{
			bool is_created_ignore = false;

			return this->add_impl(index_new, is_increase_ref, is_created_ignore);
		}
		rc_data::rc_res_inst_ref<value_type> add(index_type index_new, bool is_increase_ref, bool& is_created)
		{
			return this->add_impl(index_new, is_increase_ref, is_created);
		}
		rc_data::rc_res destroy(index_type index)
		{
			rc_data::rc_res_inst_it<value_type, allocator_rc_set> found = this->get_instance_by_rc_index(index, false);

			if (found.has_value() == false)
				return std::unexpected(found.error());

			iterator& it_ref = found.value();

			if (it_ref->get_ref() == 0)
				return std::unexpected(kernel_error::resource__resource__destroy__ref_invalid);

			if (--it_ref->get_ref() == 0)
			{
				mgr_data::manager_result result = this->set.erase(found.value());

				if (result.has_value() == false)
					throw kernel_error_throw(result.error(), "kernel | resource | resource | destroy | 引用已归零，删除资源失败，错误不可恢复");
			}

			return {};
		}
		template<typename iterator_type>
		rc_data::rc_res destroy_it(iterator_type&& it)
		{
			if (it == this->end())
				return std::unexpected(kernel_error::resource__resource__destroy_it__iterator_invalid);

			if (it->get_ref() == 0)
				return std::unexpected(kernel_error::resource__resource__destroy__ref_invalid);

			if (--it->get_ref() == 0)
			{
				mgr_data::manager_result result = this->set.erase(it);

				if (result.has_value() == false)
					throw kernel_error_throw(result.error(), "kernel | resource | resource | destroy_it | 引用已归零，删除资源失败，错误不可恢复");
			}

			return {};
		}
		void clear() noexcept
		{
			this->set.clear();

			return;
		}

	public:
		template<typename cursor_type>
		rc_data::rc_res_inst_ref<value_type> sync_add(index_type index_new, bool is_increase_ref, index_type cursor_owner, cursor_type& it_cursor)
		{
			bool is_created_ignore = false;

			return this->sync_add(index_new, is_increase_ref, cursor_owner, it_cursor, is_created_ignore);
		}
		template<typename cursor_type>
		rc_data::rc_res_inst_ref<value_type> sync_add(index_type index_new, bool is_increase_ref, index_type cursor_owner, cursor_type& it_cursor, bool& is_created)
		{
			rc_data::rc_res_inst_ref<value_type> add_result = this->add_impl(index_new, is_increase_ref, is_created);
			rc_data::rc_res_inst_ref<value_type> owner_result = this->get(cursor_owner);

			if (owner_result.has_value() == true)
				owner_result.value().get().get_content().rebind(it_cursor);

			return add_result;
		}
		template<typename cursor_type>
		rc_data::rc_res sync_destroy(index_type index, index_type cursor_owner, cursor_type& it_cursor)
		{
			rc_data::rc_res destroy_result = this->destroy(index);
			rc_data::rc_res_inst_ref<value_type> owner_result = this->get(cursor_owner);

			if (owner_result.has_value() == true)
				owner_result.value().get().get_content().rebind(it_cursor);
			else
				it_cursor.invalidate();

			return destroy_result;
		}

	public:
		rc_data::rc_res shrink_to_fit()
		{
			return this->set.shrink_to_fit();
		}
		void swap(resource& other_val) noexcept
		{
			if (this == &other_val)
				return;

			std::swap(this->alloc_, other_val.alloc_);
			this->set.swap(other_val.set);

			return;
		}

	public:
		resource& operator=(const resource& other_val)
		{
			if (this == &other_val)
				return *this;

			if constexpr (allocator_rc_traits::propagate_on_container_copy_assignment::value == true)
				this->alloc_ = other_val.alloc_;

			this->set = other_val.set;

			return *this;
		}
		resource& operator=(resource&& other_val)
		{
			if (this == &other_val)
				return *this;

			if constexpr (allocator_rc_traits::propagate_on_container_move_assignment::value == true)
				this->alloc_ = std::move(other_val.alloc_);

			this->set = std::move(other_val.set);

			return *this;
		}
	};

	template<typename type_t, typename rc_variable_allocator = std::allocator<type_t>>
	using rc_variable = resource<var_mgr_ns::variable_manager<type_t, rc_variable_allocator>>;

	template<typename rc_command_allocator = std::allocator<cmd_data::cmd_op_single>>
	using rc_command = resource<cmd_mgr_ns::command_manager<rc_command_allocator>>;
}
