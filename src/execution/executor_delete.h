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

class DeleteExecutor : public AbstractExecutor {
   private:
    TabMeta tab_;                   // 表的元数据
    RmFileHandle *fh_;              // 表的数据文件句柄
    std::string tab_name_;          // 表名称
    SmManager *sm_manager_;


    // 【修改1】用子执行器指针替代 rids_ 和 conds_
    std::unique_ptr<AbstractExecutor> child_executor_;
    bool done_ = false;
    // std::vector<Rid> rids_;         // 需要删除的记录的位置
    // std::vector<Condition> conds_;  // delete的条件

   public:
    // DeleteExecutor(SmManager *sm_manager, const std::string &tab_name, std::vector<Condition> conds,
    //                std::vector<Rid> rids, Context *context) {
    //     sm_manager_ = sm_manager;
    //     tab_name_ = tab_name;
    //     tab_ = sm_manager_->db_.get_table(tab_name);
    //     fh_ = sm_manager_->fhs_.at(tab_name).get();
    //     conds_ = conds;
    //     rids_ = rids;
    //     context_ = context;
    // }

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
    //         context_->txn_->append_write_record(new WriteRecord(WType::DELETE_TUPLE, tab_name_, it, delete_record));
    //     }
    //     return nullptr;
    // }

    // 【修改2】改造构造函数
    DeleteExecutor(SmManager *sm_manager, const std::string &tab_name,
                   std::unique_ptr<AbstractExecutor> child, Context *context)
        : tab_name_(tab_name), child_executor_(std::move(child))
    {
        sm_manager_ = sm_manager;
        tab_ = sm_manager_->db_.get_table(tab_name_);
        fh_ = sm_manager_->fhs_.at(tab_name_).get();
        context_ = context;
    }

    // 【修改3】重写 Next() 函数的逻辑
    std::unique_ptr<RmRecord> Next() override {
        if (done_) {
            return nullptr;
        }

        child_executor_->beginTuple();
        while (auto record = child_executor_->Next()) {
            Rid rid = child_executor_->rid();
            
            // ========== 以下是原有的单条记录删除逻辑 ==========

            // 构造记录副本，用于写日志
            RmRecord record_for_log(record->size);
            memcpy(record_for_log.data, record->data, record->size);

            // 1. 从所有索引中删除条目
            for (const auto& index_meta : tab_.indexes) {
                auto& index_handler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, index_meta.cols));
                // 从 record 中提取key
                int key_len = index_meta.col_tot_len;
                char key[key_len];
                // ... (你原来的提取key的逻辑) ...
                index_handler->delete_entry(key, context_->txn_);
            }

            // 2. 从表中删除记录
            fh_->delete_record(rid, context_);

            // 3. 记录事务日志
            context_->txn_->append_write_record(new WriteRecord(WType::DELETE_TUPLE, tab_name_, rid, record_for_log));
        }

        done_ = true;
        return nullptr;
    }

    Rid &rid() override {
        return _abstract_rid;
    }
};