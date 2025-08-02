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

    // std::unique_ptr<RmRecord> Next() override {
    //     // Make record buffer
    //     RmRecord rec(fh_->get_file_hdr().record_size);
    //     for (size_t i = 0; i < values_.size(); i++) {
    //         auto &col = tab_.cols[i];
    //         auto &val = values_[i];
    //         if(col.type == TYPE_FLOAT && val.type == TYPE_INT){
    //             val.type = TYPE_FLOAT;
    //             val.set_float(val.int_val);
    //         }
    //         else if (col.type != val.type) {
    //             throw IncompatibleTypeError(coltype2str(col.type), coltype2str(val.type));
    //         }
    //         val.init_raw(col.len);
    //         memcpy(rec.data + col.offset, val.raw->data, col.len);
    //     }
    //     for (auto &indexItem : tab_.indexes) {
    //         auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
    //         int length = indexItem.col_tot_len;
    //         char key[length];
    //         std::vector<Rid> r;
    //         char *p = key;
    //         for (int i = 0; i < indexItem.col_num; i++) {
    //             const char *move = rec.data + indexItem.cols[i].offset;
    //             memcpy(p, move, indexItem.cols[i].len);
    //             p += indexItem.cols[i].len;
    //         }
    //         if (indexHandler->get_value(key, &r, context_->txn_)) {
    //             throw RMDBError("index is exist");
    //         }
    //     }
    //     // Insert into record file
    //     rid_ = fh_->insert_record(rec.data, context_);
    //     // 事务
    //     context_->txn_->append_write_record(new WriteRecord(WType::INSERT_TUPLE, tab_name_, rid_,rec));
    //     // Insert into index
    //     for (size_t i = 0; i < tab_.indexes.size(); ++i) {
    //         auto &index = tab_.indexes[i];
    //         auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, index.cols)).get();
    //         char *key = new char[index.col_tot_len];
    //         size_t offset = 0;
    //         for (size_t i = 0; i < index.col_num; ++i) {
    //             memcpy(key + offset, rec.data + index.cols[i].offset, index.cols[i].len);
    //             offset += index.cols[i].len;
    //         }
    //         ih->insert_entry(key, rid_, context_->txn_);
    //     }
    //     InsertLogRecord* insertLog = new InsertLogRecord(context_->txn_->get_transaction_id(),rec,rid_,tab_name_);
    //     insertLog->prev_lsn_ = context_->txn_->get_prev_lsn();
    //     context_->txn_->set_prev_lsn(context_->log_mgr_->add_log_to_buffer(insertLog));
    //     return nullptr;
    // }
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
        // 【修改】调整操作顺序和日志记录逻辑
        // 1. 先插入数据记录
        rid_ = fh_->insert_record(rec.data, context_);
        
        // 2. 立即为数据记录的插入操作写日志
        InsertLogRecord* insertLog = new InsertLogRecord(context_->txn_->get_transaction_id(), rec, rid_, tab_name_);
        insertLog->prev_lsn_ = context_->txn_->get_prev_lsn();
        context_->txn_->set_prev_lsn(context_->log_mgr_->add_log_to_buffer(insertLog));
        delete insertLog; // 及时释放内存

        // 【删除】原来对事务的 write_record 追加，因为恢复不依赖它
        // context_->txn_->append_write_record(...);

        // 3. 然后更新所有索引，现在由索引自己负责写日志
        for (auto &index : tab_.indexes) {
            auto index_name = sm_manager_->get_ix_manager()->get_index_name(tab_name_, index.cols);
            auto ih = sm_manager_->ihs_.at(index_name).get();
            char *key = new char[index.col_tot_len];
            // ... (构造 key 的代码保持不变) ...
            size_t offset = 0;
            for (size_t i = 0; i < index.col_num; ++i) {
                memcpy(key + offset, rec.data + index.cols[i].offset, index.cols[i].len);
                offset += index.cols[i].len;
            }

            // 调用新的接口，它会自己写日志
            ih->insert_entry(key, rid_, context_->txn_, tab_name_, index_name);
            delete[] key;
        }

        // 【删除】最后统一的日志记录，因为它已经被分解到上面各个步骤中了
        // InsertLogRecord* insertLog = new InsertLogRecord(...);
        return nullptr;
    }
    Rid &rid() override {
        return rid_;
    }
};