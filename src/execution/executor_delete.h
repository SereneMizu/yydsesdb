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

    // std::unique_ptr<RmRecord> Next() override {
    //     for (auto it : rids_) {
    //         auto ridRecord = fh_->get_record(it, context_);
    //         RmRecord delete_record(ridRecord->size);
            
    //         memcpy(delete_record.data, ridRecord->data, ridRecord->size);
    //         //留了加索引相关的位置
    //         for (auto &indexItem : tab_.indexes) {
    //             auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
    //             int length = indexItem.col_tot_len;
    //             char key[length];
    //             char *p = key;
    //             for (int i = 0; i < indexItem.col_num; i++) {
    //                 const char *move = ridRecord->data + indexItem.cols[i].offset;
    //                 memcpy(p, move, indexItem.cols[i].len);
    //                 p += indexItem.cols[i].len;
    //             }
    //             indexHandler->delete_entry(key, context_->txn_);
    //         }
    //         fh_->delete_record(it, context_);
    //         // 事务
    //         DeleteLogRecord* deleteLog = new DeleteLogRecord(context_->txn_->get_transaction_id(),delete_record,it,tab_name_);
    //         deleteLog->prev_lsn_ = context_->txn_->get_prev_lsn();
    //         context_->txn_->set_prev_lsn(context_->log_mgr_->add_log_to_buffer(deleteLog));
    //         context_->txn_->append_write_record(new WriteRecord(WType::DELETE_TUPLE, tab_name_, it, delete_record));
    //     }
    //     return nullptr;
    // }
    std::unique_ptr<RmRecord> Next() override {
        for (auto it : rids_) {
            auto ridRecord = fh_->get_record(it, context_);
            RmRecord delete_record(ridRecord->size);
            memcpy(delete_record.data, ridRecord->data, ridRecord->size);
            
            // 【修改】调整操作顺序和日志记录逻辑
            // 1. 先从所有索引中删除条目（让索引自己写日志）
            for (auto &indexItem : tab_.indexes) {
                auto index_name = sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols);
                auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
                int length = indexItem.col_tot_len;
                char key[length];
                char *p = key;
                for (int i = 0; i < indexItem.col_num; i++) {
                    const char *move = ridRecord->data + indexItem.cols[i].offset;
                    memcpy(p, move, indexItem.cols[i].len);
                    p += indexItem.cols[i].len;
                }
                // 调用新的接口
                indexHandler->delete_entry(key, context_->txn_, tab_name_, index_name);
            }
            fh_->delete_record(it, context_);
            // 事务
            DeleteLogRecord* deleteLog = new DeleteLogRecord(context_->txn_->get_transaction_id(),delete_record,it,tab_name_);
            deleteLog->prev_lsn_ = context_->txn_->get_prev_lsn();
            context_->txn_->set_prev_lsn(context_->log_mgr_->add_log_to_buffer(deleteLog));
            delete deleteLog;
            
            // 【删除】对事务 write_record 的追加
            // context_->txn_->append_write_record(new WriteRecord(WType::DELETE_TUPLE, tab_name_, it, delete_record));
        }
        return nullptr;
    }

    Rid &rid() override {
        return _abstract_rid;
    }
};