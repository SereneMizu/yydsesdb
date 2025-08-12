/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#pragma once

#include <vector>
#include <climits>
#include <iostream>
#include "executor_abstract.h"
#include "system/sm.h"
#include "index/ix.h"
#include "common/context.h"
#include "optimizer/planner.h"

class IndexNestedLoopJoinExecutor : public AbstractExecutor {
private:
    std::unique_ptr<AbstractExecutor> left_;
    std::string right_tab_name_;
    std::vector<Condition> conds_;

    SmManager* sm_manager_;
    Context* context_;
    RmFileHandle* right_fh_;

    std::vector<ColMeta> _abstract_cols;
    size_t _abstract_len;

    const std::vector<ColMeta> left_cols_;
    const std::vector<ColMeta> right_cols_;

    std::unique_ptr<RmRecord> left_tuple_;
    std::unique_ptr<RmRecord> right_tuple_; // 保存当前找到的右表元组
    std::unique_ptr<IxScan> index_scan_;
    bool is_end_;
    Condition index_cond_; // 单独保存用于索引扫描的条件
    std::vector<Condition> other_conds_; // 【新增】用于扫描后过滤的条件

    bool judgeOperator(int change, Condition cond) {
        bool result = false;
        switch (cond.op) {
            case OP_EQ: result = (change == 0); break;
            case OP_NE: result = (change != 0); break;
            case OP_LT: result = (change < 0); break;
            case OP_GT: result = (change > 0); break;
            case OP_LE: result = (change <= 0); break;
            case OP_GE: result = (change >= 0); break;
        }
        return result;
    }

    // 用于安全地检查列是否存在
    bool col_exists(const std::vector<ColMeta>& cols, const TabCol& target_col) {
        auto it = std::find_if(cols.begin(), cols.end(), [&](const ColMeta& col) {
            return col.tab_name == target_col.tab_name && col.name == target_col.col_name;
        });
        return it != cols.end();
    }

    // 判断单个条件是否满足
    bool is_satisfied(const Condition& cond, const RmRecord* left, const RmRecord* right) {
        const ColMeta* lhs_meta = nullptr;
        char* lhs_val = nullptr;
        bool final_result = false;
        if (col_exists(left_cols_, cond.lhs_col)) {
            lhs_meta = &(*get_col(left_cols_, cond.lhs_col));
            lhs_val = left->data + lhs_meta->offset;
        } else if (col_exists(right_cols_, cond.lhs_col)) {
            lhs_meta = &(*get_col(right_cols_, cond.lhs_col));
            lhs_val = right->data + lhs_meta->offset;
        } else {
            throw ColumnNotFoundError(cond.lhs_col.tab_name + '.' + cond.lhs_col.col_name);
        }

        if (cond.is_rhs_val) {
            final_result = Compare(cond, *lhs_meta, lhs_meta->type, lhs_val, cond.rhs_val.type, cond.rhs_val.raw->data);
        } else {
            const ColMeta* rhs_meta = nullptr;
            char* rhs_val = nullptr;
            
            if (col_exists(left_cols_, cond.rhs_col)) {
                rhs_meta = &(*get_col(left_cols_, cond.rhs_col));
                rhs_val = left->data + rhs_meta->offset;
            } else if (col_exists(right_cols_, cond.rhs_col)) {
                rhs_meta = &(*get_col(right_cols_, cond.rhs_col));
                rhs_val = right->data + rhs_meta->offset;
            } else {
                throw ColumnNotFoundError(cond.rhs_col.tab_name + '.' + cond.rhs_col.col_name);
            }
            final_result = Compare(cond, *lhs_meta, lhs_meta->type, lhs_val, rhs_meta->type, rhs_val);
        }
        return final_result;
    }
    
    void find_next_match() {
        while (!is_end_) {
            while (index_scan_ && !index_scan_->is_end()) {
                Rid right_rid = index_scan_->rid();
                right_tuple_ = right_fh_->get_record(right_rid, context_);
                bool all_conds_match = true;
                if (!is_satisfied(index_cond_, left_tuple_.get(), right_tuple_.get())) {
                    all_conds_match = false;
                }
                if (all_conds_match) {
                    for (const auto& cond : other_conds_) {
                        if (!is_satisfied(cond, left_tuple_.get(), right_tuple_.get())) {
                            all_conds_match = false;
                            break;
                        }
                    }
                }
                if (all_conds_match) {
                    return;
                }
                index_scan_->next();
            }

            left_->nextTuple();
            if (left_->is_end()) {
                is_end_ = true;
                return;
            }
            get_next_left_tuple_and_init_scan();
        }
    }

    void get_next_left_tuple_and_init_scan() {
        if (left_->is_end()) {
            is_end_ = true;
            index_scan_ = nullptr;
            return;
        }
        
        left_tuple_ = left_->Next();
        if (left_tuple_ == nullptr) {
            is_end_ = true;
            index_scan_ = nullptr;
            return;
        }
        char* prefix_key_value = left_tuple_->data + get_col(left_cols_, index_cond_.lhs_col)->offset;
        int prefix_len = get_col(left_cols_, index_cond_.lhs_col)->len;

        const auto& right_table_meta = sm_manager_->db_.get_table(right_tab_name_);
        const IndexMeta* target_index_meta = nullptr;
        for (const auto& index : right_table_meta.indexes) {
            if (!index.cols.empty() && index.cols[0].name == index_cond_.rhs_col.col_name) {
                target_index_meta = &index;
                break;
            }
        }

        if (target_index_meta == nullptr) {
            throw InternalError("INLJ Executor: Could not find suitable index meta for column " + index_cond_.rhs_col.col_name);
        }
        
        int full_key_len = target_index_meta->col_tot_len;
        char low_key[full_key_len];
        char high_key[full_key_len];

        memcpy(low_key, prefix_key_value, prefix_len);
        memcpy(high_key, prefix_key_value, prefix_len);

        int current_offset = prefix_len;
        for (size_t j = 1; j < target_index_meta->cols.size(); j++) {
            const auto& col = target_index_meta->cols[j];
            if (col.type == TYPE_INT) {
                *reinterpret_cast<int*>(low_key + current_offset) = INT_MIN;
                *reinterpret_cast<int*>(high_key + current_offset) = INT_MAX;
            }
            current_offset += col.len;
        }

        auto index_handle = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(right_tab_name_, target_index_meta->cols)).get();
        Iid lower = index_handle->lower_bound(low_key);
        Iid upper = index_handle->upper_bound(high_key);

        index_scan_ = std::make_unique<IxScan>(index_handle, lower, upper, sm_manager_->get_bpm());
    }

public:
    IndexNestedLoopJoinExecutor(std::unique_ptr<AbstractExecutor> left,
                                const std::string& right_tab_name,
                                std::vector<Condition> conds,
                                SmManager* sm_manager,
                                Context* context)
        : left_(std::move(left)),
          right_tab_name_(right_tab_name),
          conds_(std::move(conds)),
          sm_manager_(sm_manager),
          context_(context),
          left_cols_(left_->cols()),
          right_cols_(sm_manager->db_.get_table(right_tab_name_).cols),
          is_end_(false)
    {
        right_fh_ = sm_manager_->fhs_.at(right_tab_name_).get();
        if (conds_.empty()) {
            throw InternalError("INLJ Executor requires at least one condition.");
        }
        bool index_cond_found = false;
        const auto& right_table_meta = sm_manager_->db_.get_table(right_tab_name_);
        std::map<CompOp, CompOp> swap_op_map = {
            {OP_EQ, OP_EQ}, {OP_NE, OP_NE},
            {OP_LT, OP_GT}, {OP_GT, OP_LT},
            {OP_LE, OP_GE}, {OP_GE, OP_LE}
        };
        for (auto& cond : conds_) {
            if (cond.is_rhs_val) {
                other_conds_.push_back(cond);
                continue;
            }
            bool lhs_is_left = col_exists(left_cols_, cond.lhs_col);
            bool rhs_is_right = col_exists(right_cols_, cond.rhs_col);
            bool lhs_is_right = col_exists(right_cols_, cond.lhs_col);
            bool rhs_is_left = col_exists(left_cols_, cond.rhs_col);

            if (lhs_is_right && rhs_is_left) {
                std::swap(cond.lhs_col, cond.rhs_col);
                cond.op = swap_op_map.at(cond.op);
            }
            lhs_is_left = col_exists(left_cols_, cond.lhs_col);
            rhs_is_right = col_exists(right_cols_, cond.rhs_col);
            
            if (lhs_is_left && rhs_is_right && !index_cond_found &&
                is_index_prefix_usable(right_table_meta, cond.rhs_col.col_name)) 
            {
                index_cond_ = cond;
                index_cond_found = true;
            } else {
                other_conds_.push_back(cond);
            }
        }

        if (!index_cond_found) {
            auto it = std::find_if(conds_.begin(), conds_.end(), [](const Condition& c){ return !c.is_rhs_val; });
            if (it != conds_.end()) {
                index_cond_ = *it;
                if (col_exists(right_cols_, index_cond_.lhs_col)) {
                    std::swap(index_cond_.lhs_col, index_cond_.rhs_col);
                    index_cond_.op = swap_op_map.at(index_cond_.op);
                }
            } else {
                 throw InternalError("INLJ chosen but no join condition found at all.");
            }
        }
        _abstract_cols = left_cols_;
        size_t left_len = left_->tupleLen();
        for (const auto& const_col : right_cols_) {
            ColMeta modified_col = const_col;
            modified_col.offset += left_len;
            _abstract_cols.push_back(modified_col);
        }

        size_t right_len = 0;
        if (!right_table_meta.cols.empty()) {
            right_len = right_table_meta.cols.back().offset + right_table_meta.cols.back().len;
        }
        _abstract_len = left_len + right_len;
    }

    void beginTuple() override {
        left_->beginTuple();
        is_end_ = left_->is_end();
        if (!is_end_) {
            get_next_left_tuple_and_init_scan();
            find_next_match();
        }
    }

    void nextTuple() override {
        if (is_end_) return;
        if (index_scan_ && !index_scan_->is_end()) {
            index_scan_->next();
        }
        find_next_match();
    }

    std::unique_ptr<RmRecord> Next() override {
        if (is_end_) {
            return nullptr;
        }
        auto result_tuple = std::make_unique<RmRecord>(_abstract_len);
        memcpy(result_tuple->data, left_tuple_->data, left_tuple_->size);
        memcpy(result_tuple->data + left_tuple_->size, right_tuple_->data, right_tuple_->size);

        return result_tuple;
    }

    bool is_end() const override { return is_end_; }
    const std::vector<ColMeta>& cols() const override { return _abstract_cols; }
    Rid& rid() override { return _abstract_rid; }
    size_t tupleLen() const override { return _abstract_len; }
};