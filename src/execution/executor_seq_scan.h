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

#include "execution_defs.h"
#include "execution_manager.h"
#include "executor_abstract.h"
#include "index/ix.h"
#include "system/sm.h"
#include "transaction/txn_defs.h"

class SeqScanExecutor : public AbstractExecutor {
   private:
    std::string tab_name_;              // 表的名称
    std::vector<Condition> conds_;      // scan的条件
    RmFileHandle *fh_;                  // 表的数据文件句柄
    std::vector<ColMeta> cols_;         // scan后生成的记录的字段
    size_t len_;                        // scan后生成的每条记录的长度
    std::vector<Condition> fed_conds_;  // 同conds_，两个字段相同

    Rid rid_;
    std::unique_ptr<RecScan> scan_;  // table_iterator

    SmManager *sm_manager_;
    Context *context_;

   public:
    SeqScanExecutor(SmManager *sm_manager, std::string tab_name, std::vector<Condition> conds, Context *context) {
        sm_manager_ = sm_manager;
        tab_name_ = std::move(tab_name);
        conds_ = std::move(conds);
        TabMeta &tab = sm_manager_->db_.get_table(tab_name_);
        fh_ = sm_manager_->fhs_.at(tab_name_).get();
        cols_ = tab.cols;
        len_ = cols_.back().offset + cols_.back().len;

        context_ = context;

        fed_conds_ = conds_;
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
    void beginTuple() override {
        scan_ = std::make_unique<RmScan>(fh_);
        if (scan_->is_end()) {
            return;
        }
        while (!scan_->is_end()) {
            bool judge = true;
            rid_ = scan_->rid();
            
            // 检查记录可见性
            if (context_ != nullptr && context_->txn_mgr_ != nullptr && context_->txn_ != nullptr) {
                if (!context_->txn_mgr_->IsRecordVisible(rid_, context_->txn_)) {
                    scan_->next();
                    continue;
                }
            }
            
            auto RecordPtr = fh_->get_record(rid_, context_);
            // 检查记录是否存在，如果为空则跳过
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
            
            // 检查记录可见性
            if (context_ != nullptr && context_->txn_mgr_ != nullptr && context_->txn_ != nullptr) {
                if (!context_->txn_mgr_->IsRecordVisible(rid_, context_->txn_)) {
                    scan_->next();
                    continue;
                }
            }
            
            auto RecordPtr = fh_->get_record(rid_, context_);
            // 检查记录是否存在，如果为空则跳过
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
        return fh_->get_record(rid_, context_);
    }
    size_t tupleLen() const {
        return len_;
    };
    Rid &rid() override {
        return rid_;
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
    bool is_end() const override {
        return scan_->is_end();
    };
    const std::vector<ColMeta> &cols() const {
        return cols_;
    };
};