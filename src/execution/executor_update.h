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
            // 1. 获取旧记录
            // auto record = fh_->get_record(it, context_);
            auto old_record_ptr = fh_->get_record(it, context_);

            // 构造新记录
            // RmRecord updateRecord(record->size);
            // memcpy(updateRecord.data, record->data, record->size); // 先拷贝旧记录
            // std::unique_ptr<char[]> newItem(new char[record->size]);
            // memcpy(newItem.get(), record->data, record->size);
            // for (SetClause &setItem : set_clauses_) {
            //     auto col_meta = tab_.get_col(setItem.lhs.col_name);
            //     memcpy(newItem.get() + col_meta->offset, setItem.rhs.raw->data, col_meta->len);
            // }
            // 2. 构造新记录
            // 【修正】只使用一个变量 new_record，并确保修改作用于它
            RmRecord new_record(old_record_ptr->size);
            // 首先，让新记录等于旧记录
            memcpy(new_record.data, old_record_ptr->data, old_record_ptr->size);
            // 然后，在新记录上应用 SET 子句
            for (SetClause &setItem : set_clauses_) {
                auto col_meta = tab_.get_col(setItem.lhs.col_name);
                memcpy(new_record.data + col_meta->offset, setItem.rhs.raw->data, col_meta->len);
            }

            // ======================修改======================
            // --- WAL 修改开始 ---     
            // 3. 先写日志
            UpdateLogRecord log_record(context_->txn_->get_transaction_id(), *old_record_ptr, new_record, it, tab_name_);
            log_record.prev_lsn_ = context_->txn_->get_prev_lsn();
            lsn_t current_lsn = context_->log_mgr_->add_log_to_buffer(&log_record);
            context_->txn_->set_prev_lsn(current_lsn);

            // 4. 再修改数据页
            fh_->update_record(it, new_record.data, context_);

        
            // 5. 更新数据页的 PageLSN
            PageId page_id = { .fd = fh_->GetFd(), .page_no = it.page_no };
            Page* page = sm_manager_->get_bpm()->fetch_page(page_id);
            if (page == nullptr) { throw InternalError("Fetch page failed right after update"); }
            page->set_page_lsn(current_lsn);
            std::cout << "[DEBUG] Page " << page_id.page_no << " LSN set to " << current_lsn << std::endl;
            sm_manager_->get_bpm()->unpin_page(page_id, true /* is_dirty */);
            // --- WAL 修改结束 ---
            // ===============================================

            // // 5. 最后更新索引 (逻辑保持不变)
            // for (auto &indexItem : tab_.indexes) {
            //     auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
            //     int length = indexItem.col_tot_len;
            //     char key[length];
            //     char *p = key;
            //     for (int i = 0; i < indexItem.col_num; i++) {
            //         const char *move = record->data + indexItem.cols[i].offset;
            //         memcpy(p, move, indexItem.cols[i].len);
            //         p += indexItem.cols[i].len;
            //     }

            //     indexHandler->delete_entry(key, context_->txn_);
            //     indexHandler->insert_entry(key, it, context_->txn_);
            // }
            // for (auto &indexItem : tab_.indexes) {
            //     auto &indexHandler = sm_manager_->ihs_.at(
            //         sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
            //     int length = indexItem.col_tot_len;
            //     char key[length];
            //     char *p = key;
            //     for (int i = 0; i < indexItem.col_num; i++) {
            //         const char *move = newItem.get() + indexItem.cols[i].offset;
            //         memcpy(p, move, indexItem.cols[i].len);
            //         p += indexItem.cols[i].len;
            //     }

            //     std::vector<Rid> exists;
            //     if (indexHandler->get_value(key, &exists, context_->txn_)) {
            //         bool conflict = false;
            //         for (auto &rid : exists) {
            //             if (!(rid == it)) {
            //                 conflict = true;
            //                 break;
            //             }
            //         }
            //         if (conflict) {
            //             throw RMDBError("index is exist");
            //         }
            //     }
            // }
            // fh_->update_record(it, newItem.get(), context_);

            // // --- 废弃旧的事务机制 ---
            // // 事务
            // // context_->txn_->append_write_record(new WriteRecord(WType::UPDATE_TUPLE, tab_name_, it, updateRecord));
            // for (auto &indexItem : tab_.indexes) {
            //     auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
            //     int length = indexItem.col_tot_len;
            //     char key[length];
            //     char *p = key;
            //     for (int i = 0; i < indexItem.col_num; i++) {
            //         const char *move = newItem.get() + indexItem.cols[i].offset;
            //         memcpy(p, move, indexItem.cols[i].len);
            //         p += indexItem.cols[i].len;
            //     }
            //     // indexHandler->insert_entry(key, it, context_->txn_);
            //     indexHandler->insert_entry(key, it, context_->txn_, current_lsn);
            // }
            // 6. 最后，更新所有相关索引
            for (auto &indexItem : tab_.indexes) {
                auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
                int length = indexItem.col_tot_len;
                
                // 为当前索引构造旧key和新key
                std::vector<char> old_key(length);
                std::vector<char> new_key(length);
                int current_offset = 0;

                for (const auto& col : indexItem.cols) {
                    memcpy(old_key.data() + current_offset, old_record_ptr->data + col.offset, col.len);
                    memcpy(new_key.data() + current_offset, new_record.data + col.offset, col.len);
                    current_offset += col.len;
                }

                // 仅当key值实际发生变化时，才更新索引
                if (memcmp(old_key.data(), new_key.data(), length) != 0) {
                    // 调用新的 delete_entry 和 insert_entry，并传入 current_lsn
                    indexHandler->delete_entry(old_key.data(), context_->txn_, current_lsn);
                    indexHandler->insert_entry(new_key.data(), it, context_->txn_, current_lsn);
                }
            }
        }
        return nullptr;
    }

    Rid &rid() override {
        return _abstract_rid;
    }
};