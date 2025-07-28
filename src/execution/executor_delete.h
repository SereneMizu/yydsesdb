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
        for (auto it : rids_) {
            auto ridRecord = fh_->get_record(it, context_);
            RmRecord delete_record(ridRecord->size);
            memcpy(delete_record.data, ridRecord->data, ridRecord->size); 

            // ======================修改======================
            // --- WAL 修改开始 ---
            // 1. 在删除前，创建Delete日志记录
            DeleteLogRecord log_record(context_->txn_->get_transaction_id(), delete_record, it, tab_name_);
            log_record.prev_lsn_ = context_->txn_->get_prev_lsn();

            // 2. 将日志写入日志管理器
            lsn_t current_lsn = context_->log_mgr_->add_log_to_buffer(&log_record);

            // 3. 更新事务的LSN链
            context_->txn_->set_prev_lsn(current_lsn);

            // 4. 正确构造PageId
            PageId page_id = { .fd = fh_->GetFd(), .page_no = it.page_no };
            
            // 5. 更新被修改页面的PageLSN (在删除后更新)
            Page* page = sm_manager_->get_bpm()->fetch_page(page_id);
            page->set_page_lsn(current_lsn);
            std::cout << "[DEBUG] Page " << page_id.page_no << " LSN set to " << current_lsn << std::endl;
            sm_manager_->get_bpm()->unpin_page(page_id, true /* is_dirty */);
            // --- WAL 修改结束 ---
            // ===============================================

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
            fh_->delete_record(it, context_);

            // --- 废弃旧的事务机制 ---
            // 事务
            // context_->txn_->append_write_record(new WriteRecord(WType::DELETE_TUPLE, tab_name_, it, delete_record));
        }
        return nullptr;
    }

    Rid &rid() override {
        return _abstract_rid;
    }
};