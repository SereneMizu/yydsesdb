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
        // 在MVCC模式下，总是创建删除意图记录，表示当前事务正在执行删除操作
        if (context_->txn_ && context_->txn_mgr_ && 
            context_->txn_mgr_->get_concurrency_mode() == ConcurrencyMode::MVCC) {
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
        
        // 如果没有找到可见的匹配记录，直接返回
        if (rids_.empty()) {
            return nullptr;
        }
        
        for (auto it : rids_) {
            // 在MVCC模式下，我们需要获取记录的原始数据来创建撤销日志
            // 但删除操作本身应该总是执行，不管记录当前是否可见
            
            // 首先尝试获取可见版本用于索引删除和撤销日志
            auto ridRecord = fh_->get_record(it, context_);
            
            if (ridRecord != nullptr) {
                // 记录可见，正常处理索引删除
                RmRecord delete_record(ridRecord->size);
                memcpy(delete_record.data, ridRecord->data, ridRecord->size);
                
                //留了加索引相关的位置
                for (auto &indexItem : tab_.indexes) {
                    auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
                    int length = indexItem.col_tot_len;
                    char key[length];
                    char *p = key;
                    for (int i = 0; i < indexItem.col_num; i++) {
                        const char *move = ridRecord->data + indexItem.cols[i].offset;
                        memcpy(p, move, indexItem.cols[i].len);
                        p += indexItem.cols[i].len;
                    }
                    indexHandler->delete_entry(key, context_->txn_);
                }
                
                // 执行删除操作
                fh_->delete_record(it, context_);
                // 事务
                context_->txn_->append_write_record(new WriteRecord(WType::DELETE_TUPLE, tab_name_, it, delete_record));
            } else {
                // 记录不可见，但仍需要执行删除操作（在MVCC模式下这会创建撤销日志）
                // 对于不可见的记录，我们需要直接读取物理记录来处理索引和撤销日志
                RmPageHandle page_handle = fh_->fetch_page_handle(it.page_no);
                if (Bitmap::is_set(page_handle.bitmap, it.slot_no)) {
                    // 物理记录存在，读取原始数据
                    char* slot = page_handle.get_slot(it.slot_no);
                    RmRecord delete_record(fh_->get_file_hdr().record_size, slot);
                    
                    // 处理索引删除
                    for (auto &indexItem : tab_.indexes) {
                        auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
                        int length = indexItem.col_tot_len;
                        char key[length];
                        char *p = key;
                        for (int i = 0; i < indexItem.col_num; i++) {
                            const char *move = slot + indexItem.cols[i].offset;
                            memcpy(p, move, indexItem.cols[i].len);
                            p += indexItem.cols[i].len;
                        }
                        indexHandler->delete_entry(key, context_->txn_);
                    }
                    
                    // 执行删除操作
                    fh_->delete_record(it, context_);
                    // 事务
                    context_->txn_->append_write_record(new WriteRecord(WType::DELETE_TUPLE, tab_name_, it, delete_record));
                }
            }
        }
        return nullptr;
    }

    Rid &rid() override {
        return _abstract_rid;
    }
};