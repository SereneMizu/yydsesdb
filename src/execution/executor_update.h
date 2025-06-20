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

        prev_->beginTuple();
        
        while (!prev_->is_end()) {
            auto old_record = prev_->Next();
            Rid record_rid = prev_->rid();

            if (old_record) {
                std::unique_ptr<char[]> new_item_data_buffer(new char[old_record->size]);
                memcpy(new_item_data_buffer.get(), old_record->data, old_record->size);

                for(auto &set_item : set_clauses_){
                    auto column_meta_data = tab_.get_col(set_item.lhs.col_name);
                    memcpy(new_item_data_buffer.get() + column_meta_data->offset, set_item.rhs.raw->data, column_meta_data->len);
                }
                fh_->update_record(record_rid, new_item_data_buffer.get(), context_);
            }
            prev_->nextTuple();
        }
        return nullptr;
    }

    Rid &rid() override { return _abstract_rid; }

    void beginTuple() override {}
    void nextTuple() override {}
    const std::vector<ColMeta>& cols()  const override { return prev_->cols(); }
    bool is_end() const override { return true; }
};