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
#include "recovery/log_manager.h"
#include "system/sm.h"

class DeleteExecutor : public AbstractExecutor {
   private:
    TabMeta tab_;                   // 表的元数据
    std::vector<Condition> conds_;  // delete的条件
    RmFileHandle *fh_;              // 表的数据文件句柄
    std::vector<Rid> rids_;         // 需要删除的记录的位置
    std::string tab_name_;          // 表名称
    SmManager *sm_manager_;

   public:
    DeleteExecutor(SmManager *sm_manager, const std::string &tab_name, std::vector<Condition> conds,
                   std::vector<Rid> rids, Context *context) {
        sm_manager_ = sm_manager;
        tab_name_ = tab_name;
        tab_ = sm_manager_->db_.get_table(tab_name);
        fh_ = sm_manager_->fhs_.at(tab_name).get();
        conds_ = conds;
        rids_ = rids;
        context_ = context;
    }

    std::unique_ptr<RmRecord> Next() override {
        if (context_->txn_ && context_->txn_mgr_ &&
            context_->txn_mgr_->get_concurrency_mode() == ConcurrencyMode::MVCC) {
            // 检查是否有其他事务对同一表有删除意图
            if (context_->txn_mgr_->CheckDeleteIntentConflict(context_->txn_, tab_name_)) {
                throw TransactionAbortException(context_->txn_->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
            }
            
            // 创建一个虚拟的Rid来表示删除意图
            Rid intent_rid;
            intent_rid.page_no = -1;  // 使用特殊值表示这是删除意图
            intent_rid.slot_no = -1;

            // 检查插入冲突
            if (context_->txn_mgr_->CheckInsertConflict(context_->txn_, tab_name_)) {
                throw TransactionAbortException(context_->txn_->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
            }

            // 创建删除意图记录
            context_->txn_->append_write_record(new WriteRecord(WType::DELETE_INTENT, tab_name_, intent_rid));
        }

        if (rids_.empty()) {
            return nullptr;
        }

        for (auto it : rids_) {
            auto ridRecord = fh_->get_record(it, context_);
            RmRecord delete_record(ridRecord->size);

            memcpy(delete_record.data, ridRecord->data, ridRecord->size);
            
            // 检查是否为MVCC模式
            bool is_mvcc_mode = context_->txn_ && context_->txn_mgr_ && 
                               context_->txn_mgr_->get_concurrency_mode() == ConcurrencyMode::MVCC;
            
            // 处理索引删除
            for (auto &indexItem : tab_.indexes) {
                auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
                char *key = new char[indexItem.col_tot_len];
                size_t offset = 0;
                for (int i = 0; i < indexItem.col_num; i++) {
                    memcpy(key + offset, ridRecord->data + indexItem.cols[i].offset, indexItem.cols[i].len);
                    offset += indexItem.cols[i].len;
                }
                
                if (is_mvcc_mode && !context_->is_rollback_ && context_->txn_->get_txn_mode()) {
                    // MVCC模式下的显式事务：只记录索引删除操作，不立即执行物理删除
                    // 索引的物理删除将在事务提交时进行
                    context_->txn_->append_index_write_record(new IndexWriteRecord(WType::DELETE_TUPLE, tab_name_, it, delete_record, key, indexItem.col_tot_len));
                } else {
                    // 非MVCC模式、回滚操作或隐式事务：立即执行物理删除
                    indexHandler->delete_entry(key, context_->txn_);
                    // 记录索引操作用于事务回滚
                    context_->txn_->append_index_write_record(new IndexWriteRecord(WType::DELETE_TUPLE, tab_name_, it, delete_record, key, indexItem.col_tot_len));
                }
                delete[] key;  // 立即释放临时key内存
            }
            
            fh_->delete_record(it, context_);
            // 事务
            DeleteLogRecord *deleteLog = new DeleteLogRecord(context_->txn_->get_transaction_id(), delete_record, it, tab_name_);
            deleteLog->prev_lsn_ = context_->txn_->get_prev_lsn();
            context_->txn_->set_prev_lsn(context_->log_mgr_->add_log_to_buffer(deleteLog));
            context_->txn_->append_write_record(new WriteRecord(WType::DELETE_TUPLE, tab_name_, it, delete_record));
        }
        return nullptr;
    }

    Rid &rid() override {
        return _abstract_rid;
    }
};