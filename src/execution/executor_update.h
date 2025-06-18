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
    void traverse_index_leaf_pages(const IndexMeta &index_meta) {
        // 获取索引的名称和相关处理器
        auto ix_manager = sm_manager_->get_ix_manager();
        std::string index_name = ix_manager->get_index_name(tab_name_, index_meta.cols);
        auto &index_handle = sm_manager_->ihs_.at(index_name);

        // 获取根节点并查找第一个叶子节点
        IxNodeHandle *node = index_handle->fetch_node(index_handle->file_hdr_->root_page_);
        while (!node->is_leaf_page()) {
            // 查找左侧最小的叶子节点
            node = index_handle->fetch_node(node->value_at(0));  // 获取子节点
        }

        std::cout << "Leaf nodes for index: " << index_name << std::endl;

        // 遍历叶子节点，直到没有下一个叶子节点
        while (node != nullptr) {
            std::cout << "Leaf page id: " << node->get_page_no() << ", keys: ";
            // 输出当前叶子节点的所有键
            for (int i = 0; i < node->get_size(); i++) {
                const char *key = node->get_key(i);
                // 假设key为int类型，打印前4个字节（根据实际数据类型调整）
                int val = *(int *)key;
                std::cout << val << " ";
            }
            std::cout << std::endl;

            // 如果有下一个叶子节点，更新node
            if (node->get_next_leaf() != INVALID_PAGE_ID) {
                node = index_handle->fetch_node(node->get_next_leaf());
            } else {
                break;  // 如果没有下一个叶子节点，退出循环
            }
        }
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
                memcpy(newItem.get() + col_meta->offset, setItem.rhs.raw->data, col_meta->len);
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
                        throw RMDBError("Unique index violation on update.");
                    }
                }
            }
            fh_->update_record(it, newItem.get(), context_);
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
                indexHandler->delete_entry(key, context_->txn_);
                indexHandler->insert_entry(key, it, context_->txn_);
            }
        }
        return nullptr;
    }

    Rid &rid() override {
        return _abstract_rid;
    }
};