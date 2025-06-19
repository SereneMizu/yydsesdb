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

class SortExecutor : public AbstractExecutor {
   private:
    std::unique_ptr<AbstractExecutor> prev_;
    ColMeta cols_;                              // 框架中只支持一个键排序，需要自行修改数据结构支持多个键排序
    size_t tuple_num;
    bool is_desc_;
    std::vector<size_t> used_tuple;
    std::unique_ptr<RmRecord> current_tuple;
    std::vector<std::unique_ptr<RmRecord>> tuples_;
    size_t position;


    struct RecordComparator {
        ColMeta comp_col_meta;
        bool is_desc;

        RecordComparator(ColMeta col_m, bool desc) : 
            comp_col_meta(std::move(col_m)),
            is_desc(desc) {}

        bool operator()(const std::unique_ptr<RmRecord>& record_a, 
                        const std::unique_ptr<RmRecord>& record_b) const {
            
            const char* data_ptr_a = reinterpret_cast<const char*>(record_a->data + comp_col_meta.offset);
            const char* data_ptr_b = reinterpret_cast<const char*>(record_b->data + comp_col_meta.offset);
            
            if (comp_col_meta.type == TYPE_INT) {
                int val_a = *reinterpret_cast<const int*>(data_ptr_a);
                int val_b = *reinterpret_cast<const int*>(data_ptr_b);
                return is_desc ? (val_a > val_b) : (val_a < val_b);
            }
            if (comp_col_meta.type == TYPE_FLOAT) {
                float val_a = *reinterpret_cast<const float*>(data_ptr_a);
                float val_b = *reinterpret_cast<const float*>(data_ptr_b);
                return is_desc ? (val_a > val_b) : (val_a < val_b);
            }
            if (comp_col_meta.type == TYPE_STRING) {
                std::string str_val_a(data_ptr_a, comp_col_meta.len);
                std::string str_val_b(data_ptr_b, comp_col_meta.len);
                return is_desc ? (str_val_a > str_val_b) : (str_val_a < str_val_b);
            }
            throw std::runtime_error("Unsupported column type found in SortExecutor::RecordComparator.");
        }
    };

   public:
    SortExecutor(std::unique_ptr<AbstractExecutor> prev, TabCol sel_cols, bool is_desc) {
        prev_ = std::move(prev);
        cols_ = prev_->get_col_offset(sel_cols);
        is_desc_ = is_desc;
        tuple_num = 0;
        used_tuple.clear();
        tuples_.clear();
        position = 0;
    }

    void beginTuple() override { 
        used_tuple.clear();
        tuples_.clear();
        prev_->beginTuple();
        while (!prev_->is_end()) {
            auto cur_tuple = prev_->Next();
            if (cur_tuple) {
                tuples_.emplace_back(std::move(cur_tuple));
            }
            prev_->nextTuple();
        }

        RecordComparator comparator_instance(cols_, is_desc_);
        std::sort(tuples_.begin(), tuples_.end(), comparator_instance); 
        position = 0;
    }

    void nextTuple() override {
        position++;
    }

    std::unique_ptr<RmRecord> Next() override {
        if (is_end()) { // 增加检查，避免越界访问
            return nullptr;
        }
        return std::move(tuples_[position]);
    }

    const std::vector<ColMeta>& cols()  const override {
        return prev_->cols();
    }

    bool is_end() const override {
        return position >= static_cast<int>(tuples_.size());
    }

    Rid &rid() override { return _abstract_rid; }
};