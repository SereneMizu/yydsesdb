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

#include "execution/executor_delete.h"
#include "execution/executor_index_scan.h"
#include "execution/executor_insert.h"
#include "execution/executor_nestedloop_join.h"
#include "execution/executor_projection.h"
#include "execution/executor_seq_scan.h"
#include "execution/executor_update.h"
#include "index/ix.h"
#include "record_printer.h"


namespace {
std::string ast_col_to_string(const ast::Col* col) {
    if (col->tab_name.empty()) { return col->col_name; }
    return col->tab_name + "." + col->col_name;
}
std::string ast_value_to_string(const ast::Value* val) {
    if (auto* int_lit = dynamic_cast<const ast::IntLit*>(val)) { return std::to_string(int_lit->val); }
    if (auto* float_lit = dynamic_cast<const ast::FloatLit*>(val)) { return std::to_string(float_lit->val); }
    if (auto* str_lit = dynamic_cast<const ast::StringLit*>(val)) { return "'" + str_lit->val + "'"; }
    return "null";
}
std::string ast_expr_to_string(const ast::Expr* expr) {
    if (auto* col = dynamic_cast<const ast::Col*>(expr)) { return ast_col_to_string(col); }
    if (auto* val = dynamic_cast<const ast::Value*>(expr)) { return ast_value_to_string(val); }
    return "";
}
std::string ast_condition_to_string(const ast::BinaryExpr* cond) {
    std::string op;
    switch (cond->op) {
        case ast::SV_OP_EQ: op = "="; break; case ast::SV_OP_NE: op = "<>"; break;
        case ast::SV_OP_LT: op = "<"; break; case ast::SV_OP_GT: op = ">"; break;
        case ast::SV_OP_LE: op = "<="; break; case ast::SV_OP_GE: op = ">="; break;
    }
    
    return ast_col_to_string(cond->lhs.get()) + op + ast_expr_to_string(cond->rhs.get());
}
}

void Planner::build_alias_map(const ast::SelectStmt& ast, std::map<std::string, std::string>& alias_to_table) {
    alias_to_table.clear();
    
    for (const auto& tab_ref : ast.from) {
        alias_to_table[tab_ref->get_name()] = tab_ref->tab_name;
    }
}

void Planner::get_cols_from_cond(const ast::BinaryExpr* cond, std::vector<std::string>& cols) {
    cols.push_back(ast_col_to_string(cond->lhs.get()));
    if (auto* rhs_col = dynamic_cast<const ast::Col*>(cond->rhs.get())) {
        cols.push_back(ast_col_to_string(rhs_col));
    }
}

void Planner::get_tables_from_cond(const ast::BinaryExpr* cond, std::vector<std::string>& tables) {
    tables.clear();
    if (!cond->lhs->tab_name.empty()) { tables.push_back(cond->lhs->tab_name); }
    if (auto* rhs_col = dynamic_cast<const ast::Col*>(cond->rhs.get())) {
        if (!rhs_col->tab_name.empty()) { tables.push_back(rhs_col->tab_name); }
    }
    std::sort(tables.begin(), tables.end());
    tables.erase(std::unique(tables.begin(), tables.end()), tables.end());
}

void Planner::get_all_required_cols(const ast::SelectStmt& ast, std::vector<std::string>& cols) {
    cols.clear();
    if (!ast.cols.empty()) { for (const auto& col : ast.cols) { cols.push_back(ast_col_to_string(col.get())); } }
    for (const auto& cond : ast.conds) { get_cols_from_cond(cond.get(), cols); }
    for (const auto& join : ast.jointree) { for (const auto& cond : join->conds) { get_cols_from_cond(cond.get(), cols); } }
    std::sort(cols.begin(), cols.end());
    cols.erase(std::unique(cols.begin(), cols.end()), cols.end());
}

void Planner::get_plan_aliases(const ExplainPlanNode* plan, std::vector<std::string>& aliases) {
    if(!plan) return;
    if (plan->type == ExplainPlanNode::Type::Scan) {
        auto scan_node = static_cast<const ExplainScanNode*>(plan);
        for(const auto& pair : alias_to_table_map_) if(pair.second == scan_node->table_name) { aliases.push_back(pair.first); return; }
    }
    for(const auto& child : plan->children) get_plan_aliases(child.get(), aliases);
}
void Planner::get_plan_real_tables(const ExplainPlanNode* plan, std::vector<std::string>& real_names) {
    if(!plan) return;
    if (plan->type == ExplainPlanNode::Type::Scan) { real_names.push_back(static_cast<const ExplainScanNode*>(plan)->table_name); return; }
    for(const auto& child : plan->children) get_plan_real_tables(child.get(), real_names);
}

std::unique_ptr<ExplainPlanNode> Planner::create_scan_subplan(const ast::TabRef* tab_ref, const ast::SelectStmt& ast, bool is_select_all) {
    const std::string& table_alias = tab_ref->get_name();
    const std::string& real_table_name = tab_ref->tab_name;
    std::unique_ptr<ExplainPlanNode> current_node = std::make_unique<ExplainScanNode>(real_table_name);

    std::vector<std::string> filters;
    for (const auto& cond : ast.conds) {
        std::vector<std::string> cond_tables;
        get_tables_from_cond(cond.get(), cond_tables);
        if (cond_tables.size() == 1 && cond_tables[0] == table_alias) {
            filters.push_back(ast_condition_to_string(cond.get()));
        }
    }
    
    std::unique_ptr<ExplainPlanNode> proj_node = nullptr;
    if (!is_select_all) {
        std::vector<std::string> cols_for_join_and_select;
        for (const auto& join : ast.jointree) for (const auto& cond : join->conds) {
            if (cond->lhs->tab_name == table_alias) cols_for_join_and_select.push_back(ast_col_to_string(cond->lhs.get()));
            if (auto rhs_col = dynamic_cast<const ast::Col*>(cond->rhs.get())) if(rhs_col->tab_name == table_alias) cols_for_join_and_select.push_back(ast_col_to_string(rhs_col));
        }
        for (const auto& col : ast.cols) if (col->tab_name == table_alias) cols_for_join_and_select.push_back(ast_col_to_string(col.get()));
        std::sort(cols_for_join_and_select.begin(), cols_for_join_and_select.end());
        cols_for_join_and_select.erase(std::unique(cols_for_join_and_select.begin(), cols_for_join_and_select.end()), cols_for_join_and_select.end());
        
        if (!cols_for_join_and_select.empty()) {
             proj_node = std::make_unique<ExplainProjectNode>(cols_for_join_and_select);
        }
    }

    if (!filters.empty()) {
        auto filter_node = std::make_unique<ExplainFilterNode>(filters);
        filter_node->children.push_back(std::move(current_node));
        current_node = std::move(filter_node);
    }
    if (proj_node) {
        proj_node->children.push_back(std::move(current_node));
        current_node = std::move(proj_node);
    }
    return current_node;
}

std::unique_ptr<ExplainPlanNode> Planner::CreateExplainPlan(const ast::SelectStmt& ast) {
    alias_to_table_map_.clear();
    for (const auto& tab_ref : ast.from) { alias_to_table_map_[tab_ref->get_name()] = tab_ref->tab_name; }
    if (ast.from.empty()) return nullptr;

    bool is_select_all = ast.cols.empty();
    auto available_joins = ast.jointree;
    std::vector<std::unique_ptr<ExplainPlanNode>> plans_to_join;
    for (const auto& ref : ast.from) {
        plans_to_join.push_back(create_scan_subplan(ref.get(), ast, is_select_all));
    }
    
    while (plans_to_join.size() > 1) {
        int best_i = -1, best_j = -1;
        long long min_cost = -1;
        std::vector<std::string> best_join_conds;

        for (size_t i = 0; i < plans_to_join.size(); ++i) {
            for (size_t j = i + 1; j < plans_to_join.size(); ++j) {
                std::vector<std::string> left_aliases, right_aliases;
                get_plan_aliases(plans_to_join[i].get(), left_aliases);
                get_plan_aliases(plans_to_join[j].get(), right_aliases);
                std::vector<std::string> current_join_conds_str;
                for (const auto& join_expr : available_joins) {
                    bool l_in_A = (std::find(left_aliases.begin(),left_aliases.end(),join_expr->left) != left_aliases.end());
                    bool r_in_A = (std::find(left_aliases.begin(),left_aliases.end(),join_expr->right) != left_aliases.end());
                    bool l_in_B = (std::find(right_aliases.begin(),right_aliases.end(),join_expr->left) != right_aliases.end());
                    bool r_in_B = (std::find(right_aliases.begin(),right_aliases.end(),join_expr->right) != right_aliases.end());
                    if ((l_in_A && r_in_B) || (l_in_B && r_in_A)) {
                        for(const auto& cond : join_expr->conds) { current_join_conds_str.push_back(ast_condition_to_string(cond.get())); }
                    }
                }
                
                if(!current_join_conds_str.empty()) {
                    std::vector<std::string> r1, r2; 
                    get_plan_real_tables(plans_to_join[i].get(), r1);
                    get_plan_real_tables(plans_to_join[j].get(), r2);
                    long long c1 = 1, c2 = 1;
                    for(auto& t : r1) c1 *= sm_manager_->get_table_cardinality(t);
                    for(auto& t : r2) c2 *= sm_manager_->get_table_cardinality(t);
                    long long cost = c1 * c2;
                    if (best_i == -1 || cost < min_cost) {
                        min_cost = cost; best_i = i; best_j = j; best_join_conds = current_join_conds_str;
                    }
                }
            }
        }
        
        
        if (best_i == -1) {
            long long min_cross_join_cost = -1;
            for (size_t i = 0; i < plans_to_join.size(); ++i) {
                for (size_t j = i + 1; j < plans_to_join.size(); ++j) {
                    std::vector<std::string> r1, r2;
                    get_plan_real_tables(plans_to_join[i].get(), r1);
                    get_plan_real_tables(plans_to_join[j].get(), r2);
                    long long c1 = 1, c2 = 1;
                    for(auto& t : r1) c1 *= sm_manager_->get_table_cardinality(t);
                    for(auto& t : r2) c2 *= sm_manager_->get_table_cardinality(t);
                    long long cross_product_cost = c1 * c2;
                    
                    if (min_cross_join_cost == -1 || cross_product_cost < min_cross_join_cost) {
                        min_cross_join_cost = cross_product_cost;
                        best_i = i;
                        best_j = j;
                        best_join_conds.clear();
                    }
                }
             }
        }
        
        std::unique_ptr<ExplainPlanNode> left = std::move(plans_to_join[best_i]);
        plans_to_join.erase(plans_to_join.begin() + best_i);
        std::unique_ptr<ExplainPlanNode> right = std::move(plans_to_join[best_j - 1]);
        plans_to_join.erase(plans_to_join.begin() + best_j - 1);

        if(!best_join_conds.empty()) {
            for (auto it = available_joins.begin(); it != available_joins.end();) {
                bool used = false;
                if(!it->get()->conds.empty()) {
                    for(const auto& cond_str : best_join_conds) if(ast_condition_to_string(it->get()->conds[0].get()) == cond_str) { used = true; break; }
                }
                if(used) it = available_joins.erase(it); else ++it;
            }
        }

        std::vector<std::string> all_real_names;
        get_plan_real_tables(left.get(), all_real_names);
        get_plan_real_tables(right.get(), all_real_names);
        auto new_join_plan = std::make_unique<ExplainJoinNode>(all_real_names, best_join_conds);
        
        std::vector<std::string> left_r, right_r;
        get_plan_real_tables(left.get(), left_r);
        get_plan_real_tables(right.get(), right_r);
        long long card_l = 1; for(auto& t : left_r) card_l *= sm_manager_->get_table_cardinality(t);
        long long card_r = 1; for(auto& t : right_r) card_r *= sm_manager_->get_table_cardinality(t);
        if(card_l > card_r) std::swap(left, right);
        
        new_join_plan->children.push_back(std::move(left));
        new_join_plan->children.push_back(std::move(right));
        plans_to_join.insert(plans_to_join.begin(), std::move(new_join_plan));
    }
    
    std::unique_ptr<ExplainPlanNode> final_plan = std::move(plans_to_join[0]);
    std::vector<std::string> final_proj_cols;
    if(is_select_all) { final_proj_cols.push_back("*"); } 
    else { for(const auto& col : ast.cols) { final_proj_cols.push_back(ast_col_to_string(col.get())); } }
    
    auto root_plan = std::make_unique<ExplainProjectNode>(final_proj_cols);
    root_plan->children.push_back(std::move(final_plan));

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

std::shared_ptr<Plan> Planner::make_one_rel(std::shared_ptr<Query> query) {
    auto x = std::dynamic_pointer_cast<ast::SelectStmt>(query->parse);
    std::vector<std::string> tables = query->tables;
    // // Scan table , 生成表算子列表tab_nodes
    std::vector<std::shared_ptr<Plan>> table_scan_executors(tables.size());
    for (size_t i = 0; i < tables.size(); i++) {
        auto curr_conds = pop_conds(query->conds, tables[i]);
        // int index_no = get_indexNo(tables[i], curr_conds);
        std::vector<std::string> index_col_names;
        std::vector<Condition> left_cols;
        bool index_exist = get_index_cols_left(tables[i], curr_conds, index_col_names, left_cols);
        // bool index_exist = get_index_cols(tables[i], curr_conds, index_col_names);
        if (index_exist == false) {  // 该表没有索引
            index_col_names.clear();
            table_scan_executors[i] =
                std::make_shared<ScanPlan>(T_SeqScan, sm_manager_, tables[i], curr_conds, index_col_names);
        } else {  // 存在索引
            table_scan_executors[i] =
                std::make_shared<ScanPlan>(T_IndexScan, sm_manager_, tables[i], left_cols, index_col_names);
        }
    }
    // 只有一个表，不需要join。
    if (tables.size() == 1) {
        return table_scan_executors[0];
    }
    // 获取where条件
    auto conds = std::move(query->conds);
    std::shared_ptr<Plan> table_join_executors;

    int scantbl[tables.size()];
    for (size_t i = 0; i < tables.size(); i++) {
        scantbl[i] = -1;
    }

    // 测试semi join
    auto jointree = std::move(query->jointree);

    // FIXME: 大于两个表的多表连接怎么办？
    auto join = jointree.back();
    if (join->type == SEMI_JOIN) {
        std::vector<Condition> joinconds;
        get_clause(join->conds, joinconds);
        auto joinconds_it = joinconds.begin();
        std::cout << "joinconds.size() = " << joinconds.size() << std::endl;
        while (joinconds_it != joinconds.end()) {
            std::vector<Condition> join_conds{*joinconds_it};
            std::vector<std::string> joined_tables(tables.size());
            std::shared_ptr<Plan> left, right;

            left = pop_scan(scantbl, joinconds_it->lhs_col.tab_name, joined_tables, table_scan_executors);
            right = pop_scan(scantbl, joinconds_it->rhs_col.tab_name, joined_tables, table_scan_executors);
            table_join_executors = std::make_shared<JoinPlan>(T_SemiJoin, std::move(left), std::move(right), join_conds, SEMI_JOIN);
            // joinconds_it = conds.erase(it);
            break;
        }
        //连接剩余表
        for (size_t i = 0; i < tables.size(); i++) {
            if (scantbl[i] == -1) {
                table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(table_scan_executors[i]),
                                                                  std::move(table_join_executors), std::vector<Condition>());
            }
        }

        return table_join_executors;
    }

    // 测试semi join结束

    // 假设在ast中已经添加了jointree，这里需要修改的逻辑是，先处理jointree，然后再考虑剩下的部分
    if (conds.size() >= 1) {
        // 有连接条件

        // 根据连接条件，生成第一层join
        std::vector<std::string> joined_tables(tables.size());
        auto it = conds.begin();
        while (it != conds.end()) {
            std::shared_ptr<Plan> left, right;
            left = pop_scan(scantbl, it->lhs_col.tab_name, joined_tables, table_scan_executors);
            right = pop_scan(scantbl, it->rhs_col.tab_name, joined_tables, table_scan_executors);
            std::vector<Condition> join_conds{*it};
            // 建立join
            //  判断使用哪种join方式
            if (enable_nestedloop_join && enable_sortmerge_join) {
                // 默认nested loop join
                table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(left), std::move(right), join_conds);
            } else if (enable_nestedloop_join) {
                table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(left), std::move(right), join_conds);
            } else if (enable_sortmerge_join) {
                table_join_executors = std::make_shared<JoinPlan>(T_SortMerge, std::move(left), std::move(right), join_conds);
            } else {
                // error
                throw RMDBError("No join executor selected!");
            }

            // table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(left), std::move(right), join_conds);
            it = conds.erase(it);
            break;
        }

        // 根据连接条件，生成第2-n层join
        it = conds.begin();
        while (it != conds.end()) {
            std::shared_ptr<Plan> left_need_to_join_executors = nullptr;
            std::shared_ptr<Plan> right_need_to_join_executors = nullptr;
            bool isneedreverse = false;
            if (std::find(joined_tables.begin(), joined_tables.end(), it->lhs_col.tab_name) == joined_tables.end()) {
                left_need_to_join_executors = pop_scan(scantbl, it->lhs_col.tab_name, joined_tables, table_scan_executors);
            }
            if (std::find(joined_tables.begin(), joined_tables.end(), it->rhs_col.tab_name) == joined_tables.end()) {
                right_need_to_join_executors = pop_scan(scantbl, it->rhs_col.tab_name, joined_tables, table_scan_executors);
                isneedreverse = true;
            }

            if (left_need_to_join_executors != nullptr && right_need_to_join_executors != nullptr) {
                std::vector<Condition> join_conds{*it};
                std::shared_ptr<Plan> temp_join_executors = std::make_shared<JoinPlan>(T_NestLoop,
                                                                                       std::move(left_need_to_join_executors),
                                                                                       std::move(right_need_to_join_executors),
                                                                                       join_conds);
                table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(temp_join_executors),
                                                                  std::move(table_join_executors),
                                                                  std::vector<Condition>());
            } else if (left_need_to_join_executors != nullptr || right_need_to_join_executors != nullptr) {
                if (isneedreverse) {
                    std::map<CompOp, CompOp> swap_op = {
                        {OP_EQ, OP_EQ},
                        {OP_NE, OP_NE},
                        {OP_LT, OP_GT},
                        {OP_GT, OP_LT},
                        {OP_LE, OP_GE},
                        {OP_GE, OP_LE},
                    };
                    std::swap(it->lhs_col, it->rhs_col);
                    it->op = swap_op.at(it->op);
                    left_need_to_join_executors = std::move(right_need_to_join_executors);
                }
                std::vector<Condition> join_conds{*it};
                table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(left_need_to_join_executors),
                                                                  std::move(table_join_executors), join_conds);
            } else {
                push_conds(std::move(&(*it)), table_join_executors);
            }
            it = conds.erase(it);
        }
    } else {
        table_join_executors = table_scan_executors[0];
        scantbl[0] = 1;
    }

    // 连接剩余表
    for (size_t i = 0; i < tables.size(); i++) {
        if (scantbl[i] == -1) {
            table_join_executors = std::make_shared<JoinPlan>(T_NestLoop, std::move(table_scan_executors[i]),
                                                              std::move(table_join_executors), std::vector<Condition>());
        }
    }

    return table_join_executors;
}

std::shared_ptr<Plan> Planner::generate_sort_plan(std::shared_ptr<Query> query, std::shared_ptr<Plan> plan) {
    auto x = std::dynamic_pointer_cast<ast::SelectStmt>(query->parse);
    if (!x->has_sort) {
        return plan;
    }
    std::vector<std::string> tables = query->tables;
    std::vector<ColMeta> all_cols;
    for (auto &sel_tab_name : tables) {
        // 这里db_不能写成get_db(), 注意要传指针
        const auto &sel_tab_cols = sm_manager_->db_.get_table(sel_tab_name).cols;
        all_cols.insert(all_cols.end(), sel_tab_cols.begin(), sel_tab_cols.end());
    }
    TabCol sel_col;
    for (auto &col : all_cols) {
        if (col.name.compare(x->order->cols->col_name) == 0)
            sel_col = {.tab_name = col.tab_name, .col_name = col.name};
    }
    return std::make_shared<SortPlan>(T_Sort, std::move(plan), sel_col,
                                      x->order->orderby_dir == ast::OrderBy_DESC);
}

/**
 * @brief select plan 生成
 *
 * @param sel_cols select plan 选取的列
 * @param tab_names select plan 目标的表
 * @param conds select plan 选取条件
 */
std::shared_ptr<Plan> Planner::generate_select_plan(std::shared_ptr<Query> query, Context *context) {
    // 逻辑优化
    query = logical_optimization(std::move(query), context);

    // 物理优化
    auto sel_cols = query->cols;
    std::shared_ptr<Plan> plannerRoot = physical_optimization(query, context);
    plannerRoot = std::make_shared<ProjectionPlan>(T_Projection, std::move(plannerRoot),
                                                   std::move(sel_cols));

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
