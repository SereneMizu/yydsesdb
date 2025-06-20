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
    // std::vector<Rid> rids_;
    std::string tab_name_;
    std::vector<SetClause> set_clauses_;
    SmManager *sm_manager_;
    std::unique_ptr<AbstractExecutor> prev_; // 上游执行器

   public:
    UpdateExecutor(
            std::unique_ptr<AbstractExecutor> prev_executor,
            SmManager *sm_manager, 
            const std::string &tab_name, 
            std::vector<SetClause> set_clauses,
            std::vector<Condition> conds, 
            // std::vector<Rid> rids, 
            Context *context
    ) {
        prev_ = std::move(prev_executor);
        sm_manager_ = sm_manager;
        tab_name_ = tab_name;
        // set_clauses_ = set_clauses;
        set_clauses_ = std::move(set_clauses);
        tab_ = sm_manager_->db_.get_table(tab_name);
        fh_ = sm_manager_->fhs_.at(tab_name).get();
        // conds_ = conds;
        conds_ = std::move(conds);
        // rids_ = rids;
        context_ = context;
    }
    std::unique_ptr<RmRecord> Next() override {
        // for(auto &it:rids_){
        //     auto record = fh_->get_record(it,context_);
        //     RmRecord updateRecord(record->size);
        //     memcpy(updateRecord.data, record->data, record->size);
        //     std::unique_ptr<char[]> newItem(new char[record->size]);
        //     memcpy(newItem.get(), record->data, record->size);
        //     for(auto &setItem:set_clauses_){
        //         auto colomnMetaData = tab_.get_col(setItem.lhs.col_name);
        //         memcpy(newItem.get() + colomnMetaData->offset,setItem.rhs.raw->data,colomnMetaData->len);
        //     }
        //     fh_->update_record(it, newItem.get(), context_);
        //     //可能还要加上表达式的情况
        // }
        // return nullptr;

        // 1. 启动上游执行器
        prev_->beginTuple();
        
        // 2. 遍历上游执行器返回的所有记录
        while (!prev_->is_end()) {
            auto old_record = prev_->Next(); // 获取旧记录
            Rid record_rid = prev_->rid();   // 获取记录的 Rid

            if (old_record) { // 确保记录非空
                // 复制旧记录的数据到一个新的缓冲区，准备修改
                std::unique_ptr<char[]> new_item_data_buffer(new char[old_record->size]);
                memcpy(new_item_data_buffer.get(), old_record->data, old_record->size);

                // 遍历 SET 子句，更新新缓冲区中的字段
                for(auto &set_item : set_clauses_){
                    auto column_meta_data = tab_.get_col(set_item.lhs.col_name);
                    // 执行更新：将新值拷贝到缓冲区中的正确偏移量
                    memcpy(new_item_data_buffer.get() + column_meta_data->offset, set_item.rhs.raw->data, column_meta_data->len);
                    // 考虑表达式情况：如果 set_item.rhs 也是一个 col，则需要从 old_record 中提取值计算
                }
                
                // 执行更新操作
                fh_->update_record(record_rid, new_item_data_buffer.get(), context_);

                // 留了索引相关位置：如果需要更新索引项，这里是位置
                // 通常是 ix_manager_->update_entry(old_record.get(), new_item_data_buffer.get(), record_rid, tab.indexes, context_);
            }
            prev_->nextTuple(); // 移动到上游下一条记录
        }
        return nullptr; // 操作完成后返回 nullptr
    }

    Rid &rid() override { return _abstract_rid; }

    void beginTuple() override { /* 类似 DeleteExecutor */ }
    void nextTuple() override { /* 类似 DeleteExecutor */ }
    const std::vector<ColMeta>& cols()  const override { return prev_->cols(); }
    bool is_end() const override { return true; } // Update Executor 在其 Next() 完成后即结束
};