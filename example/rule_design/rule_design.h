#pragma once
#include "../../src/rule_kit.h"
#include "rule_design_data_def.h"
#include "rule_design_text.h"
#include <bit>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>

namespace rule_design
{
	inline constexpr std::size_t TEXT_LIMIT = 1u << 20;
	inline constexpr std::size_t WORK_LIMIT = 1u << 26;
	inline constexpr std::uint64_t SNAPSHOT_VERSION = 2;

	struct execution_state
	{
	public:
		rule_design_error error = rule_design_error::none;
		std::optional<rule_vm::error> cause;
		std::optional<rule_vm::operand_location> location;
		std::size_t steps = 0;
		std::size_t step_limit = 100000;
		std::size_t work = 0;
		std::array<rule_vm::parse_slot, 3> output;
		std::array<rule_vm::preparation_slot, 3> descriptors;
		std::vector<std::byte> scratch;
	};

	inline std::uint64_t read_unsigned(std::span<const std::byte> bytes)
	{
		std::uint64_t value = 0;
		for (std::size_t byte_index = 0; byte_index < std::min<std::size_t>(bytes.size(), 8); ++byte_index)
			value |= static_cast<std::uint64_t>(std::to_integer<unsigned>(bytes[byte_index])) << (8 * byte_index);
		return value;
	}
	inline void write_unsigned(std::span<std::byte> bytes, std::uint64_t value)
	{
		for (std::size_t byte_index = 0; byte_index < bytes.size(); ++byte_index)
			bytes[byte_index] = byte_index < 8 ? static_cast<std::byte>((value >> (8 * byte_index)) & 255) : std::byte{0};
	}
	inline std::int64_t read_signed(std::span<const std::byte> bytes)
	{
		std::uint64_t value = read_unsigned(bytes);

		if (!bytes.empty() && bytes.size() < 8 && (std::to_integer<unsigned>(bytes.back()) & 128) != 0)
			value |= ~std::uint64_t{0} << (8 * bytes.size());
		return std::bit_cast<std::int64_t>(value);
	}

	inline bool rule_desg_text_type(std::string_view name, rule_desg_cmd_def_type& result)
	{
		constexpr std::array<std::string_view, 11> names{"mov", "cmp", "jmp", "call", "ret", "add", "sub", "mul", "div", "alloc", "dealloc"};

		for (std::size_t name_index = 0; name_index < names.size(); ++name_index)
		{
			if (name == names[name_index])
			{
				result = static_cast<rule_desg_cmd_def_type>(name_index);

				return true;
			}
		}

		return false;
	}

	template<typename allocator_t = std::allocator<std::byte>>
	class rule_desg
	{
	public:
		using machine_type = rule_vm::rule_kit<execution_state, allocator_t>;
		using call_type = typename machine_type::rule_kit_cmd_param_type;
		using response = typename machine_type::rule_kit_cmd_res_type;
		using ip_type = typename machine_type::ip_type;
		using position_type = typename machine_type::position_type;
		using text_error = rule_desg_text_error<allocator_t>;
		using program_type = rule_desg_text_program<allocator_t>;

	private:
		allocator_t allocator_;
		execution_state user_;
		machine_type kernel_;
		ip_type entry_{};

	public:
		explicit rule_desg(const allocator_t& allocator = {}) : allocator_(allocator), kernel_(user_, allocator)
		{
			for (std::uint64_t id = 0; id <= static_cast<std::uint64_t>(rule_desg_cmd_def_type::dealloc); ++id)
				(void)this->kernel_.register_instruction(id, &dispatch);
			this->kernel_.get_callbacks().on_hook = &budget;

			this->kernel_.get_callbacks().on_error = &runtime_error;

			this->kernel_.get_callbacks().on_interrupt = &interrupt;
		}

	private:
		static response fail(call_type& call, rule_design_error code = rule_design_error::exec__unsupported_handle)
		{
			call.get_user().location = call.get_location(0);

			call.get_user().error = code;

			return {rule_vm::control::error};
		}
		static response fail(call_type& call, const rule_vm::error& error)
		{
			call.get_user().location = call.get_location(0);

			call.get_user().error = rule_design_error::exec__parse_op;

			call.get_user().cause = error;

			return call.fail(error);
		}
		static rule_vm::hook_action budget(call_type& call)
		{
			if (call.get_user().steps >= call.get_user().step_limit)
			{
				call.get_user().error = rule_design_error::exec__internal;

				return rule_vm::hook_action::exit;
			}
			++call.get_user().steps;

			return rule_vm::hook_action::pass;
		}
		static void interrupt(call_type& call, response& outcome, bool& ended)
		{
			if (outcome.action == rule_vm::control::error)
			{
				if (call.get_user().error == rule_design_error::none)
					call.get_user().error = rule_design_error::exec__internal;
				ended = true;
			}
		}
		static void runtime_error(machine_type& vm, position_type& position, rule_vm::execution_error, std::optional<kernel_error>, bool& ended)
		{
			vm.get_user().location = rule_vm::operand_location{position.get_ip().get_cmd_set_index(), position.get_ip().get_index(), 0};

			vm.get_user().error = rule_design_error::exec__internal;
			ended = true;
		}
		static std::span<std::byte>* bytes(rule_vm::parsed_operand& operand)
		{
			return std::get_if<std::span<std::byte>>(&operand.access);
		}
		static bool compare_match(unsigned result, unsigned condition)
		{
			switch (condition)
			{
			case 0:
				return result == 0;
			case 1:
				return result == 1;
			case 2:
				return result == 0 || result == 1;
			case 3:
				return result == 3;
			case 4:
				return result == 0 || result == 3;
			case 5:
				return true;
			default:
				return false;
			}
		}
		static bool numeric(rule_desg_cmd_def_type op, std::uint64_t kind, std::span<std::byte> out, std::span<const std::byte> left, std::span<const std::byte> right)
		{
			const std::size_t width = out.size();

			if ((width != 1 && width != 2 && width != 4 && width != 8) || left.size() < width || right.size() < width || kind > 2)
				return false;
			const std::uint64_t a = read_unsigned(left.first(width));
			const std::uint64_t b = read_unsigned(right.first(width));

			if (kind == 2)
			{
				if (width != 4 && width != 8)
					return false;
				const double x = width == 4 ? static_cast<double>(std::bit_cast<float>(static_cast<std::uint32_t>(a))) : std::bit_cast<double>(a);
				const double y = width == 4 ? static_cast<double>(std::bit_cast<float>(static_cast<std::uint32_t>(b))) : std::bit_cast<double>(b);

				if (op == rule_desg_cmd_def_type::div && y == 0)
					return false;
				double value = 0;
				switch (op)
				{
				case rule_desg_cmd_def_type::add:
				{
					value = x + y;
					break;
				}
				case rule_desg_cmd_def_type::sub:
				{
					value = x - y;
					break;
				}
				case rule_desg_cmd_def_type::mul:
				{
					value = x * y;
					break;
				}
				case rule_desg_cmd_def_type::div:
				{
					value = x / y;
					break;
				}
				default:
				{
					return false;
				}
				}
				if (width == 4)
					write_unsigned(out, std::bit_cast<std::uint32_t>(static_cast<float>(value)));
				else
					write_unsigned(out, std::bit_cast<std::uint64_t>(value));
				return true;
			}
			std::uint64_t value = 0;
			switch (op)
			{
			case rule_desg_cmd_def_type::add:
			{
				value = a + b;
				break;
			}
			case rule_desg_cmd_def_type::sub:
			{
				value = a - b;
				break;
			}
			case rule_desg_cmd_def_type::mul:
			{
				value = a * b;
				break;
			}
			case rule_desg_cmd_def_type::div:
			{
				if (b == 0)
					return false;
				if (kind == 1)
				{
					const std::int64_t x = read_signed(left.first(width));
					const std::int64_t y = read_signed(right.first(width));

					if (x == std::numeric_limits<std::int64_t>::min() && y == -1)
						value = a;
					else
						value = std::bit_cast<std::uint64_t>(x / y);
				}
				else
				{
					value = a / b;
				}
				break;
			}
			default:
			{
				return false;
			}
			}
			write_unsigned(out, value);

			return true;
		}
		static bool compare_values(std::uint64_t kind, std::span<const std::byte> left, std::span<const std::byte> right, unsigned& result)
		{
			if (kind > 2 || left.empty() || right.empty())
				return false;
			if (left.size() > 8 || right.size() > 8)
			{
				const std::strong_ordering order = std::lexicographical_compare_three_way(left.begin(), left.end(), right.begin(), right.end());
				result = order == 0 ? 0 : order < 0 ? 3
				                                    : 1;
				return true;
			}
			if (kind == 0)
			{
				const std::uint64_t a = read_unsigned(left), b = read_unsigned(right);
				result = a == b ? 0 : a < b ? 3
				                            : 1;
			}
			else if (kind == 1)
			{
				const std::int64_t a = read_signed(left), b = read_signed(right);
				result = a == b ? 0 : a < b ? 3
				                            : 1;
			}
			else
			{
				if (left.size() != right.size() || (left.size() != 4 && left.size() != 8))
					return false;
				const std::uint64_t a = read_unsigned(left), b = read_unsigned(right);
				const double x = left.size() == 4 ? static_cast<double>(std::bit_cast<float>(static_cast<std::uint32_t>(a))) : std::bit_cast<double>(a);
				const double y = right.size() == 4 ? static_cast<double>(std::bit_cast<float>(static_cast<std::uint32_t>(b))) : std::bit_cast<double>(b);
				result = std::isnan(x) || std::isnan(y) ? 6 : x == y ? 0
				    : x < y                                          ? 3
				                                                     : 1;
			}

			return true;
		}
		static rule_vm::result<void> prepare(call_type& call, const rule_vm::operand& operand)
		{
			return std::visit([&](const auto& source) -> rule_vm::result<void>
			{
				using target_t = std::remove_cvref_t<decltype(source)>;
				if constexpr (std::is_same_v<target_t, rule_vm::immediate>)
				{
					return {};
				}
				else
				{
					target_t target = source;
					if constexpr (std::is_same_v<target_t, rule_vm::command_target>)
					{
						if (target.handle_type != rule_vm::command_mode::cmd_ptr)
						{
							rule_vm::result<rule_vm::command_view> existing = call.get_machine().get_command(target.ownership, target.index);

							if (existing)
							{
								target.type = existing->type.get();

								if (target.handle_type != rule_vm::command_mode::cmd_val)
									return {};
							}
							if (target.handle_type == rule_vm::command_mode::cmd_tgt)
								target.type = static_cast<rule_vm::command_type>(rule_desg_cmd_def_type::ret);
							if (target.handle_type != rule_vm::command_mode::cmd_val)
							{
								target.width = target.handle_type == rule_vm::command_mode::cmd_self ? 1 : 0;
								target.handle_type = rule_vm::command_mode::cmd_val;
							}
						}
					}
					else
					{
						auto owner = call.get_machine().get_variables().get(target.ownership);

						if (owner)
						{
							auto existing = owner->get().content.get(target.index);

							if (existing)
								target.type = existing->get().type;
						}
					}

					return call.allocate(target, false, false);
				}
			}, operand);
		}
		static response dispatch(call_type& call)
		{
			rule_vm::result<rule_vm::command_view> command = call.get_command();

			if (!command)
				return fail(call, command.error());
			const rule_desg_cmd_def_type type = static_cast<rule_desg_cmd_def_type>(command->type.get());
			const std::size_t required = type == rule_desg_cmd_def_type::ret ? 0 : type == rule_desg_cmd_def_type::mov                     ? 2
			    : type == rule_desg_cmd_def_type::call || type == rule_desg_cmd_def_type::alloc || type == rule_desg_cmd_def_type::dealloc ? 1
			                                                                                                                               : 3;
			if (command->content.size() != required)
				return fail(call, rule_design_error::exec__check_cmd);
			if (type == rule_desg_cmd_def_type::ret)
				return {rule_vm::control::invoke_end};
			const rule_vm::operand first = command->content[0];

			if (type == rule_desg_cmd_def_type::alloc || type == rule_desg_cmd_def_type::dealloc)
			{
				return std::visit([&](const auto& target) -> response
				{
					using target_t = std::remove_cvref_t<decltype(target)>;
					if constexpr (std::is_same_v<target_t, rule_vm::immediate>)
					{
						return fail(call);
					}
					else
					{
						if (target.width > TEXT_LIMIT || target.width > WORK_LIMIT - call.get_user().work)
							return fail(call, rule_design_error::exec__alloc);
						call.get_user().work += static_cast<std::size_t>(target.width);

						rule_vm::result<void> done = type == rule_desg_cmd_def_type::alloc ? prepare(call, first) : call.release(target);

						if (!done)
							return fail(call, done.error());
						return {};
					}
				}, first);
			}
			if (type == rule_desg_cmd_def_type::mov && std::holds_alternative<rule_vm::immediate>(first))
				return fail(call);
			std::array<rule_vm::allocation_request, 3> requests{};
			for (std::size_t operand_index = 0; operand_index < required; ++operand_index)
			{
				const bool valid = std::visit([&](const auto& target)
				{
					using target_t = std::remove_cvref_t<decltype(target)>;
					if constexpr (std::is_same_v<target_t, rule_vm::immediate>)
					{
						return true;
					}
					else
					{
						if (target.width > TEXT_LIMIT || target.width > WORK_LIMIT - call.get_user().work)
							return false;
						call.get_user().work += static_cast<std::size_t>(target.width);

						return true;
					}
				}, command->content[operand_index]);

				if (!valid)
					return fail(call, rule_design_error::exec__alloc);
				call.get_user().descriptors[operand_index] = command->content[operand_index];

				requests[operand_index] = {call.get_location(operand_index), false, false, false};
			}
			for (std::size_t operand_index = 0; operand_index < required; ++operand_index)
			{
				rule_vm::result<void> prepared = prepare(call, *call.get_user().descriptors[operand_index]);

				if (!prepared)
					return fail(call, prepared.error());
			}
			rule_vm::result<std::span<rule_vm::parse_slot>> parsed = call.parse_allocated_mul(std::span(requests).first(required), call.get_user().descriptors, call.get_user().output);

			if (!parsed)
				return fail(call, parsed.error());
			std::array<rule_vm::parse_slot, 3>& slots = call.get_user().output;

			if (type == rule_desg_cmd_def_type::mov)
			{
				const std::size_t need = std::visit([](const auto& view) -> std::size_t
				{
					using view_t = std::remove_cvref_t<decltype(view)>;
					if constexpr (std::is_same_v<view_t, rule_vm::erase_target>)
						return 0;
					else
						return view.size() * rule_vm::transform::encoded_size<typename view_t::element_type>;
				}, slots[1]->access);

				if (need > WORK_LIMIT)
					return fail(call);
				call.get_user().scratch.resize(need);

				rule_vm::result<rule_vm::write_report> written = call.write(*slots[0], *slots[1], call.get_user().scratch);

				if (!written)
					return fail(call, written.error());
				return {};
			}
			if (type == rule_desg_cmd_def_type::jmp || type == rule_desg_cmd_def_type::call)
			{
				const std::span<rule_vm::command_target>* targets = std::get_if<std::span<rule_vm::command_target>>(&slots[0]->access);

				if (targets == nullptr || targets->size() != 1)
					return fail(call, rule_design_error::exec__jump_target);
				const rule_vm::command_target target = (*targets)[0];

				if (type == rule_desg_cmd_def_type::jmp)
				{
					std::span<std::byte>* condition = bytes(*slots[1]);
					std::span<std::byte>* flag = bytes(*slots[2]);

					if (condition == nullptr || flag == nullptr || condition->empty() || flag->empty())
						return fail(call);
					const std::uint64_t condition_value = read_unsigned(*condition), flag_value = read_unsigned(*flag);

					if (condition_value > 5 || flag_value > 6)
						return fail(call);
					if (!compare_match(static_cast<unsigned>(flag_value), static_cast<unsigned>(condition_value)))
						return {};
				}

				return {type == rule_desg_cmd_def_type::call ? rule_vm::control::invoke : rule_vm::control::next, ip_type(target.ownership, target.index)};
			}
			std::span<std::byte>* out = bytes(*slots[0]);
			std::span<std::byte>* left = bytes(*slots[1]);
			std::span<std::byte>* right = bytes(*slots[2]);

			const rule_vm::variable_target* target = std::get_if<rule_vm::variable_target>(&first);

			if (out == nullptr || left == nullptr || right == nullptr || target == nullptr || out->empty())
				return fail(call);
			if (type == rule_desg_cmd_def_type::cmp)
			{
				unsigned value = 6;

				if (!compare_values(target->type, *left, *right, value))
					return fail(call);
				(*out)[0] = static_cast<std::byte>(value);
			}
			else if (!numeric(type, target->type, *out, *left, *right))
			{
				return fail(call, rule_design_error::exec__write_op);
			}

			return {};
		}
		void reset_execution()
		{
			this->user_.error = rule_design_error::none;

			this->user_.cause.reset();

			this->user_.location.reset();
			for (rule_vm::parse_slot& slot : this->user_.output)
				slot.reset();
			for (rule_vm::preparation_slot& descriptor : this->user_.descriptors)
				descriptor.reset();
			this->user_.steps = 0;
			this->user_.work = 0;
		}

	public:
		machine_type& get_kernel() noexcept
		{
			return this->kernel_;
		}
		const execution_state& status() const noexcept
		{
			return this->user_;
		}
		void set_step_limit(std::size_t limit) noexcept
		{
			this->user_.step_limit = limit;
		}
		ip_type entry() const noexcept
		{
			return this->entry_;
		}

	public:
		bool load_text(std::string_view source, text_error& error)
		{
			if (source.size() >= 3 && source.substr(0, 3) == "\xef\xbb\xbf")
				source.remove_prefix(3);
			std::size_t bad = 0;

			if (source.size() > TEXT_LIMIT || !rule_desg_text_utf8_valid(source, bad))
			{
				error.code = rule_design_error::text__utf8;
				error.line = 1;
				error.column = bad + 1;
				error.message = "UTF-8 or source-size validation failed";

				return false;
			}
			error = text_error(this->allocator_);

			rule_desg_text_parser<allocator_t> parser(this->allocator_);

			program_type program(this->allocator_);

			if (!parser.parse(source, program, error))
				return false;
			rule_desg prepared(this->allocator_);
			for (var_cont_data::var_mgr_index id : program.var_blocks)
				if (!prepared.kernel_.get_variables().add(id, false))
				{
					error.code = rule_design_error::text__var_load;
					error.message = "variable owner load failed";

					return false;
				}
			for (rule_vm::owner_index id : program.cmd_blocks)
				if (!prepared.kernel_.get_commands().add(id, false))
				{
					error.code = rule_design_error::text__cmd_load;
					error.message = "command owner load failed";

					return false;
				}
			for (const typename program_type::var_t& variable : program.vars)
				if (!prepared.kernel_.add_variable(variable.mgr, variable.index, variable.type, variable.begin, variable.bytes))
				{
					error.code = rule_design_error::text__var_load;
					error.message = "variable load failed";

					return false;
				}
			for (const typename program_type::cmd_t& command : program.cmds)
			{
				rule_desg_cmd_def_type type;

				if (!rule_desg_text_type(command.mnemonic, type) || !prepared.kernel_.add_command(command.mgr, command.index, static_cast<rule_vm::command_type>(type), command.ops))
				{
					error.code = rule_design_error::text__cmd_load;
					error.message = "command load failed";

					return false;
				}
			}
			if (!this->kernel_.copy_from(prepared.kernel_))
				return false;
			this->entry_ = ip_type(program.start_mgr, program.start_index);

			this->reset_execution();

			return true;
		}
		bool load_text_file(const std::filesystem::path& path, text_error& error)
		{
			error = text_error(this->allocator_);

			std::ifstream input(path, std::ios::binary);

			if (!input)
			{
				error.code = rule_design_error::text__file_open;
				error.message = "file open failed";

				return false;
			}
			std::string source;
			std::array<char, 4096> chunk{};
			while (input.read(chunk.data(), chunk.size()) || input.gcount() != 0)
			{
				const std::size_t count = static_cast<std::size_t>(input.gcount());

				if (count > TEXT_LIMIT - source.size())
				{
					error.code = rule_design_error::text__file_read;
					error.message = "file-size budget exceeded";

					return false;
				}
				source.append(chunk.data(), count);
			}
			if (input.bad())
			{
				error.code = rule_design_error::text__file_read;
				error.message = "file read failed";

				return false;
			}

			return this->load_text(source, error);
		}

	public:
		bool run(const ip_type& ip)
		{
			this->reset_execution();

			this->kernel_.run(ip);

			return this->user_.error == rule_design_error::none;
		}
		bool run_start()
		{
			return this->run(this->entry_);
		}
		bool resume(position_type& position)
		{
			this->reset_execution();

			this->kernel_.resume(position);

			return this->user_.error == rule_design_error::none;
		}

	public:
		bool copy_from(const rule_desg& source)
		{
			if (this == &source)
				return true;
			if (!this->kernel_.copy_from(source.kernel_))
				return false;
			this->entry_ = source.entry_;

			this->reset_execution();

			return true;
		}
		bool copy_to(rule_desg& other) const
		{
			return other.copy_from(*this);
		}
		bool move_from(rule_desg&& source)
		{
			if (this == &source)
				return true;
			if (!this->kernel_.move_from(std::move(source.kernel_)))
				return false;

			this->entry_ = std::exchange(source.entry_, ip_type{});

			this->reset_execution();
			source.reset_execution();

			return true;
		}
		bool move_to(rule_desg& other)
		{
			return other.move_from(std::move(*this));
		}
	};
}
