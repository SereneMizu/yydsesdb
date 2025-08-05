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
#include "record/rm_defs.h"
#include "recovery/log_manager.h"
#include "system/sm.h"

class UpdateExecutor : public AbstractExecutor {
   private:
    TabMeta tab_;
    std::vector<Condition> conds_;
    RmFileHandle *fh_;
    std::vector<Rid> rids_;
    std::string tab_name_;
    std::vector<SetClause> set_clauses_;
    SmManager *sm_manager_;

   public:
    UpdateExecutor(SmManager *sm_manager, const std::string &tab_name, std::vector<SetClause> set_clauses,
                   std::vector<Condition> conds, std::vector<Rid> rids, Context *context) {
        sm_manager_ = sm_manager;
        tab_name_ = tab_name;
        set_clauses_ = set_clauses;
        tab_ = sm_manager_->db_.get_table(tab_name);
        fh_ = sm_manager_->fhs_.at(tab_name).get();
        conds_ = conds;
        rids_ = rids;
        context_ = context;
    }
    std::unique_ptr<RmRecord> Next() override {
        for (auto &it : rids_) {
            auto record = fh_->get_record(it, context_);
            RmRecord updateRecord(record->size);
            memcpy(updateRecord.data, record->data, record->size);
            std::unique_ptr<char[]> newItem(new char[record->size]);
            memcpy(newItem.get(), record->data, record->size);
            for (SetClause &setItem : set_clauses_) {
                auto col_meta = tab_.get_col(setItem.lhs.col_name);
                Value value;
                if (setItem.isColomn) {
                    if (col_meta->type == TYPE_FLOAT) {
                        value.type = TYPE_FLOAT;
                        float old_value = *(float *)(record->data + col_meta->offset);
                        value.set_float(old_value + setItem.rhs.float_val);
                    } else if (col_meta->type == TYPE_INT) {
                        value.type = TYPE_INT;
                        int old_value = *(int *)(record->data + col_meta->offset);
                        value.set_int(old_value + setItem.rhs.int_val);
                    }
                } else {
                    if (col_meta->type == TYPE_FLOAT) {
                        value.type = TYPE_FLOAT;
                        value.set_float(setItem.rhs.float_val);
                    } else if (col_meta->type == TYPE_INT) {
                        value.type = TYPE_INT;
                        value.set_int(setItem.rhs.int_val);
                    }
                    else if(col_meta->type == TYPE_STRING){
                        value.type = TYPE_STRING;
                        value.set_str(setItem.rhs.str_val);
                    }
                }
                value.init_raw(col_meta->len);
                memcpy(newItem.get() + col_meta->offset, value.raw->data, col_meta->len);
            }

            for (auto &indexItem : tab_.indexes) {
                auto &indexHandler = sm_manager_->ihs_.at(
                    sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
                int length = indexItem.col_tot_len;
                char key[length];
                char *p = key;
                for (int i = 0; i < indexItem.col_num; i++) {
                    const char *move = newItem.get() + indexItem.cols[i].offset;
                    memcpy(p, move, indexItem.cols[i].len);
                    p += indexItem.cols[i].len;
                }

                std::vector<Rid> exists;
                if (indexHandler->get_value(key, &exists, context_->txn_)) {
                    for (auto &rid : exists) {
                        if (!(rid == it)) {
                            throw RMDBError("index already exists");
                        }
                    }
                }
            }
            // 检查是否为MVCC模式
            bool is_mvcc_mode = context_->txn_ && context_->txn_mgr_ && 
                               context_->txn_mgr_->get_concurrency_mode() == ConcurrencyMode::MVCC;
            
            // 删除旧索引
            for (auto &indexItem : tab_.indexes) {
                auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
                int length = indexItem.col_tot_len;
                char *key = new char[length];
                char *p = key;
                for (int i = 0; i < indexItem.col_num; i++) {
                    const char *move = record->data + indexItem.cols[i].offset;
                    memcpy(p, move, indexItem.cols[i].len);
                    p += indexItem.cols[i].len;
                }
                
                if (is_mvcc_mode && !context_->is_rollback_ && context_->txn_->get_txn_mode()) {
                    // MVCC模式下的显式事务：只记录索引删除操作，不立即执行物理删除
                    context_->txn_->append_index_write_record(new IndexWriteRecord(WType::DELETE_TUPLE, tab_name_, it, *record, key, length));
                } else {
                    // 非MVCC模式、回滚操作或隐式事务：立即执行物理删除
                    indexHandler->delete_entry(key, context_->txn_);
                    context_->txn_->append_index_write_record(new IndexWriteRecord(WType::DELETE_TUPLE, tab_name_, it, *record, key, length));
                }
                delete[] key;
            }
            
            // 插入新索引
            for (auto &indexItem : tab_.indexes) {
                auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
                int length = indexItem.col_tot_len;
                char *key = new char[length];
                char *p = key;
                for (int i = 0; i < indexItem.col_num; i++) {
                    const char *move = newItem.get() + indexItem.cols[i].offset;
                    memcpy(p, move, indexItem.cols[i].len);
                    p += indexItem.cols[i].len;
                }
                
                // 插入操作在MVCC模式下可以立即执行
                indexHandler->insert_entry(key, it, context_->txn_);
                // 记录索引插入操作用于事务回滚
                RmRecord new_record(record->size, newItem.get());
                context_->txn_->append_index_write_record(new IndexWriteRecord(WType::INSERT_TUPLE, tab_name_, it, new_record, key, length));
                delete[] key;
            }
            fh_->update_record(it, newItem.get(), context_);
            RmRecord newRecord(record->size);
            memcpy(newRecord.data, newItem.get(), record->size);
            context_->txn_->append_write_record(new WriteRecord(WType::UPDATE_TUPLE, tab_name_, it, updateRecord));
            UpdateLogRecord* updateLog = new UpdateLogRecord(context_->txn_->get_transaction_id(), updateRecord, newRecord, it, tab_name_);
            updateLog->prev_lsn_ = context_->txn_->get_prev_lsn();
            context_->txn_->set_prev_lsn(context_->log_mgr_->add_log_to_buffer(updateLog));
        }
        return nullptr;
    }

    Rid &rid() override {
        return _abstract_rid;
    }
};