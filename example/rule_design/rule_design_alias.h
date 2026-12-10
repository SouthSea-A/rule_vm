#pragma once
#include "../../src/rule_kit.h"

namespace rule_design
{
	using rule_desg_cmd_op_type = rule_vm::command_mode;
	using rule_desg_cmd_mgr_index = rule_vm::owner_index;
	using rule_desg_cmd_type = rule_vm::command_type;
	using rule_desg_cmd_index = rule_vm::command_index;
	using rule_desg_cmd_op_index = rule_vm::operand_index;
	using rule_desg_var_op_type = rule_vm::variable_mode;
	using rule_desg_var_mgr_index = var_cont_data::var_mgr_index;
	using rule_desg_var_type = rule_vm::variable_type;
	using rule_desg_var_index = rule_vm::variable_index;
	using rule_desg_var_pos_index = var_cont_data::var_pos;
	using rule_desg_imm_op_type = rule_vm::immediate_kind;
	using rule_desg_op_imm = rule_vm::immediate;
	using rule_desg_op_var = rule_vm::variable_target;
	using rule_desg_op_cmd = rule_vm::command_target;
	using rule_desg_op = rule_vm::operand;
}
