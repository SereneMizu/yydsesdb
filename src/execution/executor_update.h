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
                    } else if (col_meta->type == TYPE_STRING) {
                        // 对于字符串类型的列更新，不支持算术运算，直接使用新值
                        value.type = TYPE_STRING;
                        if (setItem.rhs.str_val.length() > static_cast<size_t>(col_meta->len)) {
                            throw RMDBError("String value too long for column " + setItem.lhs.col_name);
                        }
                        value.set_str(setItem.rhs.str_val);
                    } else {
                        throw RMDBError("Unsupported column type for update operation");
                    }
                } else {
                    if (col_meta->type == TYPE_FLOAT) {
                        value.type = TYPE_FLOAT;
                        if(setItem.rhs.type == TYPE_INT){
                            value.set_float(setItem.rhs.int_val);    
                        }
                        else{
                            value.set_float(setItem.rhs.float_val);
                        }
                    } else if (col_meta->type == TYPE_INT) {
                        value.type = TYPE_INT;
                        value.set_int(setItem.rhs.int_val);
                    } else if (col_meta->type == TYPE_STRING) {
                        value.type = TYPE_STRING;
                        // 检查字符串长度，防止缓冲区溢出
                        if (setItem.rhs.str_val.length() > static_cast<size_t>(col_meta->len)) {
                            throw RMDBError("String value too long for column " + setItem.lhs.col_name);
                        }
                        value.set_str(setItem.rhs.str_val);
                    } else {
                        throw RMDBError("Unsupported column type for update operation");
                    }
                }
                value.init_raw(col_meta->len);
                memcpy(newItem.get() + col_meta->offset, value.raw->data, col_meta->len);
            }

            // 更新索引：先检查唯一性约束，然后删除旧索引，插入新索引
            for (auto &indexItem : tab_.indexes) {
                auto &indexHandler = sm_manager_->ihs_.at(
                    sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));

                // 构建新记录的索引键
                char *new_key = new char[indexItem.col_tot_len];
                size_t offset = 0;
                for (int i = 0; i < indexItem.col_num; i++) {
                    memcpy(new_key + offset, newItem.get() + indexItem.cols[i].offset, indexItem.cols[i].len);
                    offset += indexItem.cols[i].len;
                }

                // 构建旧记录的索引键
                char *old_key = new char[indexItem.col_tot_len];
                size_t old_offset = 0;
                for (int i = 0; i < indexItem.col_num; i++) {
                    memcpy(old_key + old_offset, record->data + indexItem.cols[i].offset, indexItem.cols[i].len);
                    old_offset += indexItem.cols[i].len;
                }

                // 如果新旧索引键相同，跳过索引更新操作
                if (memcmp(new_key, old_key, indexItem.col_tot_len) == 0) {
                    delete[] new_key;
                    delete[] old_key;
                    continue;
                }

                // 检查唯一性约束
                std::vector<Rid> exists;
                if (indexHandler->get_value(new_key, &exists, context_->txn_)) {
                    for (auto &rid : exists) {
                        if (!(rid == it)) {
                            delete[] new_key;
                            delete[] old_key;
                            throw RMDBError("index already exists");
                        }
                    }
                }


                // 删除旧索引项
                indexHandler->delete_entry(old_key, context_->txn_);
                context_->txn_->append_index_write_record(new IndexWriteRecord(WType::DELETE_TUPLE, tab_name_, it, old_key, indexItem.col_tot_len));
                // 插入新索引项
                indexHandler->insert_entry(new_key, it, context_->txn_);
                context_->txn_->append_index_write_record(new IndexWriteRecord(WType::INSERT_TUPLE, tab_name_, it, new_key, indexItem.col_tot_len));

                delete[] old_key;
                delete[] new_key;
            }
            fh_->update_record(it, newItem.get(), context_);
            // 事务
            RmRecord newRecord(record->size);
            memcpy(newRecord.data, newItem.get(), record->size);
            context_->txn_->append_write_record(new WriteRecord(WType::UPDATE_TUPLE, tab_name_, it, updateRecord));
        }
        return nullptr;
    }

    Rid &rid() override {
        return _abstract_rid;
    }
};