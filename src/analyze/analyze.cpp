/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "analyze.h"

/**
 * @description: 将ast::Col转换为TabCol
 * @param {const std::shared_ptr<ast::Col>&} col
 * @return {TabCol}
 */
TabCol convert(
    std::shared_ptr<ast::Col>& input_column,
    std::map<std::string, int>& alias_count) {
    TabCol result_column;

    result_column.col_name = input_column->col_name;
    result_column.tab_name = input_column->tab_name;

    if (input_column->alias.empty()) { 
        if (input_column->is_agg) {
            if (input_column->agg_type == ast::AggType::SUM) {
                result_column.alias = "SUM(" + result_column.col_name + ")";
            } 
            else if (input_column->agg_type == ast::AggType::COUNT) {
                result_column.alias = "COUNT(" + result_column.col_name + ")";
            } 
            else if (input_column->agg_type == ast::AggType::COUNT_ALL) {
                result_column.alias = "COUNT(*)";
            } 
            else if (input_column->agg_type == ast::AggType::AVG) {
                result_column.alias = "AVG(" + result_column.col_name + ")";
            } 
            else if (input_column->agg_type == ast::AggType::MIN) {
                result_column.alias = "MIN(" + result_column.col_name + ")";
            } 
            else if (input_column->agg_type == ast::AggType::MAX) {
                result_column.alias = "MAX(" + result_column.col_name + ")";
            } 
            else {
                throw InternalError("Unknown Aggregation Type for alias generation.");
            }
        } else {
            result_column.alias = result_column.col_name; 
        }
    } else {
        result_column.alias = input_column->alias; 
    }
    alias_count[result_column.alias]++; 
    if (alias_count.at(result_column.alias) > 1) { 
        result_column.alias = result_column.alias + std::to_string(alias_count.at(result_column.alias));
    }
    return result_column;
}

/**
 * @description: 分析器，进行语义分析和查询重写，需要检查不符合语义规定的部分
 * @param {shared_ptr<ast::TreeNode>} parse parser生成的结果集
 * @return {shared_ptr<Query>} Query
 */
std::shared_ptr<Query> Analyze::do_analyze(std::shared_ptr<ast::TreeNode> parse) {
    std::shared_ptr<Query> query = std::make_shared<Query>();
    if (auto x = std::dynamic_pointer_cast<ast::SelectStmt>(parse)) {
        query->is_agg = x->is_agg();
        query->is_group = x->is_group;

        // 处理表名
        query->tables = std::move(x->tabs);
        query->jointree = std::move(x->jointree);

        /** TODO: 检查表是否存在 */
        for (const auto &tabName : query->tables) {
            if (!sm_manager_->db_.is_table(tabName)) {
                throw TableNotFoundError(tabName);
            }
        }
        // 处理target list，再target list中添加上表名，例如 a.id
        std::map<std::string, int> alias_count;
        for (size_t col_idx = 0; col_idx < x->cols.size(); ++col_idx) {
            auto& current_col = x->cols[col_idx];
            TabCol processed_col = convert(current_col, alias_count);
            if (query->is_agg || x->group_by) {
                if (!current_col->is_agg) {
                    if (!query->is_group) {
                        throw InternalError("Group Function Error");
                    }
                    bool flag = false;
                    for (auto& group_by_col : x->group_by->cols) {
                        if (group_by_col->col_name == current_col->col_name) {
                            std::map<std::string, int> empty_map;
                            TabCol processed_group_by_col = convert(group_by_col, empty_map);
                            query->group_cols.push_back(processed_group_by_col);
                            flag = true;
                            break;
                        }
                    }
                    if (!flag) {
                        throw ColumnNoGroupError(current_col->col_name);
                    }
                } else { 
                    AggColumn agg_col;
                    if (processed_col.col_name == "*") {
                        if (current_col->agg_type != ast::AggType::COUNT  && current_col->agg_type != ast::AggType::COUNT_ALL) {
                            throw InternalError("Agg Function Error");
                        }
                        processed_col.tab_name = "*"; 
                        processed_col.col_name = "*"; 
                        agg_col.agg_type = ast::AggType::COUNT_ALL;
                    }
                    agg_col.col = processed_col; 
                    agg_col.agg_type = current_col->agg_type; 
                    query->agg_cols.push_back(agg_col); 
                }
            }
            query->cols.push_back(processed_col);
        }

        std::vector<ColMeta> all_cols;
        get_all_cols(query->tables, all_cols);

        if (x->order) {
            for (auto& order_item : x->order->items) {
                TabCol order_by_col = {.tab_name = order_item->col->tab_name, .col_name = order_item->col->col_name};

                if (order_by_col.col_name == "*") {
                    throw InternalError("ORDER BY does not support '*'.");
                }
                
                order_by_col = check_column(all_cols, order_by_col);

                order_item->col->tab_name = order_by_col.tab_name;
                order_item->col->col_name = order_by_col.col_name;
            }
        }

        if (query->cols.empty()) {
            // select all columns
            for (auto &col : all_cols) {
                TabCol sel_col = {.tab_name = col.tab_name, .col_name = col.name};
                query->cols.push_back(sel_col);
            }
            if (query->is_group) {
                for (const auto& ori_col : all_cols) {
                    bool flag = false;
                    for (const auto& group_by_col : x->group_by->cols) {
                        if (ori_col.name == group_by_col->col_name) {
                            TabCol grp_col_info = {
                                .tab_name = ori_col.tab_name,
                                .col_name = ori_col.name
                            };
                            query->group_cols.push_back(grp_col_info);
                            flag = true;
                            break;
                        }
                    }
                    if (!flag) {
                        throw ColumnNoGroupError(ori_col.name);
                    }
                }
            }
        } else {
            // 从列名推断表名
            if ((!query->jointree.empty()) && query->jointree.at(0).get()->type == SEMI_JOIN) {
                for (auto &sel_col : query->cols) {
                    if (sel_col.tab_name.empty()) {
                        // 表名为空
                        sel_col.tab_name = query->jointree.at(0)->left;
                    }
                }
            } else {
                // 不是半连接
                for (auto &sel_col : query->cols) {
                    // count(*), 直接放行
                    if (sel_col.col_name == "*") {
                        continue;
                    }
                    sel_col = check_column(all_cols, sel_col);
                }
            }
        }
        // 处理连接条件，把BinaryExpr（conds）转为Condition（conds2）
        for (auto join : x->jointree) {
            std::vector<Condition> conds;
            get_clause(join->conds, conds);
            check_clause(query->tables, conds);
        }
        // 处理where条件
        get_clause(x->conds, query->conds);
        check_clause(query->tables, query->conds);

        //处理having条件
        if (x->is_group && !x->group_by->conds.empty()) {
            get_having(x->group_by->conds, query->having_conds);
            check_having(query->tables, query->having_conds);
        }
        query->limit_clause = std::move(x->limit_clause); 
    } else if (auto x = std::dynamic_pointer_cast<ast::UpdateStmt>(parse)) {
        /** TODO: */
        std::string tabName = x->tab_name;
        auto tableMata = sm_manager_->db_.get_table(tabName);
        for (auto &clause : x->set_clauses) {
            SetClause clauseIt{
                .lhs = {.tab_name = "", .col_name = clause->col_name},
                .rhs = convert_sv_value(clause->val),
                .isColomn = clause->isColomn};
            auto lhsColomn = tableMata.get_col(clauseIt.lhs.col_name);
            //*************************************************************************************************************** */
            if (lhsColomn->type== TYPE_FLOAT && clauseIt.rhs.type == TYPE_INT) {
                clauseIt.rhs.type = TYPE_FLOAT;
                clauseIt.rhs.set_float(clauseIt.rhs.int_val);
            }else if (lhsColomn->type != clauseIt.rhs.type) {
                throw IncompatibleTypeError(coltype2str(lhsColomn->type), coltype2str(clauseIt.rhs.type));
            }
            clauseIt.rhs.init_raw(lhsColomn->len);
            query->set_clauses.push_back(std::move(clauseIt));
        }

        get_clause(x->conds, query->conds);
        check_clause({x->tab_name}, query->conds);
    } else if (auto x = std::dynamic_pointer_cast<ast::DeleteStmt>(parse)) {
        // 处理where条件
        get_clause(x->conds, query->conds);
        check_clause({x->tab_name}, query->conds);
    } else if (auto x = std::dynamic_pointer_cast<ast::InsertStmt>(parse)) {
        // 处理insert 的values值
        for (auto &sv_val : x->vals) {
            query->values.push_back(convert_sv_value(sv_val));
        }
    } else {
        // do nothing
    }
    query->parse = std::move(parse);
    return query;
}

TabCol Analyze::check_column(const std::vector<ColMeta> &all_cols, TabCol target) {
    if (target.tab_name.empty()) {
        // 没写表名，自动推断
        // Table name not specified, infer table name from column name
        std::string tab_name;
        for (auto &col : all_cols) {
            if (col.name == target.col_name) {
                if (!tab_name.empty()) {
                    throw AmbiguousColumnError(target.col_name);
                }
                tab_name = col.tab_name;
                // break;
            }
        }
        if (tab_name.empty()) {
            throw ColumnNotFoundError(target.col_name);
        }
        target.tab_name = tab_name;
    } else {
        /** TODO: Make sure target column exists */
        bool judge = false;
        for (const auto &colIt : all_cols) {
            if (colIt.tab_name == target.tab_name && colIt.name == target.col_name) {
                judge = true;
                break;
            }
        }
        if (!judge) {
            std::cout << "Column not found: " + target.tab_name + "." + target.col_name << "\n";
            throw ColumnNotFoundError(target.tab_name + "." + target.col_name);
        }
    }
    return target;
}

void Analyze::get_all_cols(const std::vector<std::string> &tab_names, std::vector<ColMeta> &all_cols) {
    for (auto &sel_tab_name : tab_names) {
        // 这里db_不能写成get_db(), 注意要传指针
        const auto &sel_tab_cols = sm_manager_->db_.get_table(sel_tab_name).cols;
        all_cols.insert(all_cols.end(), sel_tab_cols.begin(), sel_tab_cols.end());
    }
}

void Analyze::get_clause(const std::vector<std::shared_ptr<ast::BinaryExpr>> &sv_conds, std::vector<Condition> &conds) {
    conds.clear();
    for (auto &expr : sv_conds) {
        if (expr->lhs->is_agg) {
            throw RMDBError("Aggregate functions are not allowed in WHERE clause");
        }
        if (expr->rhs != nullptr) {
            if (auto rhs_col = std::dynamic_pointer_cast<ast::Col>(expr->rhs)) {
                if (rhs_col->agg_type != ast::AggType::NONE) {
                    throw WhereAggError();
                }
            }
        }

        Condition cond;
        if(expr->query != nullptr) {
            cond.query = do_analyze(expr->query);
        }
        cond.is_in = expr->is_in;

        for(auto &val : expr->r_list){
          cond.values.push_back(std::make_shared<Value>(convert_sv_value(val)));
        }

        cond.lhs_col = {.tab_name = expr->lhs->tab_name, .col_name = expr->lhs->col_name};
        cond.op = convert_sv_comp_op(expr->op);
        
        if (auto rhs_val = std::dynamic_pointer_cast<ast::Value>(expr->rhs)) {
            cond.is_rhs_val = true;
            cond.rhs_val = convert_sv_value(rhs_val);
        } else if (auto rhs_col = std::dynamic_pointer_cast<ast::Col>(expr->rhs)) {
            if (rhs_col->is_agg) {
                throw RMDBError("Aggregate functions are not allowed in WHERE clause");
            }
            cond.is_rhs_val = false;
            cond.rhs_col = {.tab_name = rhs_col->tab_name, .col_name = rhs_col->col_name};
        }
        conds.push_back(cond);
    }
}

void Analyze::check_clause(const std::vector<std::string> &tab_names, std::vector<Condition> &conds) {
    // auto all_cols = get_all_cols(tab_names);
    std::vector<ColMeta> all_cols;
    get_all_cols(tab_names, all_cols);
    // Get raw values in where clause
    for (auto &cond : conds) {
        // Infer table name from column name
        cond.lhs_col = check_column(all_cols, cond.lhs_col);
        TabMeta &lhs_tab = sm_manager_->db_.get_table(cond.lhs_col.tab_name);
        auto lhs_col = lhs_tab.get_col(cond.lhs_col.col_name);
        ColType lhs_type = lhs_col->type;
        ColType rhs_type;
        if (cond.is_rhs_val) {
            if (lhs_type == TYPE_FLOAT && cond.rhs_val.type == TYPE_INT) {
                cond.rhs_val.type = TYPE_FLOAT;
                cond.rhs_val.set_float(cond.rhs_val.int_val);
            }
            cond.rhs_val.init_raw(lhs_col->len);
            rhs_type = cond.rhs_val.type;
        } else if(cond.query == nullptr && cond.values.empty()){//否则就来表里找有没有这个字段,前提不是子查询
            if (!cond.is_rhs_val ) {
                cond.rhs_col = check_column(all_cols, cond.rhs_col);
            }
            TabMeta &rhs_tab = sm_manager_->db_.get_table(cond.rhs_col.tab_name);
            auto rhs_col = rhs_tab.get_col(cond.rhs_col.col_name);
            rhs_type = rhs_col->type;
        }
        else {
            for(auto &val : cond.values){
                if(!(lhs_type == TYPE_INT && val->type == TYPE_FLOAT) && !(lhs_type == TYPE_FLOAT && val->type == TYPE_INT) && !(lhs_type == val->type)){
                    throw IncompatibleTypeError(coltype2str(lhs_type), coltype2str(val->type));
                }
                else {
                    val->init_raw(lhs_col->len);
                }
            }
            return;
        }
        if (lhs_type != rhs_type) {
            if(!(lhs_type == TYPE_INT && rhs_type == TYPE_FLOAT) && !(lhs_type == TYPE_FLOAT && rhs_type == TYPE_INT)){
                throw IncompatibleTypeError(coltype2str(lhs_type), coltype2str(rhs_type));
            }
        }
    }
}


void Analyze::get_having(const std::vector<std::shared_ptr<ast::BinaryExpr>> &sv_conds, std::vector<HavingCondition> &conds) {
    conds.clear();
    for (auto &expr : sv_conds) {
        HavingCondition condition;
        if(expr->lhs->is_agg) {
          condition.is_agg = true;
          condition.agg_type = expr->lhs->agg_type;
        }
        condition.lhs_col = {.tab_name = expr->lhs->tab_name, .col_name = expr->lhs->col_name};
        condition.op = convert_sv_comp_op(expr->op);
        if (auto rhs_val = std::dynamic_pointer_cast<ast::Value>(expr->rhs)) {
            condition.is_rhs_val = true;
            condition.rhs_val = convert_sv_value(rhs_val);
        } 
        else if (auto rhs_col = std::dynamic_pointer_cast<ast::Col>(expr->rhs)) {
            condition.is_rhs_val = false;
            condition.rhs_col = {
                .tab_name = rhs_col->tab_name,
                .col_name = rhs_col->col_name
            };
        }
      conds.push_back(condition);
    }
}

void Analyze::check_having(const std::vector<std::string> &tab_names, std::vector<HavingCondition> &conds) {
  std::vector<ColMeta> all_cols;
  get_all_cols(tab_names, all_cols);
  for (auto &cond : conds) {
    if(cond.lhs_col.col_name == "*") 
    {
      if (cond.agg_type == ast::AggType::COUNT || cond.agg_type == ast::AggType::COUNT_ALL)
      {
      continue;
      }
    }
    cond.lhs_col = check_column(all_cols, cond.lhs_col);
    if (!cond.is_rhs_val) {
      cond.rhs_col = check_column(all_cols, cond.rhs_col);
    }
    TabMeta &lhs_tab = sm_manager_->db_.get_table(cond.lhs_col.tab_name);
    auto lhs_col = lhs_tab.get_col(cond.lhs_col.col_name);
    ColType lhs_type = lhs_col->type;
    if(cond.agg_type == ast::AggType::COUNT || cond.agg_type == ast::AggType::COUNT_ALL){
      lhs_type = TYPE_INT;
    }
    ColType rhs_type;
    if (cond.is_rhs_val) {
      cond.rhs_val.init_raw(lhs_col->len);
      rhs_type = cond.rhs_val.type;
    } else {
      TabMeta &rhs_tab = sm_manager_->db_.get_table(cond.rhs_col.tab_name);
      auto rhs_col = rhs_tab.get_col(cond.rhs_col.col_name);
      rhs_type = rhs_col->type;
    }
    if (lhs_type != rhs_type) {
      if(!(lhs_type == TYPE_INT && rhs_type == TYPE_FLOAT) && !(lhs_type == TYPE_FLOAT && rhs_type == TYPE_INT)){
        throw IncompatibleTypeError(coltype2str(lhs_type), coltype2str(rhs_type));
      }
    }
  }
}

Value Analyze::convert_sv_value(const std::shared_ptr<ast::Value> &sv_val) {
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

CompOp Analyze::convert_sv_comp_op(ast::SvCompOp op) {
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
