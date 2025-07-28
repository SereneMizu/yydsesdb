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
        // Make record buffer
        RmRecord rec(fh_->get_file_hdr().record_size);
        for (size_t i = 0; i < values_.size(); i++) {
            auto &col = tab_.cols[i];
            auto &val = values_[i];
            if(col.type == TYPE_FLOAT && val.type == TYPE_INT){
                val.type = TYPE_FLOAT;
                val.set_float(val.int_val);
            }
            else if (col.type != val.type) {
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
            if (indexHandler->get_value(key, &r, context_->txn_)) {
                throw RMDBError("index is exist");
            }
        }
        // Insert into record file
        rid_ = fh_->insert_record(rec.data, context_);
        
        // ======================修改======================
        // --- WAL 修改开始 ---
        // 1. 创建Insert日志记录
        InsertLogRecord log_record(context_->txn_->get_transaction_id(), rec, rid_, tab_name_);
        log_record.prev_lsn_ = context_->txn_->get_prev_lsn();

        // 2. 将日志写入日志管理器
        lsn_t current_lsn = context_->log_mgr_->add_log_to_buffer(&log_record);

        // 3. 更新事务的LSN链
        context_->txn_->set_prev_lsn(current_lsn);

        // 4. 正确构造PageId
        PageId page_id = { .fd = fh_->GetFd(), .page_no = rid_.page_no };
        
        // 5. 使用完整的PageId来获取页面并更新其LSN
        Page* page = sm_manager_->get_bpm()->fetch_page(page_id);
        page->set_page_lsn(current_lsn);
        std::cout << "[DEBUG] Page " << page_id.page_no << " LSN set to " << current_lsn << std::endl;
        sm_manager_->get_bpm()->unpin_page(page_id, true /* is_dirty */);
        // --- 废弃旧的事务机制 ---
        // context_->txn_->append_write_record(new WriteRecord(WType::INSERT_TUPLE, tab_name_, rid_));
        // --- WAL 修改结束 ---
        // ===============================================

        // 事务
        // context_->txn_->append_write_record(new WriteRecord(WType::INSERT_TUPLE, tab_name_, rid_));
        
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
        }
        return nullptr;
    }
    Rid &rid() override {
        return rid_;
    }
};