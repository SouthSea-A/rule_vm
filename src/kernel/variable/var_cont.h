#pragma once
#include "../variable_namespace.h"
#include <cstdint>
#include <utility>
#include <type_traits>
#include <span>
#include <vector>
#include <expected>
#include <algorithm>
#include "../error/error_code.h"
#include "var_cont_data_def.h"

namespace rule_var_cont
{
	template<typename type_t, typename var_block_alloc = std::allocator<type_t>>
	class var_block
	{
	public:
		using allocator_type = var_block_alloc;
		using value_type = type_t;
		using size_type = std::size_t;

	private:
		size_type start = 0;
		std::vector<value_type, allocator_type> data;

	public:
		var_block() = default;
		var_block(size_type start_val, const allocator_type& allocator_val) :
		    start(start_val),
		    data(allocator_val)
		{
		}

	public:
		template<typename self_this>
		decltype(auto) get_start(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.start);
		}
		template<typename self_this>
		decltype(auto) get_data(this self_this&& self) noexcept
		{
			return std::forward_like<self_this>(self.data);
		}
		size_type get_length() const noexcept
		{
			return this->data.size();
		}
		size_type get_capacity() const noexcept
		{
			return this->data.capacity();
		}

	public:
		void set_start(size_type start_val) noexcept
		{
			this->start = start_val;
		}
		void set_data(std::vector<value_type, allocator_type>&& data_val) noexcept
		{
			this->data = std::move(data_val);
		}
	};

	template<typename type_t, typename var_cont_alloc = std::allocator<type_t>>
	class var_content
	{
	public:
		using allocator_type = var_cont_alloc;
		using value_type = type_t;
		using size_type = std::size_t;

	private:
		using block = var_block<value_type, allocator_type>;
		using block_alloc = typename std::allocator_traits<allocator_type>::template rebind_alloc<block>;

	private:
		static_assert(std::is_same_v<typename std::allocator_traits<var_cont_alloc>::value_type, type_t>, "分配器类型必须与元素类型相同");

	private:
		static constexpr size_type invalid_pos = std::numeric_limits<size_type>::max();
		std::vector<block, block_alloc> blocks;
		allocator_type allocator_;

	public:
		var_content() :
		    blocks(block_alloc(allocator_type())),
		    allocator_()
		{
		}
		var_content(size_type size, value_type var_content_val = value_type()) :
		    blocks(block_alloc(allocator_type())),
		    allocator_()
		{
			if (size == 0)
				return;

			try
			{
				block block_new(0, this->allocator_);

				block_new.get_data().resize(size, var_content_val);
				this->blocks.emplace_back(std::move(block_new));
			}
			catch (...)
			{
				throw kernel_error_throw(kernel_error::variable__var_content__var_content__resize_unexpected, "kernel | variable | var_content | var_content | 内容初始化失败，错误不可恢复");
			}
		}
		explicit var_content(const allocator_type& allocator_val) :
		    blocks(block_alloc(allocator_val)),
		    allocator_(allocator_val)
		{
		}
		var_content(const var_content& other_val) :
		    var_content(other_val, std::allocator_traits<allocator_type>::select_on_container_copy_construction(other_val.allocator_))
		{
		}
		explicit var_content(const var_content& other_val, const allocator_type& allocator_val) :
		    blocks(block_alloc(allocator_val)),
		    allocator_(allocator_val)
		{
			try
			{
				this->blocks.reserve(other_val.blocks.size());

				for (const block& block_ref : other_val.blocks)
				{
					block block_new(block_ref.get_start(), allocator_val);

					block_new.get_data().assign(block_ref.get_data().begin(), block_ref.get_data().end());
					this->blocks.emplace_back(std::move(block_new));
				}
			}
			catch (const kernel_error_throw&)
			{
				throw;
			}
			catch (...)
			{
				throw kernel_error_throw(kernel_error::variable__var_content__copy_construct__copy_unexpected, "kernel | variable | var_content | copy_construct | 内容拷贝失败，错误不可恢复");
			}
		}
		var_content(var_content&& other_val) noexcept :
		    blocks(std::move(other_val.blocks)),
		    allocator_(std::move(other_val.allocator_))
		{
		}

	private:
		constexpr bool test_validity_var_pos(var_cont_data::var_pos pos) const noexcept
		{
			if (pos == var_cont_data::INVALID_VAR_POS)
				return false;

			return static_cast<size_type>(pos) < this->size();
		}
		constexpr bool test_validity_var_read_width(var_cont_data::var_pos pos_begin, var_cont_data::var_read_width width) const noexcept
		{
			if (test_validity_var_pos(pos_begin) == false)
				return false;

			if (static_cast<size_type>(pos_begin) > std::numeric_limits<size_type>::max() - static_cast<size_type>(width))
				return false;

			return static_cast<size_type>(pos_begin) + static_cast<size_type>(width) <= this->size();
		}
		size_type locate(size_type pos) const noexcept
		{
			typename std::vector<block, block_alloc>::const_iterator it = std::lower_bound(
			    this->blocks.begin(),
			    this->blocks.end(),
			    pos,
			    [](const block& block_v, size_type pos_v)
			{
				return block_v.get_start() < pos_v;
			});

			if (it != this->blocks.end() && it->get_start() == pos)
				return static_cast<size_type>(it - this->blocks.begin());

			if (it == this->blocks.begin())
				return invalid_pos;

			typename std::vector<block, block_alloc>::const_iterator it_prev = it - 1;

			if (pos < it_prev->get_start() + it_prev->get_length())
				return static_cast<size_type>(it_prev - this->blocks.begin());

			return invalid_pos;
		}
		size_type growth_capacity(size_type current, size_type needed) const noexcept
		{
			const size_type extra = current;
			const size_type grown = current > std::numeric_limits<size_type>::max() - extra ? needed : current + extra;

			return std::max(needed, grown);
		}
		var_cont_data::var_cont_res_span<value_type> ensure_window(size_type pos, size_type width)
		{
			if (pos > std::numeric_limits<size_type>::max() - width)
				return std::unexpected(kernel_error::variable__var_content__ensure__range_overflow);

			try
			{
				if (width == 0)
				{
					if (this->blocks.empty() == true)
						this->blocks.emplace_back(pos, this->allocator_);

					return std::span<value_type>();
				}

				const size_type end = pos + width;

				typename std::vector<block, block_alloc>::iterator first_it = std::lower_bound(this->blocks.begin(), this->blocks.end(), pos,
				    [](const block& item, size_type point)
				{
					return item.get_start() + item.get_length() < point;
				});

				const size_type first = static_cast<size_type>(first_it - this->blocks.begin());

				if (first != this->blocks.size() && first_it->get_start() <= pos && end <= first_it->get_start() + first_it->get_length())
					return std::span<value_type>(first_it->get_data().data() + (pos - first_it->get_start()), width);

				size_type last = first;

				while (last < this->blocks.size() && this->blocks[last].get_start() <= end)
					++last;

				const size_type start_new = first == last ? pos : std::min(pos, this->blocks[first].get_start());
				const size_type end_new = first == last ? end : std::max(end, this->blocks[last - 1].get_start() + this->blocks[last - 1].get_length());
				const size_type length_new = end_new - start_new;

				if constexpr (std::is_nothrow_default_constructible_v<value_type> && std::is_nothrow_copy_assignable_v<value_type>)
				{
					if (first < last && start_new == this->blocks[first].get_start())
					{
						block& left = this->blocks[first];
						std::vector<value_type, allocator_type>& data = left.get_data();

						if (length_new > data.capacity())
							data.reserve(this->growth_capacity(data.capacity(), length_new));

						data.resize(length_new);

						for (size_type block_index = first + 1; block_index < last; ++block_index)
						{
							const block& right = this->blocks[block_index];

							std::copy(right.get_data().begin(), right.get_data().end(), data.begin() + (right.get_start() - start_new));
						}

						this->blocks.erase(this->blocks.begin() + first + 1, this->blocks.begin() + last);

						return std::span<value_type>(data.data() + (pos - start_new), width);
					}
				}

				block prepared(start_new, this->allocator_);

				prepared.get_data().resize(length_new);

				for (size_type block_index = first; block_index < last; ++block_index)
				{
					const block& old = this->blocks[block_index];

					std::copy(old.get_data().begin(), old.get_data().end(), prepared.get_data().begin() + (old.get_start() - start_new));
				}

				if (first == last)
				{
					if (this->blocks.size() == this->blocks.capacity())
						this->blocks.reserve(this->growth_capacity(this->blocks.capacity(), this->blocks.size() + 1));

					this->blocks.insert(this->blocks.begin() + first, std::move(prepared));
				}
				else
				{
					this->blocks[first] = std::move(prepared);

					this->blocks.erase(this->blocks.begin() + first + 1, this->blocks.begin() + last);
				}

				return std::span<value_type>(this->blocks[first].get_data().data() + (pos - start_new), width);
			}
			catch (...)
			{
				return std::unexpected(kernel_error::variable__var_content__ensure__allocate_unexpected);
			}
		}
		bool source_is_internal(std::span<const value_type> source) const noexcept
		{
			if (source.empty() == true)
				return false;

			for (const block& item : this->blocks)
			{
				const std::vector<value_type, allocator_type>& data = item.get_data();

				if (data.empty() == false && std::less<>{}(source.data(), data.data()) == false && std::less<>{}(source.data(), data.data() + data.size()))
					return true;
			}

			return false;
		}
		var_cont_data::var_cont_res write_direct(size_type pos, std::span<const value_type> source, bool dense)
		{
			const size_type end = pos + source.size();

			var_cont_data::var_cont_res_span<value_type> window = dense ? this->ensure_window(0, end) : this->ensure_window(pos, source.size());

			if (window.has_value() == false)
				return std::unexpected(window.error());

			if (source.empty() == true)
				return {};

			value_type* target = window.value().data() + (dense ? pos : 0);

			if (std::less<>{}(target, source.data()))
				std::copy(source.begin(), source.end(), target);
			else if (std::less<>{}(source.data(), target))
				std::copy_backward(source.begin(), source.end(), target + source.size());

			return {};
		}

	public:
		var_cont_data::var_cont_res_span<value_type> read(var_cont_data::var_pos pos_begin, var_cont_data::var_read_width width)
		{
			if (test_validity_var_pos(pos_begin) == false)
				return std::unexpected(kernel_error::variable__var_content__read__var_pos_invalid);

			if (test_validity_var_read_width(pos_begin, width) == false)
				return std::unexpected(kernel_error::variable__var_content__read__var_width_invalid);

			const size_type index = this->locate(static_cast<size_type>(pos_begin));

			if (index == invalid_pos)
				return std::unexpected(kernel_error::variable__var_content__read__range_not_allocated);

			block& block_ref = this->blocks[index];
			const size_type offset = static_cast<size_type>(pos_begin) - block_ref.get_start();

			if (offset + static_cast<size_type>(width) > block_ref.get_length())
				return std::unexpected(kernel_error::variable__var_content__read__range_not_allocated);

			return std::span<value_type>(block_ref.get_data().data() + offset, static_cast<size_type>(width));
		}

	public:
		var_cont_data::var_cont_res_span<value_type> ensure(var_cont_data::var_pos pos_begin, var_cont_data::var_read_width width)
		{
			return this->ensure_window(static_cast<size_type>(pos_begin), static_cast<size_type>(width));
		}
		var_cont_data::var_cont_res ensure_dense(var_cont_data::var_read_width width_new)
		{
			var_cont_data::var_cont_res_span<value_type> span_res = this->ensure_window(0, static_cast<size_type>(width_new));

			if (span_res.has_value() == false)
				return std::unexpected(span_res.error());

			return {};
		}

	private:
		var_cont_data::var_cont_res del_copy(var_cont_data::var_pos pos_begin, var_cont_data::var_read_width width)
		{
			if (test_validity_var_pos(pos_begin) == false)
				return std::unexpected(kernel_error::variable__var_content__del__var_pos_invalid);

			if (test_validity_var_read_width(pos_begin, width) == false)
				return std::unexpected(kernel_error::variable__var_content__del__var_width_invalid);

			const size_type pos = static_cast<size_type>(pos_begin);
			const size_type width_num = static_cast<size_type>(width);
			const size_type end = pos + width_num;

			try
			{
				std::vector<block, block_alloc> blocks_new(this->blocks.get_allocator());

				blocks_new.reserve(this->blocks.size() + 2);

				for (const block& block_ref : this->blocks)
				{
					const size_type start = block_ref.get_start();
					const size_type block_end = block_ref.get_start() + block_ref.get_length();

					if (block_end <= pos)
					{
						blocks_new.emplace_back(block_ref);

						continue;
					}

					if (start >= end)
					{
						block block_new(block_ref);

						block_new.set_start(start - width_num);
						blocks_new.emplace_back(std::move(block_new));

						continue;
					}

					if (start < pos)
					{
						block block_left(start, this->allocator_);

						block_left.get_data().assign(block_ref.get_data().begin(), block_ref.get_data().begin() + static_cast<typename std::vector<value_type, allocator_type>::difference_type>(pos - start));
						blocks_new.emplace_back(std::move(block_left));
					}

					if (block_end > end)
					{
						const size_type offset = end - start;
						block block_right(pos, this->allocator_);

						block_right.get_data().assign(block_ref.get_data().begin() + static_cast<typename std::vector<value_type, allocator_type>::difference_type>(offset), block_ref.get_data().end());
						blocks_new.emplace_back(std::move(block_right));
					}
				}

				for (size_type block_index = 0; block_index + 1 < blocks_new.size();)
				{
					block& block_left = blocks_new[block_index];
					block& block_right = blocks_new[block_index + 1];

					if (block_left.get_start() + block_left.get_length() != block_right.get_start())
					{
						++block_index;

						continue;
					}

					const size_type length_new = (block_right.get_start() + block_right.get_length()) - block_left.get_start();
					block block_merged(block_left.get_start(), this->allocator_);

					block_merged.get_data().resize(length_new);
					std::copy(block_left.get_data().begin(), block_left.get_data().end(), block_merged.get_data().begin());
					std::copy(block_right.get_data().begin(), block_right.get_data().end(), block_merged.get_data().begin() + static_cast<typename std::vector<value_type, allocator_type>::difference_type>(block_left.get_length()));
					block_left.set_data(std::move(block_merged.get_data()));
					blocks_new.erase(blocks_new.begin() + static_cast<typename std::vector<block, block_alloc>::difference_type>(block_index + 1));
				}

				if (blocks_new.empty() == true)
				{
					block block_empty(0, this->allocator_);

					blocks_new.emplace_back(std::move(block_empty));
				}

				this->blocks = std::move(blocks_new);
			}
			catch (...)
			{
				return std::unexpected(kernel_error::variable__var_content__del__erase_unexpected);
			}

			return {};
		}

	public:
		var_cont_data::var_cont_res write(var_cont_data::var_pos pos, std::span<const value_type> source, bool dense = false)
		{
			if (pos > std::numeric_limits<size_type>::max() - source.size())
				return std::unexpected(kernel_error::variable__var_content__ensure__range_overflow);

			try
			{
				if constexpr (std::is_nothrow_copy_assignable_v<value_type> == false)
				{
					var_content prepared(*this, this->allocator_);

					var_cont_data::var_cont_res result = prepared.write_direct(static_cast<size_type>(pos), source, dense);

					if (result.has_value() == false)
						return result;

					this->blocks.swap(prepared.blocks);

					return {};
				}
				else
				{
					if (source.empty() == false)
					{
						var_cont_data::var_cont_res_span<value_type> existing = this->read(pos, source.size());

						if (existing.has_value() && (dense == false || (this->blocks.size() == 1 && this->blocks[0].get_start() == 0)))
						{
							value_type* target = existing.value().data();

							if (std::less<>{}(target, source.data()))
								std::copy(source.begin(), source.end(), target);
							else if (std::less<>{}(source.data(), target))
								std::copy_backward(source.begin(), source.end(), target + source.size());

							return {};
						}
					}

					if (this->source_is_internal(source))
					{
						std::vector<value_type, allocator_type> saved(source.begin(), source.end(), this->allocator_);

						return this->write_direct(static_cast<size_type>(pos), saved, dense);
					}

					return this->write_direct(static_cast<size_type>(pos), source, dense);
				}
			}
			catch (...)
			{
				return std::unexpected(kernel_error::variable__variable_manager__add_set__copy_unexpected);
			}
		}
		var_cont_data::var_cont_res del(var_cont_data::var_pos pos_begin, var_cont_data::var_read_width width)
		{
			if (this->test_validity_var_pos(pos_begin) == false)
				return std::unexpected(kernel_error::variable__var_content__del__var_pos_invalid);

			if (this->test_validity_var_read_width(pos_begin, width) == false)
				return std::unexpected(kernel_error::variable__var_content__del__var_width_invalid);

			if constexpr (std::is_nothrow_move_assignable_v<value_type> == false || std::is_nothrow_copy_assignable_v<value_type> == false || std::is_nothrow_default_constructible_v<value_type> == false)
			{
				return this->del_copy(pos_begin, width);
			}
			else
			{
				const size_type pos = static_cast<size_type>(pos_begin);
				const size_type end = pos + static_cast<size_type>(width);

				struct merge_plan
				{
				public:
					size_type start;
					block merged;
				};

				using plan_alloc = typename std::allocator_traits<allocator_type>::template rebind_alloc<merge_plan>;
				std::vector<merge_plan, plan_alloc> plans{plan_alloc(this->allocator_)};
				auto surviving_length = [&](const block& item)
				{
					const size_type start = item.get_start();
					const size_type stop = start + item.get_length();
					const size_type cut_begin = std::max(start, pos);
					const size_type cut_end = std::min(stop, end);

					return item.get_length() - (cut_begin < cut_end ? cut_end - cut_begin : 0);
				};

				auto surviving_start = [&](const block& item)
				{
					return item.get_start() < pos ? item.get_start() : (item.get_start() >= end ? item.get_start() - width : pos);
				};

				try
				{
					size_type first = 0;

					while (first < this->blocks.size())
					{
						if (surviving_length(this->blocks[first]) == 0)
						{
							++first;

							continue;
						}

						const size_type start = surviving_start(this->blocks[first]);
						size_type stop = start + surviving_length(this->blocks[first]);
						size_type last = first + 1;
						size_type pieces = 1;

						while (last < this->blocks.size())
						{
							const size_type length = surviving_length(this->blocks[last]);

							if (length == 0)
							{
								++last;

								continue;
							}

							if (surviving_start(this->blocks[last]) != stop)
								break;

							stop += length;
							++pieces;
							++last;
						}

						if (pieces > 1)
						{
							block prepared(start, this->allocator_);

							prepared.get_data().resize(stop - start);

							size_type output = 0;

							for (size_type block_index = first; block_index < last; ++block_index)
							{
								const block& old = this->blocks[block_index];
								const size_type old_start = old.get_start();

								for (size_type element_index = 0; element_index < old.get_length(); ++element_index)
								{
									const size_type point = old_start + element_index;

									if (point < pos || point >= end)
										prepared.get_data()[output++] = old.get_data()[element_index];
								}
							}

							plans.push_back(merge_plan{start, std::move(prepared)});
						}

						first = last;
					}
				}
				catch (...)
				{
					return std::unexpected(kernel_error::variable__var_content__del__erase_unexpected);
				}

				size_type output = 0;

				for (size_type block_index = 0; block_index < this->blocks.size(); ++block_index)
				{
					block& item = this->blocks[block_index];
					const size_type start = item.get_start();
					const size_type length = item.get_length();
					const size_type stop = start + length;
					const size_type cut_begin = std::max(start, pos);
					const size_type cut_end = std::min(stop, end);

					if (cut_begin < cut_end)
						item.get_data().erase(item.get_data().begin() + (cut_begin - start), item.get_data().begin() + (cut_end - start));

					item.set_start(surviving_start(item));

					const bool keep = length == 0 ? (start <= pos || start >= end) : item.get_length() != 0;

					if (keep == true)
					{
						if (output != block_index)
							this->blocks[output] = std::move(item);

						++output;
					}
				}

				this->blocks.erase(this->blocks.begin() + output, this->blocks.end());

				for (merge_plan& plan : plans)
				{
					const size_type stop = plan.start + plan.merged.get_length();
					typename std::vector<block, block_alloc>::iterator first = std::lower_bound(this->blocks.begin(), this->blocks.end(), plan.start,
					    [](const block& item, size_type start)
					{
						return item.get_start() < start;
					});

					typename std::vector<block, block_alloc>::iterator last = std::lower_bound(first, this->blocks.end(), stop,
					    [](const block& item, size_type start)
					{
						return item.get_start() < start;
					});

					*first = std::move(plan.merged);
					this->blocks.erase(first + 1, last);
				}

				if (this->blocks.empty() == true)
					this->blocks.emplace_back(0, this->allocator_);

				return {};
			}
		}

	public:
		size_type allocated_size() const noexcept
		{
			size_type result = 0;

			for (const block& item : this->blocks)
				result += item.get_length();

			return result;
		}
		size_type capacity() const noexcept
		{
			size_type result = 0;

			for (const block& item : this->blocks)
				result += item.get_capacity();

			return result;
		}

	public:
		var_cont_data::var_cont_res shrink_to_fit()
		{
			try
			{
				for (block& item : this->blocks)
					item.get_data().shrink_to_fit();

				this->blocks.shrink_to_fit();

				return {};
			}
			catch (...)
			{
				return std::unexpected(kernel_error::variable__var_content__ensure__allocate_unexpected);
			}
		}

	public:
		var_cont_data::var_cont_res_set<value_type, allocator_type> get()
		{
			if (this->blocks.size() != 1 || this->blocks[0].get_start() != 0)
				return std::unexpected(kernel_error::variable__var_content__get__content_not_contiguous);

			return std::ref(this->blocks[0].get_data());
		}
		var_cont_data::var_cont_res_set_const<value_type, allocator_type> get() const
		{
			if (this->blocks.size() != 1 || this->blocks[0].get_start() != 0)
				return std::unexpected(kernel_error::variable__var_content__get__content_not_contiguous);

			return std::cref(this->blocks[0].get_data());
		}
		size_type size() const
		{
			if (this->blocks.empty())
				return 0;

			const block& block_last = this->blocks.back();

			return block_last.get_start() + block_last.get_length();
		}
		bool empty() const
		{
			return this->blocks.empty();
		}
		std::span<const block> get_blocks() const noexcept
		{
			return std::span<const block>(this->blocks);
		}

	public:
		bool restore_block(var_cont_data::var_pos pos, std::span<const value_type> data)
		{
			if (data.empty() == true)
				return true;

			if (pos > std::numeric_limits<size_type>::max() - data.size())
				return false;

			const size_type end = static_cast<size_type>(pos) + data.size();
			typename std::vector<block, block_alloc>::iterator it = std::lower_bound(this->blocks.begin(), this->blocks.end(), pos,
			    [](const block& item, size_type start)
			{
				return item.get_start() + item.get_length() <= start;
			});

			if (it != this->blocks.end() && it->get_start() < end)
				return false;

			return this->write(pos, data).has_value();
		}
		std::span<value_type> restore_block_create(var_cont_data::var_pos pos, size_type length)
		{
			if (length == 0)
				return {};

			const size_type start = static_cast<size_type>(pos);

			if (start > std::numeric_limits<size_type>::max() - length)
				return {};

			typename std::vector<block, block_alloc>::iterator it = std::lower_bound(
			    this->blocks.begin(), this->blocks.end(), start,
			    [](const block& block_v, size_type start_v)
			{
				return block_v.get_start() < start_v;
			});

			if (it != this->blocks.begin())
			{
				const block& block_prev = *(it - 1);

				if (block_prev.get_start() + block_prev.get_length() > start)
					return {};
			}

			if (it != this->blocks.end() && start + length > it->get_start())
				return {};

			try
			{
				block block_new(start, this->allocator_);

				block_new.get_data().resize(length);

				typename std::vector<block, block_alloc>::iterator it_new = this->blocks.insert(it, std::move(block_new));

				return std::span<value_type>(it_new->get_data());
			}
			catch (...)
			{
				return {};
			}
		}
		bool restore_block_empty(var_cont_data::var_pos pos)
		{
			const size_type start = static_cast<size_type>(pos);
			typename std::vector<block, block_alloc>::iterator it = std::lower_bound(
			    this->blocks.begin(), this->blocks.end(), start,
			    [](const block& block_v, size_type start_v)
			{
				return block_v.get_start() < start_v;
			});

			if (it != this->blocks.begin())
			{
				const block& block_prev = *(it - 1);

				if (block_prev.get_start() + block_prev.get_length() > start)
					return false;
			}

			if (it != this->blocks.end() && start > it->get_start())
				return false;

			try
			{
				this->blocks.insert(it, block(start, this->allocator_));

				return true;
			}
			catch (...)
			{
				return false;
			}
		}

	public:
		var_content& operator=(const var_content& other_val)
		{
			if (this == &other_val)
				return *this;

			try
			{
				var_content content_new(other_val, this->allocator_);

				this->blocks = std::move(content_new.blocks);
			}
			catch (const kernel_error_throw&)
			{
				throw;
			}
			catch (...)
			{
				throw kernel_error_throw(kernel_error::variable__var_content__copy_assign__copy_unexpected, "kernel | variable | var_content | operator= | 内容拷贝赋值失败，错误不可恢复");
			}

			return *this;
		}
		var_content& operator=(var_content&& other_val) noexcept(std::allocator_traits<allocator_type>::propagate_on_container_move_assignment::value || std::allocator_traits<allocator_type>::is_always_equal::value)
		{
			if (this == &other_val)
				return *this;

			if constexpr (std::allocator_traits<allocator_type>::propagate_on_container_move_assignment::value)
			{
				this->blocks = std::move(other_val.blocks);
				this->allocator_ = std::move(other_val.allocator_);
			}
			else if (this->allocator_ == other_val.allocator_)
			{
				this->blocks = std::move(other_val.blocks);
			}
			else
			{
				var_content prepared(other_val, this->allocator_);

				this->blocks.swap(prepared.blocks);
				other_val.blocks.clear();
			}

			return *this;
		}
	};
}
