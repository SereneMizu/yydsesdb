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

            // 构造新记录
            RmRecord updateRecord(record->size);
            memcpy(updateRecord.data, record->data, record->size); // 先拷贝旧记录
            std::unique_ptr<char[]> newItem(new char[record->size]);
            memcpy(newItem.get(), record->data, record->size);
            for (SetClause &setItem : set_clauses_) {
                auto col_meta = tab_.get_col(setItem.lhs.col_name);
                memcpy(newItem.get() + col_meta->offset, setItem.rhs.raw->data, col_meta->len);
            }

            // ======================修改======================
             // --- WAL 修改开始 ---
            // 1. 在更新前，创建Update日志记录
            UpdateLogRecord log_record(context_->txn_->get_transaction_id(), *record, updateRecord, it, tab_name_);
            log_record.prev_lsn_ = context_->txn_->get_prev_lsn();

            // 2. 将日志写入日志管理器
            lsn_t current_lsn = context_->log_mgr_->add_log_to_buffer(&log_record);
            // 3. 更新事务的LSN链
            context_->txn_->set_prev_lsn(current_lsn);

            // 4. 正确构造PageId
            PageId page_id = { .fd = fh_->GetFd(), .page_no = it.page_no };
            
            // 5. 使用完整的PageId来获取页面并更新其LSN
            Page* page = sm_manager_->get_bpm()->fetch_page(page_id);
            page->set_page_lsn(current_lsn);
            std::cout << "[DEBUG] Page " << page_id.page_no << " LSN set to " << current_lsn << std::endl;
            sm_manager_->get_bpm()->unpin_page(page_id, true /* is_dirty */);
            // --- WAL 修改结束 ---
            // ===============================================

            for (auto &indexItem : tab_.indexes) {
                auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
                int length = indexItem.col_tot_len;
                char key[length];
                char *p = key;
                for (int i = 0; i < indexItem.col_num; i++) {
                    const char *move = record->data + indexItem.cols[i].offset;
                    memcpy(p, move, indexItem.cols[i].len);
                    p += indexItem.cols[i].len;
                }
                indexHandler->delete_entry(key, context_->txn_);
                indexHandler->insert_entry(key, it, context_->txn_);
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
                    bool conflict = false;
                    for (auto &rid : exists) {
                        if (!(rid == it)) {
                            conflict = true;
                            break;
                        }
                    }
                    if (conflict) {
                        throw RMDBError("index is exist");
                    }
                }
            }
            fh_->update_record(it, newItem.get(), context_);

            // --- 废弃旧的事务机制 ---
            // 事务
            // context_->txn_->append_write_record(new WriteRecord(WType::UPDATE_TUPLE, tab_name_, it, updateRecord));
            for (auto &indexItem : tab_.indexes) {
                auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
                int length = indexItem.col_tot_len;
                char key[length];
                char *p = key;
                for (int i = 0; i < indexItem.col_num; i++) {
                    const char *move = newItem.get() + indexItem.cols[i].offset;
                    memcpy(p, move, indexItem.cols[i].len);
                    p += indexItem.cols[i].len;
                }
                indexHandler->insert_entry(key, it, context_->txn_);
            }
        }
        return nullptr;
    }

    Rid &rid() override {
        return _abstract_rid;
    }
};