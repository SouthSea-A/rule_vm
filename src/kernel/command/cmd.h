#pragma once
#include "../variable/var.h"
#include "cmd_iterator.h"

namespace rule_cmd
{
	template<typename cmd_mgr_alloc = std::allocator<cmd_data::cmd_op_single>>
	class command_manager
	{
	private:
		using storage_type = var_mgr_ns::variable_manager<cmd_data::cmd_op_single, cmd_mgr_alloc>;

	public:
		using allocator_type = cmd_mgr_alloc;
		using value_type = cmd_data::cmd_single;
		using command_type = value_type;
		using size_type = typename storage_type::size_type;
		using index_type = cmd_data::cmd_index;
		using index_this_type = cmd_data::cmd_mgr_index;
		using unexpected_error_type = kernel_error;
		using command_define_id_type = cmd_data::cmd_type;
		using iterator = cmd_mgr_iterator<typename storage_type::iterator>;
		using reverse_iterator = std::reverse_iterator<iterator>;

	private:
		static_assert(std::is_same_v<typename std::allocator_traits<cmd_mgr_alloc>::value_type, cmd_data::cmd_op_single>, "分配器类型必须为 cmd_op_single");

	private:
		storage_type cmd_set;

	public:
		static constexpr index_this_type index_this_invalid_value = cmd_data::INVALID_CMD_MGR_INDEX;

	public:
		command_manager() = default;
		explicit command_manager(const allocator_type& allocator) :
		    cmd_set(allocator)
		{
		}
		command_manager(const command_manager&) = default;
		command_manager(command_manager&&) = default;

	private:
		bool owns(const iterator& position) const noexcept
		{
			return position.get_base_iterator().get_manager_ref() == this->cmd_set.begin().get_manager_ref();
		}
		cmd_data::cmd_mgr_res_cmd_single_it<iterator> forward_position(const iterator& position)
		{
			if (this->is_valid(position) == false)
				return std::unexpected(kernel_error::command__command_manager__del_it__iterator_invalid);

			return position;
		}
		cmd_data::cmd_mgr_res_cmd_single_it<iterator> forward_position(const reverse_iterator& position)
		{
			if (this->is_valid(position) == false)
				return std::unexpected(kernel_error::command__command_manager__del_it__iterator_invalid);

			iterator forward = position.base();

			--forward;

			return forward;
		}

	public:
		cmd_data::cmd_mgr_res_cmd<value_type> get(index_type index)
		{
			var_data::var_mgr_res_var_sgl<cmd_data::cmd_op_single, allocator_type> record = this->cmd_set.get(index);

			if (record.has_value() == false)
				return std::unexpected(record.error());

			return detail::make_cmd_view(record.value().get());
		}
		cmd_data::cmd_mgr_res_cmd_single_it<iterator> get_it(index_type index)
		{
			var_data::var_mgr_res_var_sgl_it<typename storage_type::iterator> found = this->cmd_set.get_it(index);

			if (found.has_value() == false)
				return std::unexpected(found.error());

			return iterator(found.value());
		}
		cmd_data::cmd_mgr_res_size<size_type> get_ref(index_type index) const
		{
			return this->cmd_set.get_ref(index);
		}
		cmd_data::cmd_mgr_res_size<size_type> get_op_size(index_type index) const
		{
			return this->cmd_set.get_size(index);
		}
		size_type get_ref_total() const noexcept
		{
			return this->cmd_set.get_ref_total();
		}
		size_type size() const noexcept
		{
			return this->cmd_set.size();
		}
		bool empty() const noexcept
		{
			return this->cmd_set.empty();
		}

	public:
		iterator begin() noexcept
		{
			return iterator(this->cmd_set.begin());
		}
		iterator end() noexcept
		{
			return iterator(this->cmd_set.end());
		}
		reverse_iterator rbegin() noexcept
		{
			return reverse_iterator(this->end());
		}
		reverse_iterator rend() noexcept
		{
			return reverse_iterator(this->begin());
		}
		bool is_valid(const iterator& position) const noexcept
		{
			return this->cmd_set.is_valid(position.get_base_iterator());
		}
		bool is_valid(const reverse_iterator& position) const noexcept
		{
			using base_reverse = typename storage_type::reverse_iterator;

			return this->cmd_set.is_valid(base_reverse(position.base().get_base_iterator()));
		}
		void rebind(iterator& position) noexcept
		{
			this->cmd_set.rebind(position.get_base_iterator());

			return;
		}
		void rebind(reverse_iterator& position) noexcept
		{
			iterator forward = position.base();

			this->rebind(forward);

			position = reverse_iterator(forward);

			return;
		}

	public:
		cmd_data::cmd_mgr_res add_set(index_type index, cmd_data::cmd_type type, cmd_data::cmd_op_index begin, std::span<const cmd_data::cmd_op_single> operands, bool increase = true)
		{
			return this->cmd_set.add_set(index, type, begin, operands, increase, true);
		}
		cmd_data::cmd_mgr_res add_set(index_type index, cmd_data::cmd_type type, cmd_data::cmd_op_index begin, cmd_data::cmd_op_width width, bool increase = true)
		{
			return this->cmd_set.add_set(index, type, begin, width, increase, true);
		}
		cmd_data::cmd_mgr_res add_set(index_type index, cmd_data::cmd_type type, cmd_data::cmd_op_index begin, cmd_data::cmd_op_width width, bool increase, bool& inserted)
		{
			return this->cmd_set.add_set(index, type, begin, width, increase, true, inserted);
		}
		cmd_data::cmd_mgr_res del(index_type index)
		{
			return this->cmd_set.del(index);
		}
		cmd_data::cmd_mgr_res del(index_type index, cmd_data::cmd_op_index begin, cmd_data::cmd_op_width width, bool full = false)
		{
			return this->cmd_set.del(index, begin, width, full);
		}
		template<typename position_type>
		requires(std::is_same_v<position_type, iterator> || std::is_same_v<position_type, reverse_iterator>)
		cmd_data::cmd_mgr_res del_it(const position_type& position)
		{
			cmd_data::cmd_mgr_res_cmd_single_it<iterator> forward = this->forward_position(position);

			if (forward.has_value() == false)
				return std::unexpected(forward.error());

			return this->cmd_set.del_it(forward.value().get_base_iterator());
		}
		void clear() noexcept
		{
			this->cmd_set.clear();

			return;
		}

	public:
		template<typename input_type>
		cmd_data::cmd_mgr_res sync_add_set(index_type index, cmd_data::cmd_type type, cmd_data::cmd_op_index begin, const input_type& input, iterator& cursor, bool increase = true)
		{
			return this->cmd_set.sync_add_set(index, type, begin, input, cursor.get_base_iterator(), increase, true);
		}
		template<typename input_type>
		cmd_data::cmd_mgr_res sync_add_set(index_type index, cmd_data::cmd_type type, cmd_data::cmd_op_index begin, const input_type& input, iterator& cursor, bool increase, bool& inserted)
		{
			return this->cmd_set.sync_add_set(index, type, begin, input, cursor.get_base_iterator(), increase, true, inserted);
		}
		cmd_data::cmd_mgr_res sync_del(index_type index, iterator& cursor)
		{
			return this->cmd_set.sync_del(index, cursor.get_base_iterator());
		}
		cmd_data::cmd_mgr_res sync_del(index_type index, cmd_data::cmd_op_index begin, cmd_data::cmd_op_width width, iterator& cursor, bool full = false)
		{
			return this->cmd_set.sync_del(index, begin, width, cursor.get_base_iterator(), full);
		}
		template<typename position_type>
		requires(std::is_same_v<position_type, iterator> || std::is_same_v<position_type, reverse_iterator>)
		cmd_data::cmd_mgr_res sync_del_it(const position_type& position, iterator& cursor)
		{
			cmd_data::cmd_mgr_res_cmd_single_it<iterator> forward = this->forward_position(position);

			if (forward.has_value() == false)
				return std::unexpected(forward.error());

			return this->cmd_set.sync_del_it(forward.value().get_base_iterator(), cursor.get_base_iterator());
		}
		void sync_clear(iterator& cursor) noexcept
		{
			const bool owned = this->owns(cursor);

			this->clear();

			if (owned == true)
				cursor = this->end();

			return;
		}
		cmd_data::cmd_mgr_res sync_shrink_to_fit(iterator& cursor)
		{
			(void)cursor;

			return this->shrink_to_fit();
		}

	public:
		cmd_data::cmd_mgr_res shrink_to_fit()
		{
			return this->cmd_set.shrink_to_fit();
		}
		void swap(command_manager& other) noexcept
		{
			this->cmd_set.swap(other.cmd_set);

			return;
		}

	public:
		command_manager& operator=(const command_manager&) = default;
		command_manager& operator=(command_manager&&) = default;
	};
}
