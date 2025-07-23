/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "planner.h"
#include "explain_plan.h"

#include <memory>
#include <algorithm>
#include <vector>
#include <fstream>
#include <sstream>

#include "execution/executor_delete.h"
#include "execution/executor_index_scan.h"
#include "execution/executor_insert.h"
#include "execution/executor_nestedloop_join.h"
#include "execution/executor_projection.h"
#include "execution/executor_seq_scan.h"
#include "execution/executor_update.h"
#include "index/ix.h"
#include "record_printer.h"


/**
 * @brief 从CSV文件加载数据到指定表
 * @param file_path 数据文件路径
 * @param table_name 目标表名
 * @param context 事务上下文
 *
 * @note 此函数是load指令的核心实现，进行了大幅更新
 */
void Planner::load_data_from_file(const std::string& file_path, const std::string& table_name, Context* context) {
    // 1. 获取表元数据
    if (!sm_manager_->db_.is_table(table_name)) {
        throw TableNotFoundError(table_name);
    }
    TabMeta& table_meta = sm_manager_->db_.get_table(table_name);
    auto& cols_meta = table_meta.cols;

    // 2. 获取表的记录文件句柄 (RmFileHandle)
    if (sm_manager_->fhs_.find(table_name) == sm_manager_->fhs_.end()) {
         throw FileNotFoundError(table_name);
    }
    RmFileHandle* rfh = sm_manager_->fhs_.at(table_name).get();
    int record_size = rfh->get_file_hdr().record_size;

    // 3. 打开CSV文件
    std::ifstream data_file(file_path);
    if (!data_file.is_open()) {
        throw std::runtime_error("Cannot open data file: " + file_path);
    }

    std::string line;
    if (!std::getline(data_file, line)) {
        // 如果文件为空或只有一行，直接返回
        return; 
    }

    // 4. 分配一个用于序列化的临时缓冲区
    char* buffer = new char[record_size];
    int line_count = 0;

    while (std::getline(data_file, line)) {
        std::stringstream ss(line);
        std::string field;
        
        int current_offset = 0;
        for (const auto& col_meta : cols_meta) {
            if (!std::getline(ss, field, ',')) {
                delete[] buffer;
                throw std::runtime_error("CSV file format error at line " + std::to_string(line_count + 1));
            }
            
            // 5. 序列化
            try {
                switch (col_meta.type) {
                    case TYPE_INT: {
                        int int_val = std::stoi(field);
                        memcpy(buffer + current_offset, &int_val, sizeof(int));
                        break;
                    }
                    case TYPE_FLOAT: {
                        float float_val = std::stof(field);
                        memcpy(buffer + current_offset, &float_val, sizeof(float));
                        break;
                    }
                    case TYPE_STRING: {
                        int len_to_copy = std::min((int)field.length(), col_meta.len);
                        memcpy(buffer + current_offset, field.c_str(), len_to_copy);
                        if (len_to_copy < col_meta.len) {
                            memset(buffer + current_offset + len_to_copy, 0, col_meta.len - len_to_copy);
                        }
                        break;
                    }
                    default: break;
                }
            } catch (const std::exception& e) {
                 delete[] buffer;
                 throw std::runtime_error("CSV data type conversion error for value '" + field + "' at line " + std::to_string(line_count + 1));
            }
            current_offset += col_meta.len;
        }
        
        // 6. 调用底层的插入接口
        rfh->insert_record(buffer, context);
        line_count++;
    }

    // 7. 释放临时缓冲区
    delete[] buffer;
    
    // 写入成功信息到客户端
    std::string success_msg = "Loaded " + std::to_string(line_count) + " records into " + table_name + ".\n";
    memcpy(context->data_send_, success_msg.c_str(), success_msg.length());
    *context->offset_ = success_msg.length();
}

namespace {
std::vector<std::string> get_tables_from_plan(Plan* plan) {
    if (!plan) return {};
    if (auto scan_plan = dynamic_cast<ScanPlan*>(plan)) {
        return {scan_plan->tab_name_};
    }
    if (auto join_plan = dynamic_cast<JoinPlan*>(plan)) {
        auto left_tables = get_tables_from_plan(join_plan->left_.get());
        auto right_tables = get_tables_from_plan(join_plan->right_.get());
        // 合并并去重
        left_tables.insert(left_tables.end(), right_tables.begin(), right_tables.end());
        std::sort(left_tables.begin(), left_tables.end());
        left_tables.erase(std::unique(left_tables.begin(), left_tables.end()), left_tables.end());
        return left_tables;
    }
    if (plan->get_subplan()) {
        return get_tables_from_plan(plan->get_subplan().get());
    }
    return {};
}

std::vector<Condition> find_and_extract_join_conds(Plan* p1, Plan* p2, std::vector<Condition>& available_conds) {
    auto p1_tables = get_tables_from_plan(p1);
    auto p2_tables = get_tables_from_plan(p2);
    
    std::vector<Condition> found_conds;
    auto it = available_conds.begin();
    while (it != available_conds.end()) {
        if (it->is_rhs_val) {
            ++it;
            continue;
        }
        
        bool lhs_in_p1 = std::find(p1_tables.begin(), p1_tables.end(), it->lhs_col.tab_name) != p1_tables.end();
        bool rhs_in_p2 = std::find(p2_tables.begin(), p2_tables.end(), it->rhs_col.tab_name) != p2_tables.end();
        bool lhs_in_p2 = std::find(p2_tables.begin(), p2_tables.end(), it->lhs_col.tab_name) != p2_tables.end();
        bool rhs_in_p1 = std::find(p1_tables.begin(), p1_tables.end(), it->rhs_col.tab_name) != p1_tables.end();

        if ((lhs_in_p1 && rhs_in_p2) || (lhs_in_p2 && rhs_in_p1)) {
            found_conds.push_back(*it);
            it = available_conds.erase(it);
        } else {
            ++it;
        }
    }
    return found_conds;
}

long long estimate_cardinality(Plan* plan, SmManager* sm_manager) {
    if (!plan) return 0;

    if (auto scan_plan = dynamic_cast<ScanPlan*>(plan)) {
        // 调用 SmManager 的成员函数来获取表的基数
        return sm_manager->get_table_cardinality(scan_plan->tab_name_);
    }
    if (auto join_plan = dynamic_cast<JoinPlan*>(plan)) {
        long long left_card = estimate_cardinality(join_plan->left_.get(), sm_manager);
        long long right_card = estimate_cardinality(join_plan->right_.get(), sm_manager);
        // 简化模型：返回基数乘积并乘以一个选择率因子
        return static_cast<long long>(left_card * right_card * 0.1);
    }
    if (plan->get_subplan()) {
        return estimate_cardinality(plan->get_subplan().get(), sm_manager);
    }
    return 1;
}

// 将列节点转换为"表名.列名"字符串
std::string ast_col_to_string(const ast::Col* col) {
    if (col->tab_name.empty()) { return col->col_name; }
    return col->tab_name + "." + col->col_name;
}
// 带默认别名的版本，用于单表查询
std::string ast_col_to_string_ctx(const ast::Col* col, const std::string& default_alias) {
    if (!col->tab_name.empty()) {
        return col->tab_name + "." + col->col_name;
    }
    return default_alias + "." + col->col_name;
}
// 将AST中的值节点（整型、浮点型、字符串）转换为其字符串表示
std::string ast_value_to_string(const ast::Value* val) {
    if (auto* int_lit = dynamic_cast<const ast::IntLit*>(val)) { return std::to_string(int_lit->val); }
    if (auto* float_lit = dynamic_cast<const ast::FloatLit*>(val)) { return std::to_string(float_lit->val); }
    if (auto* str_lit = dynamic_cast<const ast::StringLit*>(val)) { return "'" + str_lit->val + "'"; }
    return "null";
}
// 将AST中的表达式节点（此处指列或值）转换为字符串
std::string ast_expr_to_string(const ast::Expr* expr) {
    if (auto* col = dynamic_cast<const ast::Col*>(expr)) { return ast_col_to_string(col); }
    if (auto* val = dynamic_cast<const ast::Value*>(expr)) { return ast_value_to_string(val); }
    return "";
}
// 带默认别名的表达式转换版本
std::string ast_expr_to_string_ctx(const ast::Expr* expr, const std::string& default_alias) {
    if (auto* col = dynamic_cast<const ast::Col*>(expr)) { return ast_col_to_string_ctx(col, default_alias); }
    if (auto* val = dynamic_cast<const ast::Value*>(expr)) { return ast_value_to_string(val); }
    return "";
}
// 将AST中的二元条件表达式转换为"左操作数 操作符 右操作数"格式的字符串
std::string ast_condition_to_string(const ast::BinaryExpr* cond) {
    std::string op;
    switch (cond->op) {
        case ast::SV_OP_EQ: op = "="; break; case ast::SV_OP_NE: op = "<>"; break;
        case ast::SV_OP_LT: op = "<"; break; case ast::SV_OP_GT: op = ">"; break;
        case ast::SV_OP_LE: op = "<="; break; case ast::SV_OP_GE: op = ">="; break;
    }
    
    return ast_col_to_string(cond->lhs.get()) + op + ast_expr_to_string(cond->rhs.get());
}
// 带默认别名的条件转换版本
std::string ast_condition_to_string_ctx(const ast::BinaryExpr* cond, const std::string& default_alias) {
    std::string op;
    switch (cond->op) {
        case ast::SV_OP_EQ: op = "="; break; case ast::SV_OP_NE: op = "<>"; break;
        case ast::SV_OP_LT: op = "<"; break; case ast::SV_OP_GT: op = ">"; break;
        case ast::SV_OP_LE: op = "<="; break; case ast::SV_OP_GE: op = ">="; break;
    }
    return ast_col_to_string_ctx(cond->lhs.get(), default_alias) + op + ast_expr_to_string_ctx(cond->rhs.get(), default_alias);
}

// 辅助函数：递归地、自上而下地计算每个节点需要输出的列
void push_down_projection(Plan* plan, std::vector<TabCol>& required_by_parent) {
    if (!plan) return;

    // 【核心修正】使用 vector 实现 order-preserving unique
    std::vector<TabCol> unique_reqs;
    for (const auto& col : required_by_parent) {
        bool found = false;
        for (const auto& unique_col : unique_reqs) {
            // 这里依赖于您为 TabCol 实现的 operator==
            if (unique_col == col) {
                found = true;
                break;
            }
        }
        if (!found) {
            unique_reqs.push_back(col);
        }
    }
    required_by_parent = unique_reqs;

    if (auto p = dynamic_cast<ProjectionPlan*>(plan)) {
        std::vector<TabCol> required_for_child;
        for (const auto& tab_col : p->sel_cols_) {
            if (tab_col.col_name != "*") {
                required_for_child.push_back(tab_col);
            }
        }
        push_down_projection(p->get_subplan().get(), required_for_child);
    } 
    else if (auto p = dynamic_cast<JoinPlan*>(plan)) {
        // Join 节点的需求 = 父节点的需求 + 自身连接条件的需求
        std::vector<TabCol> required = required_by_parent;
        for (const auto& cond : p->conds_) {
            required.push_back(cond.lhs_col);
            if (!cond.is_rhs_val) {
                required.push_back(cond.rhs_col);
            }
        }

        // 将需求分配给左、右子节点
        auto left_tables = get_tables_from_plan(p->left_.get());
        std::vector<TabCol> reqs_for_left, reqs_for_right;

        for (const auto& col : required) {
            bool found_in_left = false;
            for(const auto& table_name : left_tables) {
                if(col.tab_name == table_name) {
                    reqs_for_left.push_back(col);
                    found_in_left = true;
                    break;
                }
            }
            if(!found_in_left) {
                reqs_for_right.push_back(col);
            }
        }
        push_down_projection(p->left_.get(), reqs_for_left);
        push_down_projection(p->right_.get(), reqs_for_right);
    } 
    else if (auto p = dynamic_cast<ScanPlan*>(plan)) {
        // 到达叶子节点 ScanPlan，存储最终的列需求
        p->required_cols_ = required_by_parent;
    }
    // 其他算子简单地将需求透传给子节点
    else if (plan->get_subplan()) {
        push_down_projection(plan->get_subplan().get(), required_by_parent);
    }
}
}

// 从AST的FROM子句中构建表的别名到真实表名的映射
void Planner::build_alias_map(const ast::SelectStmt& ast, std::map<std::string, std::string>& alias_to_table) {
    alias_to_table.clear();
    
    for (const auto& tab_ref : ast.from) {
        alias_to_table[tab_ref->get_name()] = tab_ref->tab_name;
    }
}

// 从单个条件表达式中提取所有涉及的列名
void Planner::get_cols_from_cond(const ast::BinaryExpr* cond, std::vector<std::string>& cols) {
    cols.push_back(ast_col_to_string(cond->lhs.get()));
    if (auto* rhs_col = dynamic_cast<const ast::Col*>(cond->rhs.get())) {
        cols.push_back(ast_col_to_string(rhs_col));
    }
}

// 从单个条件表达式中提取所有涉及的表/别名
void Planner::get_tables_from_cond(const ast::BinaryExpr* cond, std::vector<std::string>& tables) {
    tables.clear();
    if (!cond->lhs->tab_name.empty()) { tables.push_back(cond->lhs->tab_name); }
    if (auto* rhs_col = dynamic_cast<const ast::Col*>(cond->rhs.get())) {
        if (!rhs_col->tab_name.empty()) { tables.push_back(rhs_col->tab_name); }
    }
    std::sort(tables.begin(), tables.end());
    tables.erase(std::unique(tables.begin(), tables.end()), tables.end());
}

// 从整个SELECT语句中提取所有用到的列
void Planner::get_all_required_cols(const ast::SelectStmt& ast, std::vector<std::string>& cols) {
    cols.clear();
    if (!ast.cols.empty()) { for (const auto& col : ast.cols) { cols.push_back(ast_col_to_string(col.get())); } }
    for (const auto& cond : ast.conds) { get_cols_from_cond(cond.get(), cols); }
    for (const auto& join : ast.jointree) { for (const auto& cond : join->conds) { get_cols_from_cond(cond.get(), cols); } }
    std::sort(cols.begin(), cols.end());
    cols.erase(std::unique(cols.begin(), cols.end()), cols.end());
}

// 获取所有表别名
void Planner::get_plan_aliases(const ExplainPlanNode* plan, std::vector<std::string>& aliases) {
    if(!plan) return;
    if (plan->type == ExplainPlanNode::Type::Scan) {
        auto scan_node = static_cast<const ExplainScanNode*>(plan);
        for(const auto& pair : alias_to_table_map_) if(pair.second == scan_node->table_name) { aliases.push_back(pair.first); return; }
    }
    for(const auto& child : plan->children) get_plan_aliases(child.get(), aliases);
}

// 获取所有真实表名
void Planner::get_plan_real_tables(const ExplainPlanNode* plan, std::vector<std::string>& real_names) {
    if(!plan) return;
    if (plan->type == ExplainPlanNode::Type::Scan) { real_names.push_back(static_cast<const ExplainScanNode*>(plan)->table_name); return; }
    for(const auto& child : plan->children) get_plan_real_tables(child.get(), real_names);
}

// 为单个表创建最底层的查询计划子树，进行“选择下推”和“投影下推”优化
std::unique_ptr<ExplainPlanNode> Planner::create_scan_subplan(const ast::TabRef* tab_ref, const ast::SelectStmt& ast, bool is_select_all) {
    const std::string& table_alias = tab_ref->get_name();
    const std::string& real_table_name = tab_ref->tab_name;
    std::unique_ptr<ExplainPlanNode> current_node = std::make_unique<ExplainScanNode>(real_table_name);

    // 选择下推 (Selection Pushdown)
    std::vector<std::string> filters;
    for (const auto& cond : ast.conds) {
        std::vector<std::string> cond_tables;
        get_tables_from_cond(cond.get(), cond_tables);
        if (cond_tables.size() == 1 && cond_tables[0] == table_alias) {
            filters.push_back(ast_condition_to_string(cond.get()));
        }
    }
    
    if (!filters.empty()) {
        auto filter_node = std::make_unique<ExplainFilterNode>(filters);
        filter_node->children.push_back(std::move(current_node));
        current_node = std::move(filter_node);
    }

    // 投影下推(Projection Pushdown)
    if (!is_select_all) {
        std::vector<std::string> cols_for_upward;
        for (const auto& join : ast.jointree) for (const auto& cond : join->conds) {
            if (cond->lhs->tab_name == table_alias) cols_for_upward.push_back(ast_col_to_string(cond->lhs.get()));
            if (auto rhs_col = dynamic_cast<const ast::Col*>(cond->rhs.get())) if(rhs_col->tab_name == table_alias) cols_for_upward.push_back(ast_col_to_string(rhs_col));
        }
        for (const auto& col : ast.cols) if (col->tab_name == table_alias) cols_for_upward.push_back(ast_col_to_string(col.get()));
        
        // 去重和排序
        std::sort(cols_for_upward.begin(), cols_for_upward.end());
        cols_for_upward.erase(std::unique(cols_for_upward.begin(), cols_for_upward.end()), cols_for_upward.end());
        
        if (!cols_for_upward.empty()) {
            auto proj_node = std::make_unique<ExplainProjectNode>(cols_for_upward);
            proj_node->children.push_back(std::move(current_node));
            current_node = std::move(proj_node);
        }
    }
    return current_node;
}

// 主入口函数, 创建一个带优化的查询计划树 Explain Plan Tree
std::unique_ptr<ExplainPlanNode> Planner::CreateExplainPlan(const ast::SelectStmt& ast) {
    alias_to_table_map_.clear();
    for (const auto& tab_ref : ast.from) { alias_to_table_map_[tab_ref->get_name()] = tab_ref->tab_name; }
    if (ast.from.empty()) return nullptr;

    bool is_select_all = ast.cols.empty();
    
    // 单表查询
    if (ast.from.size() == 1) {
        const auto& tab_ref = ast.from[0];
        const std::string& table_alias = tab_ref->get_name();
        const std::string& real_table_name = tab_ref->tab_name;

        std::vector<std::string> proj_cols;
        if (is_select_all) {
            proj_cols.push_back("*");
        } else {
            for (const auto& col : ast.cols) {
                proj_cols.push_back(ast_col_to_string_ctx(col.get(), table_alias));
            }
        }
        auto root_plan = std::make_unique<ExplainProjectNode>(proj_cols);

        std::unique_ptr<ExplainPlanNode> current_node = std::make_unique<ExplainScanNode>(real_table_name);

        if (!ast.conds.empty()) {
            std::vector<std::string> filters;
            for (const auto& cond : ast.conds) {
                filters.push_back(ast_condition_to_string_ctx(cond.get(), table_alias));
            }
            auto filter_node = std::make_unique<ExplainFilterNode>(filters);
            filter_node->children.push_back(std::move(current_node));
            current_node = std::move(filter_node);
        }

        root_plan->children.push_back(std::move(current_node));
        return root_plan;
    }

    // 多表查询:使用左深树贪心算法
    std::vector<std::unique_ptr<ExplainPlanNode>> plans_to_join;
    for (const auto& ref : ast.from) { plans_to_join.push_back(create_scan_subplan(ref.get(), ast, is_select_all)); }
    
    if (plans_to_join.size() <= 1) {
        std::unique_ptr<ExplainPlanNode> final_plan = plans_to_join.empty() ? nullptr : std::move(plans_to_join[0]);
        std::vector<std::string> final_proj_cols;
        if(is_select_all) final_proj_cols.push_back("*"); 
        else for(const auto& col : ast.cols) final_proj_cols.push_back(ast_col_to_string(col.get()));
        
        auto root_plan = std::make_unique<ExplainProjectNode>(final_proj_cols);
        if(final_plan) root_plan->children.push_back(std::move(final_plan));
        return root_plan;
    }

    auto available_joins = ast.jointree;
    auto find_and_remove_join_conds = [&](const std::vector<std::string>& left_aliases, const std::vector<std::string>& right_aliases, auto& joins) {
        std::vector<std::string> found_conds;
        auto it = joins.begin();
        while (it != joins.end()) {
            std::vector<std::string> cond_aliases;
            get_tables_from_cond((*it)->conds[0].get(), cond_aliases);
            if (cond_aliases.size() < 2) { ++it; continue; }
            
            bool first_in_left = std::find(left_aliases.begin(), left_aliases.end(), cond_aliases[0]) != left_aliases.end();
            bool second_in_right = std::find(right_aliases.begin(), right_aliases.end(), cond_aliases[1]) != right_aliases.end();
            bool first_in_right = std::find(right_aliases.begin(), right_aliases.end(), cond_aliases[0]) != right_aliases.end();
            bool second_in_left = std::find(left_aliases.begin(), left_aliases.end(), cond_aliases[1]) != left_aliases.end();

            if ((first_in_left && second_in_right) || (first_in_right && second_in_left)) {
                found_conds.push_back(ast_condition_to_string((*it)->conds[0].get()));
                it = joins.erase(it);
            } else {
                ++it;
            }
        }
        return found_conds;
    };
    
    int min1_idx = -1, min2_idx = -1;
    long long min1_card = -1, min2_card = -1;
    for (size_t i = 0; i < plans_to_join.size(); ++i) {
        std::vector<std::string> tables;
        get_plan_real_tables(plans_to_join[i].get(), tables);
        long long current_card = sm_manager_->get_table_cardinality(tables[0]);
        if (min1_idx == -1 || current_card < min1_card) {
            min2_idx = min1_idx;
            min2_card = min1_card;
            min1_idx = i;
            min1_card = current_card;
        } else if (min2_idx == -1 || current_card < min2_card) {
            min2_idx = i;
            min2_card = current_card;
        }
    }
    
    if (min1_idx > min2_idx) std::swap(min1_idx, min2_idx);
    
    std::unique_ptr<ExplainPlanNode> p1 = std::move(plans_to_join[min1_idx]);
    plans_to_join.erase(plans_to_join.begin() + min1_idx);
    std::unique_ptr<ExplainPlanNode> p2 = std::move(plans_to_join[min2_idx - 1]);
    plans_to_join.erase(plans_to_join.begin() + (min2_idx - 1));

    std::vector<std::string> p1_aliases, p2_aliases, initial_tables;
    get_plan_aliases(p1.get(), p1_aliases);
    get_plan_aliases(p2.get(), p2_aliases);
    get_plan_real_tables(p1.get(), initial_tables);
    get_plan_real_tables(p2.get(), initial_tables);
    auto initial_conds = find_and_remove_join_conds(p1_aliases, p2_aliases, available_joins);
    
    // 调试
    // 模拟 planner 的决策
    // std::string join_type_str = "NestedLoop";
    // bool is_equi_join = !initial_conds.empty() && initial_conds[0].find('=') != std::string::npos;
    // if(is_equi_join) {
    //     join_type_str = "Hash";
    // }
    // auto current_join_tree = std::make_unique<ExplainJoinNode>(join_type_str, initial_tables, initial_conds);
    
    auto current_join_tree = std::make_unique<ExplainJoinNode>(initial_tables, initial_conds);
    current_join_tree->children.push_back(std::move(p1));
    current_join_tree->children.push_back(std::move(p2));
    
    while (!plans_to_join.empty()) {
        int best_plan_idx = -1;
        long long min_cost = -1;
        std::vector<std::string> tree_aliases;
        get_plan_aliases(current_join_tree.get(), tree_aliases);
        
        long long tree_cardinality = 1;
        {
            std::vector<std::string> tables_in_tree;
            get_plan_real_tables(current_join_tree.get(), tables_in_tree);
            for(const auto& t : tables_in_tree) tree_cardinality *= sm_manager_->get_table_cardinality(t);
        }

        for (size_t i = 0; i < plans_to_join.size(); ++i) {
            std::vector<std::string> next_table_vec;
            get_plan_real_tables(plans_to_join[i].get(), next_table_vec);
            long long next_card = sm_manager_->get_table_cardinality(next_table_vec[0]);
            long long cost = tree_cardinality * next_card;
            if (best_plan_idx == -1 || cost < min_cost) {
                min_cost = cost;
                best_plan_idx = i;
            }
        }

        auto next_plan = std::move(plans_to_join[best_plan_idx]);
        plans_to_join.erase(plans_to_join.begin() + best_plan_idx);

        std::vector<std::string> next_aliases, new_tables;
        get_plan_aliases(next_plan.get(), next_aliases);
        get_plan_real_tables(current_join_tree.get(), new_tables);
        get_plan_real_tables(next_plan.get(), new_tables);
        

        auto new_conds = find_and_remove_join_conds(tree_aliases, next_aliases, available_joins);
        
        // 调试
        // 同样模拟 planner 的决策
        // std::string join_type_str = "NestedLoop";
        // bool is_equi_join = !new_conds.empty() && new_conds[0].find('=') != std::string::npos;
        // if(is_equi_join) {
        //     join_type_str = "Hash";
        // }
        // auto new_root = std::make_unique<ExplainJoinNode>(join_type_str, new_tables, new_conds);
        
        auto new_root = std::make_unique<ExplainJoinNode>(new_tables, new_conds);
        new_root->children.push_back(std::move(current_join_tree));
        new_root->children.push_back(std::move(next_plan));
        current_join_tree = std::move(new_root);
    }
    
    std::vector<std::string> final_proj_cols;
    if(is_select_all) final_proj_cols.push_back("*"); 
    else for(const auto& col : ast.cols) final_proj_cols.push_back(ast_col_to_string(col.get()));
    
    auto root_plan = std::make_unique<ExplainProjectNode>(final_proj_cols);
    root_plan->children.push_back(std::move(current_join_tree));

    return root_plan;
}

// 目前的索引匹配规则为：完全匹配索引字段，且全部为单点查询，不会自动调整where条件的顺序
bool Planner::get_index_cols(std::string tab_name, std::vector<Condition> curr_conds, std::vector<std::string> &index_col_names) {
    index_col_names.clear();
    for (auto &cond : curr_conds) {
        if (cond.is_rhs_val && cond.op == OP_EQ && cond.lhs_col.tab_name.compare(tab_name) == 0)
            index_col_names.push_back(cond.lhs_col.col_name);
    }
    TabMeta &tab = sm_manager_->db_.get_table(tab_name);
    if (tab.is_index(index_col_names)) return true;
    return false;
}

bool Planner::get_index_cols_left(std::string tab_name, std::vector<Condition> curr_conds, std::vector<std::string> &index_col_names, std::vector<Condition> &left_conds) {
    struct MatchState {
        bool matched;
        size_t condId;
    };
    TabMeta &table = sm_manager_->db_.get_table(tab_name);
    if (curr_conds.empty() || table.indexes.empty())
        return false;
    index_col_names.clear();
    unsigned long max = 0;
    for (auto &indexMeta : table.indexes) {
        std::vector<std::string> middleColomnNames;
        for (const ColMeta &col : indexMeta.cols) {
            middleColomnNames.push_back(col.name);
        }
        std::vector<MatchState> isEqual(middleColomnNames.size(), {false, static_cast<size_t>(-1)});
        std::vector<MatchState> isNotEqual(middleColomnNames.size(), {false, static_cast<size_t>(-1)});
        unsigned long i = 0;
        for (auto &cond : curr_conds) {
            auto it = std::find(middleColomnNames.begin(), middleColomnNames.end(), cond.lhs_col.col_name);
            if (it == middleColomnNames.end()) continue;
            unsigned long position = std::distance(middleColomnNames.begin(), std::find(middleColomnNames.begin(), middleColomnNames.end(), cond.lhs_col.col_name));
            if (cond.op == OP_EQ) {
                isEqual[position] = {true, i};
            } else if (cond.op == OP_NE) {
                continue;
            } else {
                isNotEqual[position] = {true, i};
            }
            i++;
        }
        unsigned long curPosition = 0;
        unsigned long isNotPosition = 0;
        bool isBetween = false;
        while (curPosition < middleColomnNames.size()) {
            if (!isEqual[curPosition].matched) {
                break;
            }
            curPosition++;
        }
        while (curPosition < middleColomnNames.size()) {
            if (!isNotEqual[isNotPosition + curPosition].matched) {
                break;
            }
            isBetween = true;
            isNotPosition++;
        }
        if (curPosition > max) {
            max = curPosition;
            index_col_names = std::move(middleColomnNames);
            left_conds.clear();
            if (isBetween) {
                for (unsigned long i = 0; i < curPosition; i++) {
                    left_conds.push_back(curr_conds[isEqual[i].condId]);
                }
                for (unsigned long i = 0; i < isNotPosition; i++) {
                    left_conds.push_back(curr_conds[isNotEqual[i + curPosition].condId]);
                }
            } else {
                for (unsigned long i = 0; i < curPosition; i++) {
                    left_conds.push_back(curr_conds[isEqual[i].condId]);
                }
            }
        }
        middleColomnNames.clear();
    }
    return !index_col_names.empty();
}

/**
 * @brief 表算子条件谓词生成
 *
 * @param conds 条件
 * @param tab_names 表名
 * @return std::vector<Condition>
 */
std::vector<Condition> pop_conds(std::vector<Condition> &conds, std::string tab_names) {
    // auto has_tab = [&](const std::string &tab_name) {
    //     return std::find(tab_names.begin(), tab_names.end(), tab_name) != tab_names.end();
    // };
    std::vector<Condition> solved_conds;
    auto it = conds.begin();
    while (it != conds.end()) {
        if ((tab_names.compare(it->lhs_col.tab_name) == 0 && it->is_rhs_val) || (it->lhs_col.tab_name.compare(it->rhs_col.tab_name) == 0)) {
            solved_conds.emplace_back(std::move(*it));
            it = conds.erase(it);
        } else {
            it++;
        }
    }
    return solved_conds;
}

int push_conds(Condition *cond, std::shared_ptr<Plan> plan) {
    if (auto x = std::dynamic_pointer_cast<ScanPlan>(plan)) {
        if (x->tab_name_.compare(cond->lhs_col.tab_name) == 0) {
            return 1;
        } else if (x->tab_name_.compare(cond->rhs_col.tab_name) == 0) {
            return 2;
        } else {
            return 0;
        }
    } else if (auto x = std::dynamic_pointer_cast<JoinPlan>(plan)) {
        int left_res = push_conds(cond, x->left_);
        // 条件已经下推到左子节点
        if (left_res == 3) {
            return 3;
        }
        int right_res = push_conds(cond, x->right_);
        // 条件已经下推到右子节点
        if (right_res == 3) {
            return 3;
        }
        // 左子节点或右子节点有一个没有匹配到条件的列
        if (left_res == 0 || right_res == 0) {
            return left_res + right_res;
        }
        // 左子节点匹配到条件的右边
        if (left_res == 2) {
            // 需要将左右两边的条件变换位置
            std::map<CompOp, CompOp> swap_op = {
                {OP_EQ, OP_EQ},
                {OP_NE, OP_NE},
                {OP_LT, OP_GT},
                {OP_GT, OP_LT},
                {OP_LE, OP_GE},
                {OP_GE, OP_LE},
            };
            std::swap(cond->lhs_col, cond->rhs_col);
            cond->op = swap_op.at(cond->op);
        }
        x->conds_.emplace_back(std::move(*cond));
        return 3;
    }
    return false;
}

std::shared_ptr<Plan> pop_scan(int *scantbl, std::string table, std::vector<std::string> &joined_tables,
                               std::vector<std::shared_ptr<Plan>> plans) {
    for (size_t i = 0; i < plans.size(); i++) {
        auto x = std::dynamic_pointer_cast<ScanPlan>(plans[i]);
        if (x->tab_name_.compare(table) == 0) {
            scantbl[i] = 1;
            joined_tables.emplace_back(x->tab_name_);
            return plans[i];
        }
    }
    return nullptr;
}

std::shared_ptr<Query> Planner::logical_optimization(std::shared_ptr<Query> query, Context *context) {
    // TODO 实现逻辑优化规则

    return query;
}

std::shared_ptr<Plan> Planner::physical_optimization(std::shared_ptr<Query> query, Context *context) {
    std::shared_ptr<Plan> plan = make_one_rel(query);

    // 其他物理优化

    // 处理orderby
    plan = generate_sort_plan(query, std::move(plan));

    return plan;
}

// std::shared_ptr<Plan> Planner::make_one_rel(std::shared_ptr<Query> query) {
//     auto x = std::dynamic_pointer_cast<ast::SelectStmt>(query->parse);
//     std::vector<std::string> tables = query->tables;
//     // // Scan table , 生成表算子列表tab_nodes
//     std::vector<std::shared_ptr<Plan>> table_scan_executors(tables.size());
//     for (size_t i = 0; i < tables.size(); i++) {
//         auto curr_conds = pop_conds(query->conds, tables[i]);
//         // int index_no = get_indexNo(tables[i], curr_conds);
//         std::vector<std::string> index_col_names;
//         std::vector<Condition> left_cols;
//         bool index_exist = get_index_cols_left(tables[i], curr_conds, index_col_names, left_cols);
//         // bool index_exist = get_index_cols(tables[i], curr_conds, index_col_names);
//         if (index_exist == false) {  // 该表没有索引
//             index_col_names.clear();
//             table_scan_executors[i] =
//                 std::make_shared<ScanPlan>(T_SeqScan, sm_manager_, tables[i], curr_conds, index_col_names);
//         } else {  // 存在索引
//             table_scan_executors[i] =
//                 std::make_shared<ScanPlan>(T_IndexScan, sm_manager_, tables[i], left_cols, index_col_names);
//         }
//     }
//     // 只有一个表，不需要join。
//     if (tables.size() == 1) {
//         return table_scan_executors[0];
//     }
//     // 获取where条件
//     auto conds = std::move(query->conds);
//     std::shared_ptr<Plan> table_join_executors;

//     int scantbl[tables.size()];
//     for (size_t i = 0; i < tables.size(); i++) {
//         scantbl[i] = -1;
//     }

//     // 测试semi join
//     auto jointree = std::move(query->jointree);

//     // FIXME: 大于两个表的多表连接怎么办？
//     auto join = jointree.back();
//     if (join->type == SEMI_JOIN) {
//         std::vector<Condition> joinconds;
//         get_clause(join->conds, joinconds);
//         auto joinconds_it = joinconds.begin();
//         std::cout << "joinconds.size() = " << joinconds.size() << std::endl;
//         while (joinconds_it != joinconds.end()) {
//             std::vector<Condition> join_conds{*joinconds_it};
//             std::vector<std::string> joined_tables(tables.size());
//             std::shared_ptr<Plan> left, right;

//             left = pop_scan(scantbl, joinconds_it->lhs_col.tab_name, joined_tables, table_scan_executors);
//             right = pop_scan(scantbl, joinconds_it->rhs_col.tab_name, joined_tables, table_scan_executors);
//             table_join_executors = std::make_shared<JoinPlan>(T_SemiJoin, std::move(left), std::move(right), join_conds, SEMI_JOIN);
//             // joinconds_it = conds.erase(it);
//             break;
//         }
//         //连接剩余表
//         for (size_t i = 0; i < tables.size(); i++) {
//             if (scantbl[i] == -1) {
//                 table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(table_scan_executors[i]),
//                                                                   std::move(table_join_executors), std::vector<Condition>());
//             }
//         }

//         return table_join_executors;
//     }

//     // 测试semi join结束

//     // 假设在ast中已经添加了jointree，这里需要修改的逻辑是，先处理jointree，然后再考虑剩下的部分
//     if (conds.size() >= 1) {
//         // 有连接条件

//         // 根据连接条件，生成第一层join
//         std::vector<std::string> joined_tables(tables.size());
//         auto it = conds.begin();
//         while (it != conds.end()) {
//             std::shared_ptr<Plan> left, right;
//             left = pop_scan(scantbl, it->lhs_col.tab_name, joined_tables, table_scan_executors);
//             right = pop_scan(scantbl, it->rhs_col.tab_name, joined_tables, table_scan_executors);
//             std::vector<Condition> join_conds{*it};
//             // 建立join
//             //  判断使用哪种join方式
//             if (enable_nestedloop_join && enable_sortmerge_join) {
//                 // 默认nested loop join
//                 table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(left), std::move(right), join_conds);
//             } else if (enable_nestedloop_join) {
//                 table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(left), std::move(right), join_conds);
//             } else if (enable_sortmerge_join) {
//                 table_join_executors = std::make_shared<JoinPlan>(T_SortMerge, std::move(left), std::move(right), join_conds);
//             } else {
//                 // error
//                 throw RMDBError("No join executor selected!");
//             }

//             // table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(left), std::move(right), join_conds);
//             it = conds.erase(it);
//             break;
//         }

//         // 根据连接条件，生成第2-n层join
//         it = conds.begin();
//         while (it != conds.end()) {
//             std::shared_ptr<Plan> left_need_to_join_executors = nullptr;
//             std::shared_ptr<Plan> right_need_to_join_executors = nullptr;
//             bool isneedreverse = false;
//             if (std::find(joined_tables.begin(), joined_tables.end(), it->lhs_col.tab_name) == joined_tables.end()) {
//                 left_need_to_join_executors = pop_scan(scantbl, it->lhs_col.tab_name, joined_tables, table_scan_executors);
//             }
//             if (std::find(joined_tables.begin(), joined_tables.end(), it->rhs_col.tab_name) == joined_tables.end()) {
//                 right_need_to_join_executors = pop_scan(scantbl, it->rhs_col.tab_name, joined_tables, table_scan_executors);
//                 isneedreverse = true;
//             }

//             if (left_need_to_join_executors != nullptr && right_need_to_join_executors != nullptr) {
//                 std::vector<Condition> join_conds{*it};
//                 std::shared_ptr<Plan> temp_join_executors = std::make_shared<JoinPlan>(T_NestLoop,
//                                                                                        std::move(left_need_to_join_executors),
//                                                                                        std::move(right_need_to_join_executors),
//                                                                                        join_conds);
//                 table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(temp_join_executors),
//                                                                   std::move(table_join_executors),
//                                                                   std::vector<Condition>());
//             } else if (left_need_to_join_executors != nullptr || right_need_to_join_executors != nullptr) {
//                 if (isneedreverse) {
//                     std::map<CompOp, CompOp> swap_op = {
//                         {OP_EQ, OP_EQ},
//                         {OP_NE, OP_NE},
//                         {OP_LT, OP_GT},
//                         {OP_GT, OP_LT},
//                         {OP_LE, OP_GE},
//                         {OP_GE, OP_LE},
//                     };
//                     std::swap(it->lhs_col, it->rhs_col);
//                     it->op = swap_op.at(it->op);
//                     left_need_to_join_executors = std::move(right_need_to_join_executors);
//                 }
//                 std::vector<Condition> join_conds{*it};
//                 table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(left_need_to_join_executors),
//                                                                   std::move(table_join_executors), join_conds);
//             } else {
//                 push_conds(std::move(&(*it)), table_join_executors);
//             }
//             it = conds.erase(it);
//         }
//     } else {
//         table_join_executors = table_scan_executors[0];
//         scantbl[0] = 1;
//     }

//     // 连接剩余表
//     for (size_t i = 0; i < tables.size(); i++) {
//         if (scantbl[i] == -1) {
//             table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(table_scan_executors[i]),
//                                                               std::move(table_join_executors), std::vector<Condition>());
//         }
//     }

//     return table_join_executors;
// }
std::shared_ptr<Plan> Planner::make_one_rel(std::shared_ptr<Query> query) {
    auto x = std::dynamic_pointer_cast<ast::SelectStmt>(query->parse);
    
    // 步骤1：为每个表创建初始的ScanPlan，并进行谓词下推（此部分逻辑来自你的原代码，是正确的）
    std::vector<std::shared_ptr<Plan>> plans;
    for (const auto& table_name : query->tables) {
        auto curr_conds = pop_conds(query->conds, table_name);
        std::vector<std::string> index_col_names;
        std::vector<Condition> left_conds = curr_conds; // get_index_cols_left会修改传入的vector，先备份
        bool index_exist = get_index_cols_left(table_name, left_conds, index_col_names, curr_conds);

        if (index_exist) {
            plans.push_back(std::make_shared<ScanPlan>(T_IndexScan, sm_manager_, table_name, curr_conds, index_col_names));
        } else {
            plans.push_back(std::make_shared<ScanPlan>(T_SeqScan, sm_manager_, table_name, left_conds, std::vector<std::string>()));
        }
    }
    
    // 如果只有一个表，直接返回
    if (plans.size() <= 1) {
        return plans.empty() ? nullptr : plans[0];
    }

    // 剩下的 query->conds 都是连接条件
    // std::vector<Condition> join_conds = std::move(query->conds);

    // 将 WHERE 子句中的条件 和 JOIN ON 子句中的条件合并
    std::vector<Condition> join_conds = std::move(query->conds);
    for (const auto& join_expr : query->jointree) {
        std::vector<Condition> on_conds;
        // get_clause 是您已有的函数，用于将AST条件转换为Condition结构体
        get_clause(join_expr->conds, on_conds);
        join_conds.insert(join_conds.end(), on_conds.begin(), on_conds.end());
    }

    // 步骤2：贪心循环，每次找代价最低的连接，直到只剩一个计划
    while (plans.size() > 1) {
        int best_i = -1, best_j = -1;
        long double lowest_cost = -1.0;
        
        // 步骤2a: 在所有可能的计划对中，寻找代价最低的连接
        for (size_t i = 0; i < plans.size(); ++i) {
            for (size_t j = i + 1; j < plans.size(); ++j) {
                // 检查是否存在连接这两个计划的条件
                bool can_join_with_cond = false;
                auto p1_tables = get_tables_from_plan(plans[i].get());
                auto p2_tables = get_tables_from_plan(plans[j].get());

                for(const auto& cond : join_conds) {
                    if (cond.is_rhs_val) continue;
                    bool lhs_in_p1 = std::find(p1_tables.begin(), p1_tables.end(), cond.lhs_col.tab_name) != p1_tables.end();
                    bool rhs_in_p2 = std::find(p2_tables.begin(), p2_tables.end(), cond.rhs_col.tab_name) != p2_tables.end();
                    bool lhs_in_p2 = std::find(p2_tables.begin(), p2_tables.end(), cond.lhs_col.tab_name) != p2_tables.end();
                    bool rhs_in_p1 = std::find(p1_tables.begin(), p1_tables.end(), cond.rhs_col.tab_name) != p1_tables.end();
                    if ((lhs_in_p1 && rhs_in_p2) || (lhs_in_p2 && rhs_in_p1)) {
                        can_join_with_cond = true;
                        break;
                    }
                }
                
                // 计算代价
                long double cost = static_cast<long double>(estimate_cardinality(plans[i].get(), sm_manager_)) *
                                   static_cast<long double>(estimate_cardinality(plans[j].get(), sm_manager_));
                
                // 如果没有连接条件，这是一个笛卡尔积，给予极高的代价惩罚
                if (!can_join_with_cond) {
                    cost *= 100.0; // 惩罚因子
                }
                
                if (best_i == -1 || cost < lowest_cost) {
                    lowest_cost = cost;
                    best_i = i;
                    best_j = j;
                }
            }
        }
        
        if (best_i > best_j) std::swap(best_i, best_j);

        auto left_plan = plans[best_i];
        auto right_plan = plans[best_j];

        // 步骤2b: 抽取出用于连接的条件
        auto current_join_conds = find_and_extract_join_conds(left_plan.get(), right_plan.get(), join_conds);
        
        // 优化：将基数较小的表作为内表（右侧），对NestedLoopJoin有利
        if (estimate_cardinality(left_plan.get(), sm_manager_) > estimate_cardinality(right_plan.get(), sm_manager_)) {
            std::swap(left_plan, right_plan);
        }

        // ======================= 【在这里加入关键的修复代码】 =======================
        // 检查并修正连接条件的方向，使其与物理计划的左右顺序一致
        if (!current_join_conds.empty()) {
            auto left_tables = get_tables_from_plan(left_plan.get());
            // 检查第一个条件的左操作数是否真的属于左边的计划
            bool lhs_on_left = std::find(left_tables.begin(), left_tables.end(), current_join_conds[0].lhs_col.tab_name) != left_tables.end();
            
            if (!lhs_on_left) {
                // 如果不属于，说明物理计划被交换了，而条件没有，所以需要翻转所有条件
                std::map<CompOp, CompOp> swap_op = {
                    {OP_EQ, OP_EQ}, {OP_NE, OP_NE},
                    {OP_LT, OP_GT}, {OP_GT, OP_LT},
                    {OP_LE, OP_GE}, {OP_GE, OP_LE}
                };
                for (auto& cond : current_join_conds) {
                    std::swap(cond.lhs_col, cond.rhs_col);
                    cond.op = swap_op.at(cond.op);
                }
            }
        }
        // ====================================================================

        
        // 步骤2c: 创建新的JoinPlan
        // auto new_join_plan = std::make_shared<JoinPlan>(T_NestLoop, left_plan, right_plan, current_join_conds);
        
        // 步骤2c: 根据条件智能选择 Join 算法的 PlanTag
        PlanTag join_plan_tag = T_NestLoop; // 默认使用 NestedLoopJoin

        // 检查是否是等值连接。我们假设第一个连接条件决定了连接类型。
        // TPC-C中的连接基本都是单条件的等值连接。
        bool is_equi_join = !current_join_conds.empty() && current_join_conds[0].op == OP_EQ;

        if (is_equi_join) {
            // 如果是等值连接，就选择 T_HashJoin
            join_plan_tag = T_HashJoin;
        }
        
        // 创建新的JoinPlan，并传入我们刚刚选择的 PlanTag
        auto new_join_plan = std::make_shared<JoinPlan>(
            join_plan_tag, // <--- 使用我们选择的Tag
            left_plan,
            right_plan,
            current_join_conds
        );
        // 步骤2d: 更新待连接计划列表
        plans.erase(plans.begin() + best_j); // 先删除索引大的
        plans.erase(plans.begin() + best_i); // 再删除索引小的
        plans.push_back(new_join_plan);
    }
    
    std::shared_ptr<Plan> final_plan = plans[0];
    
    // 如果还有剩余的连接条件（通常是笛卡尔积的条件），将它们附加到顶层Join
    if (!join_conds.empty()) {
        if (auto top_join = std::dynamic_pointer_cast<JoinPlan>(final_plan)) {
            top_join->conds_.insert(top_join->conds_.end(), join_conds.begin(), join_conds.end());
        }
    }

    return final_plan;
}


std::shared_ptr<Plan> Planner::generate_sort_plan(std::shared_ptr<Query> query, std::shared_ptr<Plan> plan) {
    auto x = std::dynamic_pointer_cast<ast::SelectStmt>(query->parse);
    if (!x->order || x->order->items.empty()) {
        return plan;
    }
    return std::make_shared<SortPlan>(T_Sort, std::move(plan), x->order);
}

/**
 * @brief select plan 生成
 *
 * @param sel_cols select plan 选取的列
 * @param tab_names select plan 目标的表
 * @param conds select plan 选取条件
 */
std::shared_ptr<Plan> Planner::generate_select_plan(std::shared_ptr<Query> query, Context *context) {
    if (!query || !query->parse) {
        throw RMDBError("query error");
    }

    // ======================= 【修改点 1：提前保存条件】 =======================
    // 在 query 对象被修改之前，完整地拷贝一份所有参与运算的列。
    std::vector<TabCol> all_involved_cols;
    // 1. SELECT 列表中的列
    for(const auto& tc : query->cols) {
        if (tc.col_name != "*") all_involved_cols.push_back(tc);
    }
    // 2. WHERE 和 JOIN ON 条件中的列
    for(const auto& cond : query->conds) {
        all_involved_cols.push_back(cond.lhs_col);
        if(!cond.is_rhs_val) all_involved_cols.push_back(cond.rhs_col);
    }
    for (const auto& join_expr : query->jointree) {
        std::vector<Condition> on_conds;
        get_clause(join_expr->conds, on_conds);
        for(const auto& cond : on_conds) {
            all_involved_cols.push_back(cond.lhs_col);
            if(!cond.is_rhs_val) all_involved_cols.push_back(cond.rhs_col);
        }
    }
    // 注意：这里还可以添加 GROUP BY 和 ORDER BY 中的列
    // ====================================================================


    // 【新增】在函数开头，记录下原始查询是否为 SELECT *
    bool is_select_all = query->cols.empty();

    // 逻辑优化
    query = logical_optimization(std::move(query), context);

    // 物理优化
    auto sel_cols = query->cols; // sel_cols 在后面被移动，这里提前保存一份用于 ProjectionPlan
    // auto sel_cols_copy = query->cols;
    std::shared_ptr<Plan> plannerRoot = physical_optimization(query, context);
    
    //聚合
    if(query->is_agg || query->is_group){
        for(auto &col : query->group_cols){
            col.tab_name = query->tables[0];
        }
        for(auto &col : query->agg_cols){
            col.col.tab_name = query->tables[0];
        }
        plannerRoot = std::make_shared<AggPlan>(T_Aggregation, std::move(plannerRoot),
                                                        std::move(query->group_cols), std::move(query->agg_cols),std::move(query->having_conds));
    }

    plannerRoot = std::make_shared<ProjectionPlan>(T_Projection, std::move(plannerRoot),
                                                    std::move(sel_cols),query->is_agg || query->is_group);
    
    // ======================= 【核心修改点】 =======================
    std::vector<TabCol> root_requirements;
    
    if (!is_select_all) {
        if (auto proj_plan = std::dynamic_pointer_cast<ProjectionPlan>(plannerRoot)) {
             for(const auto& tc : proj_plan->sel_cols_) {
                if (tc.col_name != "*") root_requirements.push_back(tc);
            }
        }
    }
    push_down_projection(plannerRoot.get(), all_involved_cols);
    // =======================================================================

    if (query->limit_clause) {
        plannerRoot = std::make_shared<LimitPlan>(T_Limit, std::move(plannerRoot), query->limit_clause->limit_count);
    } 
    
    return plannerRoot;
}

// 生成DDL语句和DML语句的查询执行计划
std::shared_ptr<Plan> Planner::do_planner(std::shared_ptr<Query> query, Context *context) {
    std::shared_ptr<Plan> plannerRoot;
    if (auto x = std::dynamic_pointer_cast<ast::CreateTable>(query->parse)) {
        // create table;
        std::vector<ColDef> col_defs;
        for (auto &field : x->fields) {
            if (auto sv_col_def = std::dynamic_pointer_cast<ast::ColDef>(field)) {
                ColDef col_def = {.name = sv_col_def->col_name,
                                  .type = interp_sv_type(sv_col_def->type_len->type),
                                  .len = sv_col_def->type_len->len};
                col_defs.push_back(col_def);
            } else {
                throw InternalError("Unexpected field type");
            }
        }
        plannerRoot = std::make_shared<DDLPlan>(T_CreateTable, x->tab_name, std::vector<std::string>(), col_defs);
    } else if (auto x = std::dynamic_pointer_cast<ast::DropTable>(query->parse)) {
        // drop table;
        plannerRoot = std::make_shared<DDLPlan>(T_DropTable, x->tab_name, std::vector<std::string>(), std::vector<ColDef>());
    } else if (auto x = std::dynamic_pointer_cast<ast::CreateIndex>(query->parse)) {
        // create index;
        plannerRoot = std::make_shared<DDLPlan>(T_CreateIndex, x->tab_name, x->col_names, std::vector<ColDef>());
    } else if (auto x = std::dynamic_pointer_cast<ast::DropIndex>(query->parse)) {
        // drop index
        plannerRoot = std::make_shared<DDLPlan>(T_DropIndex, x->tab_name, x->col_names, std::vector<ColDef>());
    } else if (auto x = std::dynamic_pointer_cast<ast::InsertStmt>(query->parse)) {
        // insert;
        plannerRoot = std::make_shared<DMLPlan>(T_Insert, std::shared_ptr<Plan>(), x->tab_name,
                                                query->values, std::vector<Condition>(), std::vector<SetClause>());
    } else if (auto x = std::dynamic_pointer_cast<ast::ShowIndex>(query->parse)) {
        plannerRoot = std::make_shared<DDLPlan>(T_ShowIndex, x->tab_name, std::vector<std::string>(), std::vector<ColDef>());
    } else if (auto x = std::dynamic_pointer_cast<ast::DeleteStmt>(query->parse)) {
        // delete;
        // 生成表扫描方式
        std::shared_ptr<Plan> table_scan_executors;
        // 只有一张表，不需要进行物理优化了
        // int index_no = get_indexNo(x->tab_name, query->conds);
        std::vector<std::string> index_col_names;
        std::vector<Condition> left_cols;
        bool index_exist = get_index_cols_left(x->tab_name, query->conds, index_col_names, left_cols);
        // bool index_exist = get_index_cols(x->tab_name, query->conds, index_col_names);

        if (index_exist == false) {  // 该表没有索引
            index_col_names.clear();
            table_scan_executors =
                std::make_shared<ScanPlan>(T_SeqScan, sm_manager_, x->tab_name, query->conds, index_col_names);
        } else {  // 存在索引
            table_scan_executors =
                std::make_shared<ScanPlan>(T_IndexScan, sm_manager_, x->tab_name, left_cols, index_col_names);
        }

        plannerRoot = std::make_shared<DMLPlan>(T_Delete, table_scan_executors, x->tab_name,
                                                std::vector<Value>(), query->conds, std::vector<SetClause>());
    } else if (auto x = std::dynamic_pointer_cast<ast::UpdateStmt>(query->parse)) {
        // update;
        // 生成表扫描方式
        std::shared_ptr<Plan> table_scan_executors;
        // 只有一张表，不需要进行物理优化了
        // int index_no = get_indexNo(x->tab_name, query->conds);
        std::vector<std::string> index_col_names;
        std::vector<Condition> left_cols;
        bool index_exist = get_index_cols_left(x->tab_name, query->conds, index_col_names, left_cols);
        // bool index_exist = get_index_cols(x->tab_name, query->conds, index_col_names);

        if (index_exist == false) {  // 该表没有索引
            index_col_names.clear();
            table_scan_executors =
                std::make_shared<ScanPlan>(T_SeqScan, sm_manager_, x->tab_name, query->conds, index_col_names);
        } else {  // 存在索引
            table_scan_executors =
                std::make_shared<ScanPlan>(T_IndexScan, sm_manager_, x->tab_name, left_cols, index_col_names);
        }
        plannerRoot = std::make_shared<DMLPlan>(T_Update, table_scan_executors, x->tab_name,
                                                std::vector<Value>(), query->conds,
                                                query->set_clauses);
    } else if (auto x = std::dynamic_pointer_cast<ast::SelectStmt>(query->parse)) {
        std::shared_ptr<plannerInfo> root = std::make_shared<plannerInfo>(x);
        // 生成select语句的查询执行计划
        std::shared_ptr<Plan> projection = generate_select_plan(std::move(query), context);
        plannerRoot = std::make_shared<DMLPlan>(T_select, projection, std::string(), std::vector<Value>(),
                                                std::vector<Condition>(), std::vector<SetClause>());
    } else if (auto x = std::dynamic_pointer_cast<ast::LoadStmt>(query->parse)) {
        // 在计划阶段直接执行数据加载
        load_data_from_file(x->file_path, x->table_name, context);
        plannerRoot = std::make_shared<LoadPlan>(T_Load);
    } else {
        throw InternalError("Unexpected AST root");
    }
    return plannerRoot;
}

void Planner::get_clause(const std::vector<std::shared_ptr<ast::BinaryExpr>> &sv_conds, std::vector<Condition> &conds) {
    conds.clear();
    for (auto &expr : sv_conds) {
        Condition cond;
        cond.lhs_col = {.tab_name = expr->lhs->tab_name, .col_name = expr->lhs->col_name};
        cond.op = convert_sv_comp_op(expr->op);
        if (auto rhs_val = std::dynamic_pointer_cast<ast::Value>(expr->rhs)) {
            cond.is_rhs_val = true;
            cond.rhs_val = convert_sv_value(rhs_val);
        } else if (auto rhs_col = std::dynamic_pointer_cast<ast::Col>(expr->rhs)) {
            cond.is_rhs_val = false;
            cond.rhs_col = {.tab_name = rhs_col->tab_name, .col_name = rhs_col->col_name};
        }
        conds.push_back(cond);
    }
}

Value Planner::convert_sv_value(const std::shared_ptr<ast::Value> &sv_val) {
    Value val;
    if (auto int_lit = std::dynamic_pointer_cast<ast::IntLit>(sv_val)) {
        val.set_int(int_lit->val);
    } else if (auto float_lit = std::dynamic_pointer_cast<ast::FloatLit>(sv_val)) {
        val.set_float(float_lit->val);
    } else if (auto str_lit = std::dynamic_pointer_cast<ast::StringLit>(sv_val)) {
        val.set_str(str_lit->val);
    } else {
        throw InternalError("Unexpected sv value type");
    }
    return val;
}

CompOp Planner::convert_sv_comp_op(ast::SvCompOp op) {
    std::map<ast::SvCompOp, CompOp> m = {
        {ast::SV_OP_EQ, OP_EQ},
        {ast::SV_OP_NE, OP_NE},
        {ast::SV_OP_LT, OP_LT},
        {ast::SV_OP_GT, OP_GT},
        {ast::SV_OP_LE, OP_LE},
        {ast::SV_OP_GE, OP_GE},
    };
    return m.at(op);
}
