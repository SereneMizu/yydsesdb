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

// 这个结构将存储实际用于排序的 ColMeta 和方向
struct SortKey {
    ColMeta col;        // 实际的列元数据 (type, len, offset)
    // ast::OrderByDir direction; // 排序方向 (ASC, DESC)
    bool is_desc_;
};

class SortExecutor : public AbstractExecutor {
   private:
    std::unique_ptr<AbstractExecutor> prev_;
    size_t tuple_num;
    // ColMeta cols_;                              // 框架中只支持一个键排序，需要自行修改数据结构支持多个键排序
    bool is_desc_;
    std::vector<SortKey> sort_keys;
    std::vector<size_t> used_tuple;
    std::unique_ptr<RmRecord> current_tuple;
    std::vector<std::unique_ptr<RmRecord>> tuples_;
    size_t position;


    struct RecordComparator {
        // ColMeta comp_col_meta;
        // bool is_desc;
        const std::vector<SortKey>& comparator_sort_keys; // <-- 关键修改：存储对 SortKey 向量的引用


        // RecordComparator(ColMeta col_m, bool desc) : 
        //     comp_col_meta(std::move(col_m)),
        //     is_desc(desc) {}
        RecordComparator(const std::vector<SortKey>& keys) : 
            comparator_sort_keys(keys) {}

        bool operator()(const std::unique_ptr<RmRecord>& record_a, 
                        const std::unique_ptr<RmRecord>& record_b) const {
            for (const auto& current_sort_key : comparator_sort_keys) {
                const ColMeta& current_col_meta = current_sort_key.col;
                // const char* data_ptr_a = reinterpret_cast<const char*>(record_a->data + comp_col_meta.offset);
                // const char* data_ptr_b = reinterpret_cast<const char*>(record_b->data + comp_col_meta.offset);
                
                // int compare_result = 0; // -1 (a<b), 0 (a==b), 1 (a>b)

                // if (comp_col_meta.type == TYPE_INT) {
                //     int val_a = *reinterpret_cast<const int*>(data_ptr_a);
                //     int val_b = *reinterpret_cast<const int*>(data_ptr_b);
                //     // return is_desc ? (val_a > val_b) : (val_a < val_b);
                //     if (val_a < val_b) compare_result = -1;
                //     else if (val_a > val_b) compare_result = 1;
                //     else compare_result = 0;
                // }
                // if (comp_col_meta.type == TYPE_FLOAT) {
                //     float val_a = *reinterpret_cast<const float*>(data_ptr_a);
                //     float val_b = *reinterpret_cast<const float*>(data_ptr_b);
                //     // return is_desc ? (val_a > val_b) : (val_a < val_b);
                //     if (val_a < val_b) compare_result = -1;
                //     else if (val_a > val_b) compare_result = 1;
                //     else compare_result = 0;
                // }
                // if (comp_col_meta.type == TYPE_STRING) {
                //     std::string str_val_a(data_ptr_a, comp_col_meta.len);
                //     std::string str_val_b(data_ptr_b, comp_col_meta.len);
                //     // return is_desc ? (str_val_a > str_val_b) : (str_val_a < str_val_b);
                //     if (str_val_a < str_val_b) compare_result = -1;
                //     else if (str_val_a > str_val_b) compare_result = 1;
                //     else compare_result = 0;
                // }
                const char* data_ptr_a = reinterpret_cast<const char*>(record_a->data + current_col_meta.offset);
                const char* data_ptr_b = reinterpret_cast<const char*>(record_b->data + current_col_meta.offset);
                
                int compare_result = 0; // -1 (a<b), 0 (a==b), 1 (a>b)

                if (current_col_meta.type == TYPE_INT) {
                    int val_a = *reinterpret_cast<const int*>(data_ptr_a);
                    int val_b = *reinterpret_cast<const int*>(data_ptr_b);
                    // return is_desc ? (val_a > val_b) : (val_a < val_b);
                    if (val_a < val_b) compare_result = -1;
                    else if (val_a > val_b) compare_result = 1;
                    else compare_result = 0;
                }
                else if (current_col_meta.type == TYPE_FLOAT) {
                    float val_a = *reinterpret_cast<const float*>(data_ptr_a);
                    float val_b = *reinterpret_cast<const float*>(data_ptr_b);
                    // return is_desc ? (val_a > val_b) : (val_a < val_b);
                    if (val_a < val_b) compare_result = -1;
                    else if (val_a > val_b) compare_result = 1;
                    else compare_result = 0;
                }
                else if (current_col_meta.type == TYPE_STRING) {
                    std::string str_val_a(data_ptr_a, current_col_meta.len);
                    std::string str_val_b(data_ptr_b, current_col_meta.len);
                    // return is_desc ? (str_val_a > str_val_b) : (str_val_a < str_val_b);
                    if (str_val_a < str_val_b) compare_result = -1;
                    else if (str_val_a > str_val_b) compare_result = 1;
                    else compare_result = 0;
                }
                else {
                    throw std::runtime_error("Unsupported column type found in SortExecutor::RecordComparator.");
                }
                // 如果当前排序键的值不相等，则根据方向返回结果
                if (compare_result != 0) {
                    return current_sort_key.is_desc_ ? (compare_result > 0) : (compare_result < 0);
                }
                // 如果相等，则继续比较下一个排序键
            }
            // 如果所有排序键都相等，则认为两条记录相等
            return false; // 返回 false 表示不改变相对顺序 (a不小于b)
        }
    };

   public:
    // SortExecutor(
    //     std::unique_ptr<AbstractExecutor> prev,
    //     TabCol sel_cols, bool is_desc) {
    //     prev_ = std::move(prev);
    //     cols_ = prev_->get_col_offset(sel_cols);
    //     is_desc_ = is_desc;
    //     tuple_num = 0;
    //     used_tuple.clear();
    //     tuples_.clear();
    //     position = 0;
    // }
    SortExecutor(
        std::unique_ptr<AbstractExecutor> prev,
        std::shared_ptr<ast::OrderBy> order_by
    ){
        prev_ = std::move(prev);
        // tuple_num = 0;
        // used_tuple.clear();
        tuples_.clear();
        position = 0;
        if (order_by) {
            for (const auto& order_item : order_by->items) { // <-- OrderBy 内部是 OrderByItem 的 vector
                SortKey s_key;

                // s_key.is_desc_ = (order_item->direction == ast::OrderByDir::OrderBy_DESC); // <-- 转换逻辑
                s_key.is_desc_ = (order_item->direction == ast::OrderByDir::OrderBy_DESC); // <-- 转换逻辑

                TabCol sort_tab_col = {
                    .tab_name = order_item->col->tab_name,
                    .col_name = order_item->col->col_name
                };
                s_key.col = prev_->get_col_offset(sort_tab_col);

                // --- 调试输出 ---
                std::cout << "[DEBUG_SORT_CTOR] SortKey for " << sort_tab_col.tab_name << "." << sort_tab_col.col_name
                        << ": Type=" << s_key.col.type // 打印 ColType 的枚举值
                        << ", Len=" << s_key.col.len
                        << ", Offset=" << s_key.col.offset
                        << ", Desc=" << s_key.is_desc_<< std::endl;
                // --- 结束调试输出 ---

                sort_keys.push_back(s_key);
            }
        }
    }

    void beginTuple() override { 
        // used_tuple.clear();
        tuples_.clear();
        prev_->beginTuple();
        while (!prev_->is_end()) {
            auto cur_tuple = prev_->Next();
            if (cur_tuple) {
                tuples_.emplace_back(std::move(cur_tuple));
            }
            prev_->nextTuple();
        }

        if (sort_keys.empty()) {
            return;
        }

        // RecordComparator comparator_instance(cols_, is_desc_);

        // 创建 RecordComparator 实例，传入 sort_keys_ 的引用
        RecordComparator comparator_instance(sort_keys); // <-- 关键修改
        
        std::sort(tuples_.begin(), tuples_.end(), comparator_instance); 
        position = 0;
    }

    void nextTuple() override {
        // position++;
    }

    std::unique_ptr<RmRecord> Next() override {
        if (is_end()) { // 增加检查，避免越界访问
            return nullptr;
        }
        // 从 vector 中移动当前记录，并递增 position
        // 这样下次调用 Next() 时就会是下一条
        return std::move(tuples_[position++]); // <-- 关键修改：移动并自增 position
    
        // std::shared_ptr<RmRecord> record = tuples_[position]; // 返回 shared_ptr 的副本
        // // Next() 不推进 position，position 由 nextTuple() 推进
        // return record;
    }

    const std::vector<ColMeta>& cols()  const override {
        return prev_->cols();
    }

    bool is_end() const override {
        return position >= static_cast<int>(tuples_.size());
    }

    Rid &rid() override { return _abstract_rid; }
};