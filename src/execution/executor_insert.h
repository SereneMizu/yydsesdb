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
#include <cstddef>
#include <vector>

#include "common/context.h"
#include "execution_defs.h"
#include "execution_manager.h"
#include "executor_abstract.h"
#include "index/ix.h"
#include "system/sm.h"
#include "transaction/transaction.h"
#include "transaction/txn_defs.h"

class InsertExecutor : public AbstractExecutor {
   private:
    TabMeta tab_;                // 表的元数据
    std::vector<Value> values_;  // 需要插入的数据
    RmFileHandle *fh_;           // 表的数据文件句柄
    std::string tab_name_;       // 表名称
    Rid rid_;                    // 插入的位置，由于系统默认插入时不指定位置，因此当前rid_在插入后才赋值
    SmManager *sm_manager_;

   public:
    InsertExecutor(SmManager *sm_manager, const std::string &tab_name, std::vector<Value> values, Context *context) {
        sm_manager_ = sm_manager;
        tab_ = sm_manager_->db_.get_table(tab_name);
        values_ = values;
        tab_name_ = tab_name;
        if (values.size() != tab_.cols.size()) {
            throw InvalidValueCountError();
        }
        fh_ = sm_manager_->fhs_.at(tab_name).get();
        context_ = context;
    };

    std::unique_ptr<RmRecord> Next() override {
        // MV2PL模式：先获取表级意向排他锁
        // if (!context_->lock_mgr_->lock_intention_exclusive_on_table(context_->txn_, fh_->GetFd())) {
        //     throw TransactionAbortException(context_->txn_->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
        // }

        // Make record buffer
        RmRecord rec(fh_->get_file_hdr().record_size);
        for (size_t i = 0; i < values_.size(); i++) {
            auto &col = tab_.cols[i];
            auto &val = values_[i];
            if (col.type == TYPE_FLOAT && val.type == TYPE_INT) {
                val.type = TYPE_FLOAT;
                val.set_float(val.int_val);
            } else if (col.type != val.type) {
                throw IncompatibleTypeError(coltype2str(col.type), coltype2str(val.type));
            }
            val.init_raw(col.len);
            memcpy(rec.data + col.offset, val.raw->data, col.len);
        }
        for (auto &indexItem : tab_.indexes) {
            auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
            int length = indexItem.col_tot_len;
            char key[length];
            std::vector<Rid> r;
            char *p = key;
            for (int i = 0; i < indexItem.col_num; i++) {
                const char *move = rec.data + indexItem.cols[i].offset;
                memcpy(p, move, indexItem.cols[i].len);
                p += indexItem.cols[i].len;
            }
            if (indexHandler->get_value(key, &r, nullptr)) {
                // 检查对应记录的可见性
                bool conflict = false;
                for (auto &rid : r) {
                    auto existing_record = fh_->get_record(rid, nullptr);
                    if (existing_record != nullptr) {
                        conflict = true;
                        break;
                    }
                }
                if (conflict) {
                    for (auto &rid : r) {
                        // 检查是否存在未提交的删除操作
                        auto version_link = context_->txn_mgr_->GetVersionLink(rid);
                        if (version_link.has_value()) {
                            auto undo_link = version_link->prev_;
                            if (undo_link.IsValid()) {
                                auto prev_txn = context_->txn_mgr_->get_transaction(undo_link.prev_txn_);
                                if (prev_txn != nullptr &&
                                    prev_txn->get_transaction_id() != context_->txn_->get_transaction_id() &&
                                    prev_txn->get_state() == TransactionState::GROWING) {
                                    // 获取删除操作的记录
                                    auto undo_log = prev_txn->GetUndoLog(undo_link.prev_log_idx_);
                                    if (undo_log.is_deleted_) {
                                        // 比较删除记录和要插入记录的主键值
                                        auto deleted_record = undo_log.old_record_;
                                        char key_of_deleted_record[length];
                                        std::vector<Rid> r;
                                        char *p = key_of_deleted_record;
                                        for (int i = 0; i < indexItem.col_num; i++) {
                                            const char *move = deleted_record->data + indexItem.cols[i].offset;
                                            memcpy(p, move, indexItem.cols[i].len);
                                            p += indexItem.cols[i].len;
                                        }
                                        if (memcmp(key, key_of_deleted_record, indexItem.col_tot_len) == 0) {
                                            // 主键值匹配，说明要插入的记录与未提交的删除操作冲突
                                            throw TransactionAbortException(context_->txn_->get_transaction_id(),
                                                                            AbortReason::CONFLICT_ON_INSERT);
                                        }
                                    } else if (!undo_log.is_deleted_ && undo_log.old_record_ == nullptr) {
                                        throw TransactionAbortException(context_->txn_->get_transaction_id(),
                                                                        AbortReason::CONFLICT_ON_INSERT);
                                    }
                                }
                            }
                        }
                    }
                    // 如果没有找到未提交的删除操作，但记录存在，说明是普通的唯一键冲突
                    throw RMDBError("index is exist");
                }
            }
        }
        // Insert into record file
        rid_ = fh_->insert_record(rec.data, context_);

        // MV2PL模式：插入后对新记录申请行级排他锁
        if (!context_->lock_mgr_->lock_exclusive_on_record(context_->txn_, rid_, fh_->GetFd())) {
            throw TransactionAbortException(context_->txn_->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
        }

        // 事务
        context_->txn_->append_write_record(new WriteRecord(WType::INSERT_TUPLE, tab_name_, rid_));
        // Insert into index
        for (size_t i = 0; i < tab_.indexes.size(); ++i) {
            auto &index = tab_.indexes[i];
            auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, index.cols)).get();
            char *key = new char[index.col_tot_len];
            size_t offset = 0;
            for (size_t i = 0; i < index.col_num; ++i) {
                memcpy(key + offset, rec.data + index.cols[i].offset, index.cols[i].len);
                offset += index.cols[i].len;
            }
            ih->insert_entry(key, rid_, context_->txn_);

            delete[] key;  // 释放动态分配的key内存
        }
        return nullptr;
    }
    Rid &rid() override {
        return rid_;
    }
};