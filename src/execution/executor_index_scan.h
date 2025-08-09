// /* Copyright (c) 2023 Renmin University of China
// RMDB is licensed under Mulan PSL v2.
// You can use this software according to the terms and conditions of the Mulan PSL v2.
// You may obtain a copy of Mulan PSL v2 at:
//         http://license.coscl.org.cn/MulanPSL2
// THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
// EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
// MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
// See the Mulan PSL v2 for more details. */

#pragma once

#include "execution_defs.h"
#include "execution_manager.h"
#include "executor_abstract.h"
#include "index/ix.h"
#include "system/sm.h"

class IndexScanExecutor : public AbstractExecutor {
   private:
    std::string tab_name_;              // 表名称
    TabMeta tab_;                       // 表的元数据
    std::vector<Condition> conds_;      // 扫描条件
    RmFileHandle *fh_;                  // 表的数据文件句柄
    std::vector<ColMeta> cols_;         // 需要读取的字段
    size_t len_;                        // 选取出来的一条记录的长度
    std::vector<Condition> fed_conds_;  // 扫描条件，和conds_字段相同

    std::vector<std::string> index_col_names_;
    IndexMeta index_meta_;

    Rid rid_;
    std::unique_ptr<RecScan> scan_;

    SmManager *sm_manager_;
    Iid left;
    Iid right;

   public:
    IndexScanExecutor(SmManager *sm_manager, std::string tab_name, std::vector<Condition> conds, std::vector<std::string> index_col_names,
                      Context *context) {
        sm_manager_ = sm_manager;
        context_ = context;
        tab_name_ = std::move(tab_name);
        tab_ = sm_manager_->db_.get_table(tab_name_);
        conds_ = std::move(conds);
        // index_no_ = index_no;
        index_col_names_ = index_col_names;
        index_meta_ = *(tab_.get_index_meta(index_col_names_));
        fh_ = sm_manager_->fhs_.at(tab_name_).get();
        cols_ = tab_.cols;
        len_ = cols_.back().offset + cols_.back().len;
        std::map<CompOp, CompOp> swap_op = {
            {OP_EQ, OP_EQ},
            {OP_NE, OP_NE},
            {OP_LT, OP_GT},
            {OP_GT, OP_LT},
            {OP_LE, OP_GE},
            {OP_GE, OP_LE},
        };

        for (auto &cond : conds_) {
            if (cond.lhs_col.tab_name != tab_name_) {
                // lhs is on other table, now rhs must be on this table
                assert(!cond.is_rhs_val && cond.rhs_col.tab_name == tab_name_);
                // swap lhs and rhs
                std::swap(cond.lhs_col, cond.rhs_col);
                cond.op = swap_op.at(cond.op);
            }
        }
        fed_conds_ = conds_;
    }
    Value create_bound_value(ColType type, bool is_upper, size_t len) {
        Value val;
        switch (type) {
            case TYPE_INT:
                val.set_int(is_upper ? INT32_MAX : INT32_MIN);
                break;
            case TYPE_FLOAT:
                val.set_float(is_upper ? __FLT_MAX__ : -__FLT_MAX__);
                break;
            case TYPE_STRING: {
                char fill_char = is_upper ? static_cast<char>(255) : static_cast<char>(0);
                val.set_str(std::string(len, fill_char));
                break;
            }
            default:
                throw RMDBError("Unsupported column type for index scan");
        }
        val.init_raw(len);
        return val;
    }
    bool mainJudge(Condition &cond, RmRecord *aim) {
        ColType type;
        auto leftCol = cond.lhs_col;
        auto leftColMeta = get_col(cols_, leftCol);
        int length = leftColMeta->len;
        char *leftValue = aim->data + leftColMeta->offset;
        char *rightValue;
        if (cond.is_rhs_val) {
            type = cond.rhs_val.type;
            rightValue = cond.rhs_val.raw->data;
        } else {
            auto rightCol = cond.rhs_col;
            auto rightColMeta = get_col(cols_, rightCol);
            type = rightColMeta->type;
            rightValue = aim->data + rightColMeta->offset;
        }
        int change = ix_compare(leftValue, rightValue, type, length);
        return judgeOperator(change, cond);
    }
    bool judgeOperator(int change, Condition cond) {
        bool result = false;
        switch (cond.op) {
            case OP_NE: {
                if (change != 0) {
                    result = true;
                }
                break;
            }
            case OP_LT: {
                if (change == -1) {
                    result = true;
                }
                break;
            }
            case OP_GT: {
                if (change == 1) {
                    result = true;
                }
                break;
            }
            case OP_LE: {
                if (change != 1) {
                    result = true;
                }
                break;
            }
            case OP_GE: {
                if (change != -1) {
                    result = true;
                }
                break;
            }
            case OP_EQ: {
                if (change == 0) {
                    result = true;
                }
                break;
            }
        }
        return result;
    }
    void beginTuple() override {
        RmRecord lowKey(index_meta_.col_tot_len), highKey(index_meta_.col_tot_len);

        // 按索引列顺序构建查询键值，遵循联合索引前缀匹配原理
        size_t offset = 0;
        bool has_range_condition = false;
        
        for (size_t i = 0; i < index_meta_.cols.size() && !has_range_condition; ++i) {
            const auto &col = index_meta_.cols[i];
            
            // 查找该列的等值条件
            bool found_eq = false;
            Value eq_value;
            
            for (const auto &cond : fed_conds_) {
                if (cond.lhs_col.col_name == col.name && cond.is_rhs_val && cond.op == OP_EQ) {
                    eq_value = cond.rhs_val;
                    found_eq = true;
                    break;
                }
            }
            
            if (found_eq) {
                // 等值条件：low和high都设为相同值，继续处理下一列
                memcpy(lowKey.data + offset, eq_value.raw->data, col.len);
                memcpy(highKey.data + offset, eq_value.raw->data, col.len);
            } else {
                // 查找范围条件
                Value low_val = create_bound_value(col.type, false, col.len);
                Value high_val = create_bound_value(col.type, true, col.len);
                bool found_range = false;
                
                for (const auto &cond : fed_conds_) {
                    if (cond.lhs_col.col_name == col.name && cond.is_rhs_val) {
                        TabCol rightCol;
                        rightCol.col_name = cond.lhs_col.col_name;
                        rightCol.tab_name = tab_name_;
                        auto rightColMeta = get_col(cols_, rightCol);
                        
                        if (cond.op == OP_GT || cond.op == OP_GE) {
                            // 对于 > 或 >= 条件，更新下界
                            if (ix_compare(cond.rhs_val.raw->data, low_val.raw->data, rightColMeta->type, col.len) > 0) {
                                low_val = cond.rhs_val;
                                found_range = true;
                            }
                        } else if (cond.op == OP_LT || cond.op == OP_LE) {
                            // 对于 < 或 <= 条件，更新上界
                            if (ix_compare(cond.rhs_val.raw->data, high_val.raw->data, rightColMeta->type, col.len) < 0) {
                                high_val = cond.rhs_val;
                                found_range = true;
                            }
                        }
                    }
                }
                
                memcpy(lowKey.data + offset, low_val.raw->data, col.len);
                memcpy(highKey.data + offset, high_val.raw->data, col.len);
                
                if (found_range) {
                    has_range_condition = true;
                    // 遇到范围条件后，后续列设为极值
                    size_t temp_offset = offset + col.len;
                    for (size_t j = i + 1; j < index_meta_.cols.size(); ++j) {
                        const auto &next_col = index_meta_.cols[j];
                        Value min_val = create_bound_value(next_col.type, false, next_col.len);
                        Value max_val = create_bound_value(next_col.type, true, next_col.len);
                        memcpy(lowKey.data + temp_offset, min_val.raw->data, next_col.len);
                        memcpy(highKey.data + temp_offset, max_val.raw->data, next_col.len);
                        temp_offset += next_col.len;
                    }
                    break;
                } else {
                    // 没有找到该列的条件，后续列都设为极值
                    size_t temp_offset = offset + col.len;
                    for (size_t j = i + 1; j < index_meta_.cols.size(); ++j) {
                        const auto &next_col = index_meta_.cols[j];
                        Value min_val = create_bound_value(next_col.type, false, next_col.len);
                        Value max_val = create_bound_value(next_col.type, true, next_col.len);
                        memcpy(lowKey.data + temp_offset, min_val.raw->data, next_col.len);
                        memcpy(highKey.data + temp_offset, max_val.raw->data, next_col.len);
                        temp_offset += next_col.len;
                    }
                    break;
                }
            }
            
            offset += col.len;
        }
        auto ih_ = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, index_col_names_)).get();
        left = ih_->lower_bound(lowKey.data, context_->txn_);
        right = ih_->upper_bound(highKey.data, context_->txn_);
        scan_ = std::make_unique<IxScan>(ih_, left, right, sm_manager_->get_bpm(), context_->txn_);
        if (scan_->is_end()) {
            return;
        }
        while (!scan_->is_end()) {
            bool judge = true;
            rid_ = scan_->rid();
            auto RecordPtr = fh_->get_record(rid_, context_);
            if (RecordPtr == nullptr) {
                scan_->next();
                continue;
            }
            for (auto &it : fed_conds_) {
                if (!mainJudge(it, RecordPtr.get())) {
                    judge = false;
                    break;
                }
            }
            if (judge) {
                break;
            }
            scan_->next();
        }
        return;
    }

    void nextTuple() override {
        if (scan_->is_end()) {
            return;
        }
        scan_->next();
        while (!scan_->is_end()) {
            bool judge = true;
            rid_ = scan_->rid();
            auto RecordPtr = fh_->get_record(rid_, context_);
            if (RecordPtr == nullptr) {
                scan_->next();
                continue;
            }
            for (auto &it : fed_conds_) {
                if (!mainJudge(it, RecordPtr.get())) {
                    judge = false;
                    break;
                }
            }
            if (judge) {
                break;
            }
            scan_->next();
        }
    }

    std::unique_ptr<RmRecord> Next() override {
        auto record = fh_->get_record(rid_, context_);
        if (record == nullptr) {
            nextTuple();
            if (is_end()) {
                return nullptr;
            }
            return fh_->get_record(rid_, context_);
        }
        return record;
    }

    Rid &rid() override {
        return rid_;
    }
    bool is_end() const override {
        return scan_->is_end();
    };
    const std::vector<ColMeta> &cols() const {
        return cols_;
    };
    size_t tupleLen() const {
        return len_;
    };
};