#pragma once
#include "../kernel_namespace.h"
#include <cstdint>
#include <cstddef>
#include <memory>
#include <utility>
#include <type_traits>
#include <iterator>
#include "manager_data_def.h"
#include "cache_mapping_data_def.h"

namespace rule_manager
{
	template<typename type_t, std::size_t MAX = mgr_data::BLOCK_SIZE_DEFAULT, typename allocator_manager = std::allocator<type_t>>
	class manager;

	template<bool is_const, typename type_t, std::size_t MAX, typename allocator_manager = std::allocator<type_t>>
	class manager_iterator_x
	{
	private:
		using manager_ownership = std::conditional_t<is_const, const manager<type_t, MAX, allocator_manager>, manager<type_t, MAX, allocator_manager>>;
		using pointer_type = std::conditional_t<is_const, const type_t*, type_t*>;
		using reference_type = std::conditional_t<is_const, const type_t&, type_t&>;

	public:
		using iterator_category = std::random_access_iterator_tag;
		using iterator_concept = std::random_access_iterator_tag;
		using value_type = type_t;
		using difference_type = std::ptrdiff_t;
		using pointer = pointer_type;
		using reference = reference_type;

	private:
		friend manager<type_t, MAX, allocator_manager>;
		template<bool, typename, std::size_t, typename>
		friend class manager_iterator_x;

	private:
		manager_ownership* manager_ref;
		std::size_t order_block;
		mgr_data::index_manager_block block_index;
		std::size_t block_order;
		std::size_t order;

	public:
		constexpr manager_iterator_x() noexcept :
		    manager_ref(nullptr),
		    order_block(mgr_data::ORDER_MANAGER_BLOCK_END),
		    block_index(mgr_data::INDEX_MANAGER_BLOCK_END),
		    block_order(mgr_data::ORDER_MANAGER_BLOCK_ORDER_END),
		    order(mgr_data::ORDER_MANAGER_END)
		{
		}
		constexpr manager_iterator_x(const manager_iterator_x<false, type_t, MAX, allocator_manager>& other) noexcept
		requires(is_const)
		    :
		    manager_ref(other.manager_ref), order_block(other.order_block), block_index(other.block_index), block_order(other.block_order), order(other.order)
		{
		}
		constexpr manager_iterator_x(const manager_iterator_x& other) noexcept :
		    manager_ref(other.manager_ref), order_block(other.order_block), block_index(other.block_index), block_order(other.block_order), order(other.order)
		{
		}
		constexpr manager_iterator_x(manager_iterator_x&& other) noexcept :
		    manager_ref(std::move(other.manager_ref)),
		    order_block(std::move(other.order_block)),
		    block_index(std::move(other.block_index)),
		    block_order(std::move(other.block_order)),
		    order(std::move(other.order))
		{
			other.set_end();

			other.manager_ref = nullptr;
		}
		constexpr manager_iterator_x(manager_ownership& manager_ref_val) noexcept :
		    manager_ref(&manager_ref_val), order_block(mgr_data::ORDER_MANAGER_BLOCK_END), block_index(mgr_data::INDEX_MANAGER_BLOCK_END), block_order(mgr_data::ORDER_MANAGER_BLOCK_ORDER_END), order(mgr_data::ORDER_MANAGER_END)
		{
		}
		constexpr manager_iterator_x(manager_ownership& manager_ref_val, std::size_t order_block_val, mgr_data::index_manager_block block_index_val, std::size_t block_order_val, std::size_t order_val) noexcept :
		    manager_ref(&manager_ref_val), order_block(order_block_val), block_index(block_index_val), block_order(block_order_val), order(order_val)
		{
		}

	public:
		template<typename self_this>
		decltype(auto) get_manager_ref(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.manager_ref);
		}
		template<typename self_this>
		decltype(auto) get_order_block(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.order_block);
		}
		template<typename self_this>
		decltype(auto) get_block_index(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.block_index);
		}
		template<typename self_this>
		decltype(auto) get_block_order(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.block_order);
		}
		template<typename self_this>
		decltype(auto) get_order(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.order);
		}

	public:
		void set_manager_ref(manager_ownership* manager_ref_val)
		{
			this->manager_ref = manager_ref_val;

			return;
		}
		void set_order_block(std::size_t order_block_val)
		{
			this->order_block = order_block_val;

			return;
		}
		void set_block_index(mgr_data::index_manager_block block_index_val)
		{
			this->block_index = block_index_val;

			return;
		}
		void set_block_order(std::size_t block_order_val)
		{
			this->block_order = block_order_val;

			return;
		}
		void set_order(std::size_t order_val)
		{
			this->order = order_val;

			return;
		}

	private:
		void test_ownership() const
		{
			if (this->manager_ref == nullptr)
				throw kernel_error_throw(kernel_error::manager__iterator__test_validity_iterator__manager_invalid, "kernel | manager | iterator | test_validity_iterator | 迭代器附属容器无效");

			return;
		}
		bool test_validity_iterator(bool is_only_test_ownership = false) const
		{
			test_ownership();

			return is_only_test_ownership == true ? true : this->block_index != mgr_data::INDEX_MANAGER_BLOCK_END;
		}
		constexpr void set_end() noexcept
		{
			this->order_block = mgr_data::ORDER_MANAGER_BLOCK_END;
			this->block_index = mgr_data::INDEX_MANAGER_BLOCK_END;
			this->block_order = mgr_data::ORDER_MANAGER_BLOCK_ORDER_END;
			this->order = mgr_data::ORDER_MANAGER_END;

			return;
		}

	public:
		bool is_valid() const noexcept
		{
			if (this->manager_ref == nullptr)
				return false;

			return this->block_index != mgr_data::INDEX_MANAGER_BLOCK_END;
		}
		void invalidate() noexcept
		{
			this->manager_ref = nullptr;
			this->order_block = mgr_data::ORDER_MANAGER_BLOCK_ORDER_END;
			this->block_index = mgr_data::INDEX_MANAGER_BLOCK_END;
			this->block_order = mgr_data::ORDER_MANAGER_BLOCK_END;
			this->order = mgr_data::ORDER_MANAGER_END;

			return;
		}

	public:
		constexpr manager_iterator_x& operator=(const manager_iterator_x& other) noexcept
		{
			if (this == &other)
				return *this;

			this->manager_ref = other.manager_ref;
			this->order_block = other.order_block;
			this->block_index = other.block_index;
			this->block_order = other.block_order;
			this->order = other.order;

			return *this;
		}
		constexpr manager_iterator_x& operator=(manager_iterator_x&& other) noexcept
		{
			if (this == &other)
				return *this;

			this->manager_ref = std::exchange(other.manager_ref, nullptr);
			this->order_block = std::move(other.order_block);
			this->block_index = std::move(other.block_index);
			this->block_order = std::move(other.block_order);
			this->order = std::move(other.order);

			other.set_end();

			return *this;
		}
		manager_iterator_x& operator++()
		{
			if (test_validity_iterator() == false)
				return *this;

			manager_ownership& manager_ref_real = *this->manager_ref;
			mgr_data::manager_result_const_ref<type_t, MAX, allocator_manager> block_target = manager_ref_real.get_block_ref_const(this->block_index, false);

			if (block_target.has_value() == false)
				throw kernel_error_throw(block_target.error(), "kernel | manager | iterator | operator++ | 当前块引用获取失败");

			if (this->block_order + 1 < manager_ref_real.block_get_size(block_target.value().get().value().src))
			{
				this->block_order++;
				this->order++;

				return *this;
			}

			this->block_order = 0;

			while (true)
			{
				mgr_data::index_manager_block block_index_next = block_target.value().get().value().next;

				block_target = manager_ref_real.get_block_ref_const(block_index_next, false);

				if (block_target.has_value() == false)
				{
					set_end();

					break;
				}

				if (manager_ref_real.block_get_size(block_target.value().get().value().src) > 0)
				{
					this->order_block++;
					this->block_index = block_index_next;
					this->order++;

					break;
				}
			}

			return *this;
		}
		manager_iterator_x operator++(int)
		{
			manager_iterator_x<is_const, type_t, MAX, allocator_manager> it_new = *this;

			++(*this);

			return it_new;
		}
		manager_iterator_x& operator--()
		{
			test_ownership();

			manager_ownership& manager_ref_real = *this->manager_ref;

			if (test_validity_iterator() == false)
			{
				cmap_data::cache_mapping_result_pos<mgr_data::index_manager_block> block_index_end = manager_ref_real.cache.get_back();

				if (block_index_end.has_value() == false)
				{
					set_end();

					return *this;
				}

				mgr_data::manager_result_const_ref<type_t, MAX, allocator_manager> block_end = manager_ref_real.get_block_ref_const(block_index_end.value(), false);

				if (block_end.has_value() == false)
					throw kernel_error_throw(block_end.error(), "kernel | manager | iterator | operator-- | 尾部块引用获取失败");

				std::size_t block_size_last = manager_ref_real.block_get_size(block_end.value().get().value().src);

				if (block_size_last > 0)
				{
					this->order_block = manager_ref_real.block_size - 1;
					this->block_index = block_index_end.value();
					this->block_order = block_size_last - 1;
					this->order = manager_ref_real.element_size - 1;
				}
				else
				{
					set_end();
				}

				return *this;
			}

			mgr_data::manager_result_const_ref<type_t, MAX, allocator_manager> block_target = manager_ref_real.get_block_ref_const(this->block_index, false);

			if (block_target.has_value() == false)
				throw kernel_error_throw(block_target.error(), "kernel | manager | iterator | operator-- | 当前块引用获取失败");

			if (this->block_order > 0)
			{
				this->block_order--;
				this->order--;

				return *this;
			}

			while (true)
			{
				mgr_data::index_manager_block block_index_last = block_target.value().get().value().last;

				block_target = manager_ref_real.get_block_ref_const(block_index_last, false);

				if (block_target.has_value() == false)
					break;

				std::size_t block_size_last = manager_ref_real.block_get_size(block_target.value().get().value().src);

				if (block_size_last > 0)
				{
					this->order_block--;
					this->block_index = block_index_last;
					this->block_order = block_size_last - 1;
					this->order--;

					break;
				}
			}

			return *this;
		}
		manager_iterator_x operator--(int)
		{
			manager_iterator_x<is_const, type_t, MAX, allocator_manager> it_new = *this;

			--(*this);

			return it_new;
		}
		manager_iterator_x& operator+=(difference_type add_val)
		{
			if (add_val < 0)
				return (*this) -= (-add_val);

			if (add_val == 0)
				return *this;

			if (test_validity_iterator() == false)
			{
				set_end();

				return *this;
			}

			std::size_t add_val_real = static_cast<std::size_t>(add_val);
			manager_ownership& manager_ref_real = *this->manager_ref;
			std::size_t index_get = this->order + add_val_real;

			if (index_get >= manager_ref_real.element_size)
			{
				set_end();

				return *this;
			}

			std::size_t order_block_get = mgr_data::ORDER_MANAGER_BLOCK_END;

			typename manager_ownership::type_cache_locate::locate_result locate_res = manager_ref_real.cache_locate.locate_by_index(index_get, order_block_get);

			if (locate_res.has_value() == false)
				throw kernel_error_throw(locate_res.error(), "kernel | manager | iterator | operator+= | 定位缓存查找失败，定位缓存与元素总量不一致，错误不可恢复");

			std::pair<mgr_data::index_manager_block, std::size_t> res = locate_res.value();

			this->order_block = order_block_get;
			this->block_index = res.first;
			this->block_order = index_get - res.second;
			this->order = index_get;

			return *this;
		}
		manager_iterator_x& operator-=(difference_type sub_val)
		{
			if (sub_val < 0)
				return (*this) += (-sub_val);

			if (sub_val == 0)
				return *this;

			std::size_t sub_val_real = 0;

			if (test_validity_iterator() == false)
			{
				--*this;
				sub_val_real = static_cast<std::size_t>(sub_val - 1);

				if (sub_val_real == 0)
					return *this;
			}
			else
			{
				sub_val_real = static_cast<std::size_t>(sub_val);
			}

			manager_ownership& manager_ref_real = *this->manager_ref;

			if ((static_cast<std::int64_t>(this->order) - static_cast<std::int64_t>(sub_val_real)) < 0)
			{
				typename manager_ownership::type_cache_locate::locate_result locate_res = manager_ref_real.cache_locate.locate_by_index(0);

				if (locate_res.has_value() == false)
					throw kernel_error_throw(locate_res.error(), "kernel | manager | iterator | operator-= | 定位缓存查找失败，定位缓存与元素总量不一致，错误不可恢复");

				std::pair<mgr_data::index_manager_block, std::size_t> res = locate_res.value();

				this->order_block = 0;
				this->block_index = res.first;
				this->block_order = 0;
				this->order = 0;

				return *this;
			}

			std::size_t index_get = this->order - sub_val_real;
			std::size_t order_block_get = mgr_data::ORDER_MANAGER_BLOCK_END;

			typename manager_ownership::type_cache_locate::locate_result locate_res = manager_ref_real.cache_locate.locate_by_index(index_get, order_block_get);

			if (locate_res.has_value() == false)
				throw kernel_error_throw(locate_res.error(), "kernel | manager | iterator | operator-= | 定位缓存查找失败，定位缓存与元素总量不一致，错误不可恢复");

			std::pair<mgr_data::index_manager_block, std::size_t> res = locate_res.value();

			this->order_block = order_block_get;
			this->block_index = res.first;
			this->block_order = index_get - res.second;
			this->order = index_get;

			return *this;
		}
		manager_iterator_x operator+(difference_type add_val) const
		{
			manager_iterator_x<is_const, type_t, MAX, allocator_manager> it_new(*this->manager_ref, this->order_block, this->block_index, this->block_order, this->order);

			it_new += add_val;

			return it_new;
		}
		difference_type operator-(const manager_iterator_x& it_val) const
		{
			test_ownership();
			it_val.test_ownership();

			if (it_val.manager_ref != this->manager_ref)
				throw kernel_error_throw(kernel_error::manager__iterator__operator_minus__manager_mismatch, "kernel | manager | iterator | operator- | 非同一附属迭代器，无法相减");

			manager_ownership& manager_ref_real = *this->manager_ref;

			bool is_end_this = test_validity_iterator();
			bool is_end_other = it_val.test_validity_iterator();

			if (is_end_this == false && is_end_other == false)
				return static_cast<difference_type>(this->order) - static_cast<difference_type>(it_val.order);

			if (is_end_this == false)
				return static_cast<difference_type>(manager_ref_real.element_size - it_val.order);

			if (is_end_other == false)
				return -static_cast<difference_type>(manager_ref_real.element_size - this->order);

			return static_cast<difference_type>(this->order) - static_cast<difference_type>(it_val.order);
		}
		manager_iterator_x operator-(difference_type sub_val) const
		{
			manager_iterator_x<is_const, type_t, MAX, allocator_manager> it_new(*this->manager_ref, this->order_block, this->block_index, this->block_order, this->order);

			it_new -= sub_val;

			return it_new;
		}
		reference operator[](difference_type index) const
		{
			return *((*this) + index);
		}
		reference operator*() const
		{
			if (test_validity_iterator() == false)
				throw kernel_error_throw(kernel_error::manager__iterator__operator_star__iterator_invalid, "kernel | manager | iterator | operator* | 迭代器无效");

			manager_ownership& manager_ref_real = *this->manager_ref;

			if constexpr (is_const == true)
			{
				mgr_data::manager_result_const_ref<type_t, MAX, allocator_manager> block_target = manager_ref_real.get_block_ref_const(this->block_index, false);

				if (block_target.has_value() == false)
					throw kernel_error_throw(block_target.error(), "kernel | manager | iterator | operator* | 当前块引用获取失败");

				mgr_data::manager_result_src_const_ref<type_t> src_target = manager_ref_real.block_get_const(block_target.value().get().value().src, this->block_order);

				if (src_target.has_value() == false)
					throw kernel_error_throw(src_target.error(), "kernel | manager | iterator | operator* | 块中元素引用获取失败");

				return src_target.value().get();
			}
			else
			{
				mgr_data::manager_result_ref<type_t, MAX, allocator_manager> block_target = manager_ref_real.get_block_ref(this->block_index, false);

				if (block_target.has_value() == false)
					throw kernel_error_throw(block_target.error(), "kernel | manager | iterator | operator* | 当前块引用获取失败");

				mgr_data::manager_result_src_ref<type_t> src_target = manager_ref_real.block_get(block_target.value().get().value().src, this->block_order);

				if (src_target.has_value() == false)
					throw kernel_error_throw(src_target.error(), "kernel | manager | iterator | operator* | 块中元素引用获取失败");

				return src_target.value().get();
			}
		}
		pointer operator->() const
		{
			if (test_validity_iterator() == false)
				throw kernel_error_throw(kernel_error::manager__iterator__operator_arrow__iterator_invalid, "kernel | manager | iterator | operator-> | 迭代器无效");

			manager_ownership& manager_ref_real = *this->manager_ref;

			if constexpr (is_const == true)
			{
				mgr_data::manager_result_const_ref<type_t, MAX, allocator_manager> block_target = manager_ref_real.get_block_ref_const(this->block_index, false);

				if (block_target.has_value() == false)
					throw kernel_error_throw(block_target.error(), "kernel | manager | iterator | operator-> | 当前块引用获取失败");

				mgr_data::manager_result_src_const_ref<type_t> src_target = manager_ref_real.block_get_const(block_target.value().get().value().src, this->block_order);

				if (src_target.has_value() == false)
					throw kernel_error_throw(src_target.error(), "kernel | manager | iterator | operator-> | 块中元素引用获取失败");

				return &src_target.value().get();
			}
			else
			{
				mgr_data::manager_result_ref<type_t, MAX, allocator_manager> block_target = manager_ref_real.get_block_ref(this->block_index, false);

				if (block_target.has_value() == false)
					throw kernel_error_throw(block_target.error(), "kernel | manager | iterator | operator-> | 当前块引用获取失败");

				mgr_data::manager_result_src_ref<type_t> src_target = manager_ref_real.block_get(block_target.value().get().value().src, this->block_order);

				if (src_target.has_value() == false)
					throw kernel_error_throw(src_target.error(), "kernel | manager | iterator | operator-> | 块中元素引用获取失败");

				return &src_target.value().get();
			}
		}
		bool operator>=(const manager_iterator_x& it_val) const
		{
			test_ownership();
			it_val.test_ownership();

			if (this->manager_ref != it_val.manager_ref)
				throw kernel_error_throw(kernel_error::manager__iterator__operator_compare__manager_mismatch, "kernel | manager | iterator | operator>= | 非同一附属迭代器，无法比较");

			return this->order >= it_val.order;
		}
		bool operator>(const manager_iterator_x& it_val) const
		{
			test_ownership();
			it_val.test_ownership();

			if (this->manager_ref != it_val.manager_ref)
				throw kernel_error_throw(kernel_error::manager__iterator__operator_compare__manager_mismatch, "kernel | manager | iterator | operator> | 非同一附属迭代器，无法比较");

			return this->order > it_val.order;
		}
		bool operator<=(const manager_iterator_x& it_val) const
		{
			test_ownership();
			it_val.test_ownership();

			if (this->manager_ref != it_val.manager_ref)
				throw kernel_error_throw(kernel_error::manager__iterator__operator_compare__manager_mismatch, "kernel | manager | iterator | operator<= | 非同一附属迭代器，无法比较");

			return this->order <= it_val.order;
		}
		bool operator<(const manager_iterator_x& it_val) const
		{
			test_ownership();
			it_val.test_ownership();

			if (this->manager_ref != it_val.manager_ref)
				throw kernel_error_throw(kernel_error::manager__iterator__operator_compare__manager_mismatch, "kernel | manager | iterator | operator< | 非同一附属迭代器，无法比较");

			return this->order < it_val.order;
		}
		bool operator==(const manager_iterator_x& it_val) const noexcept
		{
			if (this->manager_ref != it_val.manager_ref)
				return false;

			if (this->order_block != it_val.order_block)
				return false;

			if (this->block_index != it_val.block_index)
				return false;

			if (this->block_order != it_val.block_order)
				return false;

			if (this->order != it_val.order)
				return false;

			return true;
		}
		bool operator!=(const manager_iterator_x& it_val) const
		{
			return !(*this == it_val);
		}
		template<bool other_const>
		bool operator==(const manager_iterator_x<other_const, type_t, MAX, allocator_manager>& it_val) const noexcept
		{
			if (this->manager_ref != it_val.manager_ref)
				return false;

			if (this->order_block != it_val.order_block)
				return false;

			if (this->block_index != it_val.block_index)
				return false;

			if (this->block_order != it_val.block_order)
				return false;

			if (this->order != it_val.order)
				return false;

			return true;
		}
		template<bool other_const>
		bool operator!=(const manager_iterator_x<other_const, type_t, MAX, allocator_manager>& it_val) const
		{
			return !(*this == it_val);
		}
	};

	template<bool is_const, typename type_t, std::size_t MAX, typename allocator_manager = std::allocator<type_t>>
	manager_iterator_x<is_const, type_t, MAX, allocator_manager> operator+(typename manager_iterator_x<is_const, type_t, MAX, allocator_manager>::difference_type add_val, const manager_iterator_x<is_const, type_t, MAX, allocator_manager>& it_val)
	{
		return it_val + add_val;
	}
}
