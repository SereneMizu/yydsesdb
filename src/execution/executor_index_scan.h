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

#include <climits>
#include "execution_defs.h"
#include "execution_manager.h"
#include "executor_abstract.h"
#include "index/ix.h"
#include "system/sm.h"

class IndexScanExecutor : public AbstractExecutor {
private:
    std::string tab_name_; // 表名称
    TabMeta tab_; // 表的元数据
    std::vector<Condition> conds_; // 扫描条件
    RmFileHandle *fh_; // 表的数据文件句柄
    std::vector<ColMeta> cols_; // 需要读取的字段
    size_t len_; // 选取出来的一条记录的长度
    std::vector<Condition> fed_conds_; // 扫描条件，和conditions_字段相同
    std::vector<std::string> index_col_names_; // index scan涉及到的索引包含的字段
    IndexMeta index_meta_; // index scan涉及到的索引元数据

    Rid rid_;
    std::unique_ptr<RecScan> scan_;
    IxIndexHandle *ih_;

    SmManager *sm_manager_;

    bool is_end_;
    bool is_gap_locked_; // 标记是否加了GAP锁
    Iid lb;
    Iid ub;
    Iid tem;

public:
    Rid &rid() override { return rid_; }

    size_t tupleLen() const { return len_; };

    const std::vector<ColMeta> &cols() const { return tab_.cols; };

    std::string getType() { return "IndexScanExecutor"; };

    bool is_end() const { return scan_->is_end(); };

    IndexScanExecutor(SmManager *sm_manager, std::string tab_name, std::vector<Condition> conds,
                      std::vector<std::string> index_col_names,
                      IndexMeta index_meta, Context *context) {
        sm_manager_ = sm_manager;
        context_ = context;
        tab_name_ = std::move(tab_name);
        tab_ = sm_manager_->db_.get_table(tab_name_);
        conds_ = std::move(conds);
        index_col_names_ = index_col_names;
        index_meta_ = index_meta;
        fh_ = sm_manager_->fhs_.at(tab_name_).get();
        auto index_name = sm_manager_->get_ix_manager()->get_index_name(tab_name_, index_meta_.cols);
        ih_ = sm_manager_->ihs_.at(index_name).get();
        cols_ = tab_.cols;
        len_ = cols_.back().offset + cols_.back().len;

        for (auto &cond: conds_) {
            if (cond.lhs_col.tab_name != tab_name_) {
                assert(!cond.is_rhs_val && cond.rhs_col.tab_name == tab_name_);
                std::swap(cond.lhs_col, cond.rhs_col);
                if(cond.op == OP_LT) cond.op = OP_GT;
                else if(cond.op == OP_GT) cond.op = OP_LT;
                else if(cond.op == OP_LE) cond.op = OP_GE;
                else if(cond.op == OP_GE) cond.op = OP_LE;
            }
        }
        fed_conds_ = conds_;
        is_end_ = false;

        RmRecord lower_key(index_meta_.col_tot_len), upper_key(index_meta_.col_tot_len);

        size_t offset = 0;
        for (const auto &col: index_meta_.cols) {
            Value upper, lowwer;
            if (col.type == TYPE_INT) {
                upper.set_int(INT32_MAX);
                lowwer.set_int(INT32_MIN);
                upper.init_raw(col.len);
                lowwer.init_raw(col.len);
            } else if (col.type == TYPE_FLOAT) {
                upper.set_float(__FLT_MAX__);
                lowwer.set_float(-__FLT_MAX__);
                upper.init_raw(col.len);
                lowwer.init_raw(col.len);
            } else if (col.type == TYPE_STRING) {
                upper.set_str(std::string(col.len, 255));
                lowwer.set_str(std::string(col.len, 0));
                upper.init_raw(col.len);
                lowwer.init_raw(col.len);
            } else {
                throw RMDBError("No type match");
            }
            for (auto cond: fed_conds_) {
                if (cond.lhs_col.col_name == col.name && cond.is_rhs_val) {
                    if (cond.op == OP_EQ) {
                        if (cond.rhs_val > lowwer) lowwer = cond.rhs_val;
                        if (cond.rhs_val < upper) upper = cond.rhs_val;
                    } else if (cond.op == OP_GT || cond.op == OP_GE) {
                        if (cond.rhs_val > lowwer) lowwer = cond.rhs_val;
                    } else if (cond.op == OP_LT || cond.op == OP_LE) {
                        if (cond.rhs_val < upper) upper = cond.rhs_val;
                    }
                }
            }
            memcpy(upper_key.data + offset, upper.raw->data, col.len);
            memcpy(lower_key.data + offset, lowwer.raw->data, col.len);
            offset += col.len;
        }
        // 加共享锁(S锁)
        if (context_ != nullptr) {
            context_->lock_mgr_->lock_shared_on_table(context_->txn_, fh_->GetFd());
        }
        lb = ih_->lower_bound(lower_key.data);
        ub = ih_->upper_bound(upper_key.data);
    }

    void beginTuple() override {
        scan_ = std::make_unique<IxScan>(ih_, lb, ub, sm_manager_->get_bpm());

        while (!scan_->is_end()) {
            bool find = true;
            rid_ = scan_->rid();
            auto record = fh_->get_record(rid_, context_);
            for (const auto &fedCond: fed_conds_) {
                auto col = *get_col(cols_, fedCond.lhs_col);
                auto value = fetchValue(record, col);
                if (fedCond.is_rhs_val && !compareValue(value, fedCond.rhs_val, fedCond.op)) {
                    find = false;
                    break;
                }
            }
            if (find) break;
            scan_->next();
        }
    }

    void nextTuple() override {
        scan_->next();
        while (!scan_->is_end()) {
            rid_ = scan_->rid();
            bool find = true;
            auto record = fh_->get_record(rid_, context_);
            for (const auto &fedCond: fed_conds_) {
                auto col = *get_col(cols_, fedCond.lhs_col);
                auto value = fetchValue(record, col);
                if (fedCond.is_rhs_val && !compareValue(value, fedCond.rhs_val, fedCond.op)) {
                    find = false;
                    break;
                }
            }
            if (find) break;
            scan_->next();
        }
    }

    std::unique_ptr<RmRecord> Next() override {
        return fh_->get_record(rid_, context_);
    }
};
