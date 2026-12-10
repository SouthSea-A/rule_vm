#pragma once
#include "../variable_namespace.h"
#include <cstdint>
#include <utility>
#include <type_traits>
#include <limits>
#include <span>
#include <vector>
#include <expected>
#include <functional>
#include <algorithm>
#include "../error/error_code.h"
#include "../manager/manager.h"
#include "var_data_def.h"
#include "var_cont.h"

namespace rule_var
{
	template<typename type_t, typename var_mgr_alloc = std::allocator<type_t>>
	class variable_manager
	{
	private:
		using var_mgr_alloc_traits = typename std::allocator_traits<var_mgr_alloc>;
		using var_set_allocator = var_mgr_alloc_traits::template rebind_alloc<var_data::var_sgl<type_t, var_mgr_alloc>>;

	public:
		using allocator_type = var_mgr_alloc;
		using value_type = type_t;
		using size_type = std::size_t;
		using index_type = var_cont_data::var_index;
		using index_this_type = var_cont_data::var_mgr_index;
		using iterator = typename mgr_ns::container_plus<var_data::var_sgl<value_type, var_mgr_alloc>, var_set_allocator>::iterator;
		using const_iterator = typename mgr_ns::container_plus<var_data::var_sgl<value_type, var_mgr_alloc>, var_set_allocator>::const_iterator;
		using reverse_iterator = typename mgr_ns::container_plus<var_data::var_sgl<value_type, var_mgr_alloc>, var_set_allocator>::reverse_iterator;
		using const_reverse_iterator = typename mgr_ns::container_plus<var_data::var_sgl<value_type, var_mgr_alloc>, var_set_allocator>::const_reverse_iterator;

	public:
		static constexpr index_this_type index_this_invalid_value = var_cont_data::INVALID_VAR_MGR_INDEX;

	private:
		allocator_type allocator_;
		mgr_ns::container_plus<var_data::var_sgl<value_type, var_mgr_alloc>, var_set_allocator> set;
		var_cont_data::var_ref ref_total = 0;

	public:
		variable_manager() :
		    allocator_(), set(), ref_total(0)
		{
		}
		explicit variable_manager(const var_mgr_alloc& alloc_val) :
		    allocator_(alloc_val), set(var_set_allocator(alloc_val)), ref_total(0)
		{
		}
		variable_manager(const variable_manager& other_val) :
		    allocator_(var_mgr_alloc_traits::select_on_container_copy_construction(other_val.allocator_)),
		    set(var_set_allocator(allocator_)),
		    ref_total(0)
		{
			try
			{
				this->set = other_val.set;
				this->ref_total = other_val.ref_total;
			}
			catch (const kernel_error_throw&)
			{
				throw;
			}
			catch (...)
			{
				throw kernel_error_throw(kernel_error::variable__variable_manager__copy_construct__copy_unexpected, "kernel | variable | variable_manager | copy_construct | 拷贝构造失败，错误不可恢复");
			}
		}
		variable_manager(variable_manager&& other_val) noexcept :
		    allocator_(std::move(other_val.allocator_)), set(std::move(other_val.set)), ref_total(std::exchange(other_val.ref_total, 0))
		{
		}

	private:
		iterator lower_bound_index(index_type index)
		{
			return std::lower_bound(this->set.begin(), this->set.end(), index,
			    [](const var_data::var_sgl<value_type, allocator_type>& item, index_type target)
			{
				return item.get_index() < target;
			});
		}
		const_iterator lower_bound_index(index_type index) const
		{
			return std::lower_bound(this->set.begin(), this->set.end(), index,
			    [](const var_data::var_sgl<value_type, allocator_type>& item, index_type target)
			{
				return item.get_index() < target;
			});
		}
		var_data::var_mgr_res_var_sgl_it<iterator> test_validity_var_index_it(index_type index, bool lower)
		{
			if (index == var_cont_data::INVALID_VAR_INDEX)
				return std::unexpected(kernel_error::variable__variable_manager__test_validity_var_index_it__index_invalid);

			iterator found = this->lower_bound_index(index);

			if (found == this->set.end() || (lower == false && found->get_index() != index))
				return std::unexpected(kernel_error::variable__variable_manager__test_validity_var_index_it__index_invalid);

			return found;
		}
		var_data::var_mgr_res_var_sgl_it<const_iterator> test_validity_var_index_it_const(index_type index, bool lower) const
		{
			if (index == var_cont_data::INVALID_VAR_INDEX)
				return std::unexpected(kernel_error::variable__variable_manager__test_validity_var_index_it_const__index_invalid);

			const_iterator found = this->lower_bound_index(index);

			if (found == this->set.end() || (lower == false && found->get_index() != index))
				return std::unexpected(kernel_error::variable__variable_manager__test_validity_var_index_it_const__index_invalid);

			return found;
		}
		var_data::var_mgr_res_var_sgl<value_type, var_mgr_alloc> get_var_sgl(index_type index)
		{
			var_data::var_mgr_res_var_sgl_it<iterator> found = this->test_validity_var_index_it(index, false);

			if (found.has_value() == false)
				return std::unexpected(found.error());

			return *found.value();
		}
		var_data::var_mgr_res_var_sgl_const<value_type, var_mgr_alloc> get_var_sgl_const(index_type index) const
		{
			var_data::var_mgr_res_var_sgl_it<const_iterator> found = this->test_validity_var_index_it_const(index, false);

			if (found.has_value() == false)
				return std::unexpected(found.error());

			return *found.value();
		}
		template<typename input_type>
		var_data::var_mgr_res prepare_content(vcont::var_content<value_type, allocator_type>& content, var_cont_data::var_pos pos, const input_type& input, bool dense)
		{
			if constexpr (std::is_integral_v<input_type>)
			{
				if constexpr (std::is_signed_v<input_type>)
				{
					if (input < 0)
						return std::unexpected(kernel_error::variable__variable_manager__add_set__range_out_of_range);
				}

				if (pos > std::numeric_limits<size_type>::max() - static_cast<size_type>(input))
					return std::unexpected(kernel_error::variable__variable_manager__add_set__range_out_of_range);

				var_cont_data::var_cont_res_span<value_type> result = dense ? content.ensure(0, pos + input) : content.ensure(pos, input);

				if (result.has_value() == false)
					return std::unexpected(result.error());

				return {};
			}
			else
			{
				std::span<const value_type> source(input);

				if (pos > std::numeric_limits<size_type>::max() - source.size())
					return std::unexpected(kernel_error::variable__variable_manager__add_set__range_out_of_range);

				return content.write(pos, source, dense);
			}
		}
		template<typename input_type, typename cursor_type>
		var_data::var_mgr_res add_set_impl(index_type index, var_cont_data::var_type type, var_cont_data::var_pos pos, const input_type& input, bool increase, bool dense, bool& inserted, cursor_type* cursor)
		{
			inserted = false;

			if (index == var_cont_data::INVALID_VAR_INDEX)
				return std::unexpected(kernel_error::variable__variable_manager__insert_var_sgl__index_invalid);

			iterator where = this->lower_bound_index(index);
			const bool exists = where != this->set.end() && where->get_index() == index;

			if ((exists == false || increase == true) && this->ref_total == std::numeric_limits<var_cont_data::var_ref>::max())
				return std::unexpected(kernel_error::variable__variable_manager__add_set__range_out_of_range);

			if (exists == true)
			{
				if (increase == true && where->get_ref() == std::numeric_limits<var_cont_data::var_ref>::max())
					return std::unexpected(kernel_error::variable__variable_manager__add_set__range_out_of_range);

				var_data::var_mgr_res result = this->prepare_content(where->get_content(), pos, input, dense);

				if (result.has_value() == false)
					return result;

				where->set_type(type);

				if (increase == true)
				{
					++where->get_ref();
					++this->ref_total;
				}

				return {};
			}

			vcont::var_content<value_type, allocator_type> content(this->allocator_);

			var_data::var_mgr_res prepared = this->prepare_content(content, pos, input, dense);

			if (prepared.has_value() == false)
				return prepared;

			std::expected<iterator, kernel_error> result = cursor == nullptr
			    ? this->set.insert(where, index, type, var_cont_data::var_ref(1), std::move(content))
			    : this->set.sync_insert(where, *cursor, index, type, var_cont_data::var_ref(1), std::move(content));

			if (result.has_value() == false)
				return std::unexpected(result.error());

			++this->ref_total;
			inserted = true;

			return {};
		}
		template<typename cursor_type>
		var_data::var_mgr_res erase_impl(iterator where, cursor_type* cursor)
		{
			if (where->get_ref() == 1)
			{
				mgr_data::manager_result result = cursor == nullptr ? this->set.erase(where) : this->set.sync_erase(where, *cursor);

				if (result.has_value() == false)
					return result;
			}
			else
			{
				--where->get_ref();
			}

			--this->ref_total;

			return {};
		}
		template<typename cursor_type>
		var_data::var_mgr_res del_impl(index_type index, cursor_type* cursor)
		{
			var_data::var_mgr_res_var_sgl_it<iterator> found = this->test_validity_var_index_it(index, false);

			if (found.has_value() == false)
				return std::unexpected(found.error());

			return this->erase_impl(found.value(), cursor);
		}
		template<typename cursor_type>
		var_data::var_mgr_res del_range_impl(index_type index, var_cont_data::var_pos pos, var_cont_data::var_read_width width, bool full, cursor_type* cursor)
		{
			var_data::var_mgr_res_var_sgl_it<iterator> found = this->test_validity_var_index_it(index, false);

			if (found.has_value() == false)
				return std::unexpected(found.error());

			vcont::var_content<value_type, allocator_type>& content = found.value()->get_content();
			const size_type before = content.size();

			if (full == true && found.value()->get_ref() == 1 && pos < before && width <= before - pos && pos + width >= before)
				return this->erase_impl(found.value(), cursor);

			var_cont_data::var_cont_res result = content.del(pos, width);

			if (result.has_value() == false)
				return result;

			if (full == true && pos + width >= before)
				return this->erase_impl(found.value(), cursor);

			return {};
		}

	public:
		var_data::var_mgr_res_span<value_type> read(var_cont_data::var_index index, var_cont_data::var_pos get_begin, var_cont_data::var_read_width read_width)
		{
			var_data::var_mgr_res_var_sgl<value_type, var_mgr_alloc> var_sgl_res = get_var_sgl(index);

			if (var_sgl_res.has_value() == false)
				return std::unexpected(var_sgl_res.error());

			var_data::var_sgl<value_type, var_mgr_alloc>& var_sgl_target = var_sgl_res.value().get();

			var_cont_data::var_cont_res_span<value_type> span_res = var_sgl_target.get_content().read(get_begin, read_width);

			if (span_res.has_value() == false)
				return std::unexpected(span_res.error());

			return span_res.value();
		}
		var_data::var_mgr_res_var_sgl<value_type, var_mgr_alloc> get(var_cont_data::var_index index)
		{
			return get_var_sgl(index);
		}
		var_data::var_mgr_res_var_sgl_const<value_type, var_mgr_alloc> get(var_cont_data::var_index index) const
		{
			return get_var_sgl_const(index);
		}
		var_data::var_mgr_res_size<size_type> get_size(var_cont_data::var_index index) const
		{
			var_data::var_mgr_res_var_sgl_it<const_iterator> var_sgl_target = test_validity_var_index_it_const(index, false);

			if (var_sgl_target.has_value() == false)
				return std::unexpected(var_sgl_target.error());

			return static_cast<size_type>(var_sgl_target.value()->get_content().size());
		}
		var_data::var_mgr_res_size<size_type> get_ref(var_cont_data::var_index index) const
		{
			var_data::var_mgr_res_var_sgl_it<const_iterator> var_sgl_target = test_validity_var_index_it_const(index, false);

			if (var_sgl_target.has_value() == false)
				return std::unexpected(var_sgl_target.error());

			return static_cast<size_type>(var_sgl_target.value()->get_ref());
		}
		template<typename self_this>
		decltype(auto) get_ref_total(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.ref_total);
		}
		var_data::var_mgr_res_var_sgl_it<iterator> get_it(var_cont_data::var_index index)
		{
			var_data::var_mgr_res_var_sgl_it<iterator> it_target = test_validity_var_index_it(index, false);

			if (it_target.has_value() == false)
				return std::unexpected(it_target.error());

			return it_target;
		}
		var_data::var_mgr_res_var_sgl_it<const_iterator> get_it(var_cont_data::var_index index) const
		{
			var_data::var_mgr_res_var_sgl_it<const_iterator> it_target = test_validity_var_index_it_const(index, false);

			if (it_target.has_value() == false)
				return std::unexpected(it_target.error());

			return it_target;
		}
		bool empty() const noexcept
		{
			return this->set.empty();
		}
		size_type size() const noexcept
		{
			return this->set.size();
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
			return this->set.rbegin();
		}
		const_reverse_iterator crend() const noexcept
		{
			return this->set.rend();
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
		void rebind(iterator& it) noexcept
		{
			it.set_manager_ref(&this->set);

			return;
		}
		void rebind(const_iterator& it) noexcept
		{
			it.set_manager_ref(&this->set);

			return;
		}

	public:
		var_data::var_mgr_res add_set(index_type index, var_cont_data::var_type type, var_cont_data::var_pos pos, std::span<const value_type> source, bool increase = true, bool dense = false)
		{
			bool inserted = false;

			return this->add_set_impl(index, type, pos, source, increase, dense, inserted, static_cast<iterator*>(nullptr));
		}
		var_data::var_mgr_res add_set(index_type index, var_cont_data::var_type type, var_cont_data::var_pos pos, var_cont_data::var_read_width width, bool increase = true, bool dense = false)
		{
			bool inserted = false;

			return this->add_set_impl(index, type, pos, width, increase, dense, inserted, static_cast<iterator*>(nullptr));
		}
		var_data::var_mgr_res add_set(index_type index, var_cont_data::var_type type, var_cont_data::var_pos pos, var_cont_data::var_read_width width, bool increase, bool dense, bool& inserted)
		{
			return this->add_set_impl(index, type, pos, width, increase, dense, inserted, static_cast<iterator*>(nullptr));
		}
		var_data::var_mgr_res del(index_type index)
		{
			return this->del_impl(index, static_cast<iterator*>(nullptr));
		}
		var_data::var_mgr_res del(index_type index, var_cont_data::var_pos pos, var_cont_data::var_read_width width, bool full = false)
		{
			return this->del_range_impl(index, pos, width, full, static_cast<iterator*>(nullptr));
		}
		var_data::var_mgr_res del_it(iterator where)
		{
			if (this->set.is_valid(where) == false)
				return std::unexpected(kernel_error::variable__variable_manager__del_it__iterator_invalid);

			return this->erase_impl(where, static_cast<iterator*>(nullptr));
		}
		var_data::var_mgr_res del_it(const_iterator where)
		{
			if (this->set.is_valid(where) == false)
				return std::unexpected(kernel_error::variable__variable_manager__del_it__iterator_invalid);

			return this->del_impl(where->get_index(), static_cast<iterator*>(nullptr));
		}
		void clear() noexcept
		{
			this->set.clear();

			this->ref_total = 0;
		}

	public:
		template<typename input_type, typename cursor_type>
		requires(std::is_same_v<cursor_type, iterator> || std::is_same_v<cursor_type, const_iterator>)
		var_data::var_mgr_res sync_add_set(index_type index, var_cont_data::var_type type, var_cont_data::var_pos pos, const input_type& input, cursor_type& cursor, bool increase = true, bool dense = false)
		{
			bool inserted = false;

			return this->add_set_impl(index, type, pos, input, increase, dense, inserted, &cursor);
		}
		template<typename input_type, typename cursor_type>
		requires(std::is_same_v<cursor_type, iterator> || std::is_same_v<cursor_type, const_iterator>)
		var_data::var_mgr_res sync_add_set(index_type index, var_cont_data::var_type type, var_cont_data::var_pos pos, const input_type& input, cursor_type& cursor, bool increase, bool dense, bool& inserted)
		{
			return this->add_set_impl(index, type, pos, input, increase, dense, inserted, &cursor);
		}
		template<typename cursor_type>
		requires(std::is_same_v<cursor_type, iterator> || std::is_same_v<cursor_type, const_iterator>)
		var_data::var_mgr_res sync_del(index_type index, cursor_type& cursor)
		{
			return this->del_impl(index, &cursor);
		}
		template<typename cursor_type>
		requires(std::is_same_v<cursor_type, iterator> || std::is_same_v<cursor_type, const_iterator>)
		var_data::var_mgr_res sync_del(index_type index, var_cont_data::var_pos pos, var_cont_data::var_read_width width, cursor_type& cursor, bool full = false)
		{
			return this->del_range_impl(index, pos, width, full, &cursor);
		}
		template<typename position_type, typename cursor_type>
		requires((std::is_same_v<position_type, iterator> || std::is_same_v<position_type, const_iterator>) && (std::is_same_v<cursor_type, iterator> || std::is_same_v<cursor_type, const_iterator>))
		var_data::var_mgr_res sync_del_it(position_type where, cursor_type& cursor)
		{
			if (this->set.is_valid(where) == false)
				return std::unexpected(kernel_error::variable__variable_manager__del_it__iterator_invalid);

			if constexpr (std::is_same_v<position_type, iterator>)
				return this->erase_impl(where, &cursor);
			else
				return this->del_impl(where->get_index(), &cursor);
		}

	public:
		bool restore_var(var_cont_data::var_index index, var_cont_data::var_type type, var_cont_data::var_ref ref)
		{
			if (ref == 0 || index == var_cont_data::INVALID_VAR_INDEX || (this->set.empty() == false && (this->set.end() - 1)->get_index() >= index) || this->ref_total > std::numeric_limits<var_cont_data::var_ref>::max() - ref)
				return false;

			mgr_data::manager_result_src_ref<var_data::var_sgl<value_type, allocator_type>> insert_res = this->set.emplace_back(index, type, ref, vcont::var_content<value_type, var_mgr_alloc>(this->allocator_));

			if (insert_res.has_value() == false)
				return false;

			this->ref_total += ref;

			return true;
		}
		var_data::var_mgr_res shrink_to_fit()
		{
			for (var_data::var_sgl<value_type, allocator_type>& item : this->set)
			{
				var_cont_data::var_cont_res result = item.get_content().shrink_to_fit();

				if (result.has_value() == false)
					return result;
			}

			return this->set.shrink_to_fit();
		}
		void swap(variable_manager& other_val) noexcept
		{
			if (this == &other_val)
				return;

			std::swap(this->allocator_, other_val.allocator_);
			this->set.swap(other_val.set);
			std::swap(this->ref_total, other_val.ref_total);

			return;
		}

	public:
		variable_manager& operator=(const variable_manager& other_val)
		{
			if (this == &other_val)
				return *this;

			if constexpr (var_mgr_alloc_traits::propagate_on_container_copy_assignment::value == true)
				this->allocator_ = other_val.allocator_;

			try
			{
				this->set = other_val.set;
				this->ref_total = other_val.ref_total;
			}
			catch (const kernel_error_throw&)
			{
				this->clear();

				throw;
			}
			catch (...)
			{
				this->clear();

				throw kernel_error_throw(kernel_error::variable__variable_manager__copy_assign__copy_unexpected, "kernel | variable | variable_manager | operator= | 拷贝赋值失败，容器已清空，错误不可恢复");
			}

			return *this;
		}
		variable_manager& operator=(variable_manager&& other_val)
		{
			if (this == &other_val)
				return *this;

			if constexpr (var_mgr_alloc_traits::propagate_on_container_move_assignment::value == true)
				this->allocator_ = std::move(other_val.allocator_);

			this->set = std::move(other_val.set);
			this->ref_total = std::exchange(other_val.ref_total, 0);

			return *this;
		}
	};

	using var_type_base = std::byte;
	using var_set = variable_manager<var_type_base, std::allocator<var_type_base>>;

}
