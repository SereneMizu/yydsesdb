#pragma once

#include "execution/executor_abstract.h"
#include "common/common.h"
#include <memory>
#include <unordered_map>
#include <vector>
#include <iostream>

class HashJoinExecutor : public AbstractExecutor {
private:
    std::unique_ptr<AbstractExecutor> left_child_;
    std::unique_ptr<AbstractExecutor> right_child_;
    const std::vector<Condition>& join_conds_;
    std::vector<ColMeta> out_cols_;
    std::vector<ColMeta> left_cols_;
    std::vector<ColMeta> right_cols_;
    std::unordered_map<Value, std::vector<RmRecord>> hash_table_;
    std::unique_ptr<RmRecord> current_left_tuple_{nullptr};
    std::vector<RmRecord>::const_iterator right_matches_iterator_;
    std::vector<RmRecord>::const_iterator right_matches_end_;
    bool probe_finished_ = true;
    
public:
    /**
     * @brief 构造一个新的 HashJoinExecutor 实例
     * @param left_child 左子节点（探测端 Probe side）
     * @param right_child 右子节点（构建端 Build side）
     * @param join_conds 连接条件（假设第一个为等值连接条件）
     */
    HashJoinExecutor(std::unique_ptr<AbstractExecutor> left_child,
                     std::unique_ptr<AbstractExecutor> right_child,
                     const std::vector<Condition>& join_conds, Context* context)
        : left_child_(std::move(left_child)), right_child_(std::move(right_child)), join_conds_(join_conds) {
        context_ = context;
        if (join_conds_.empty() || join_conds_[0].is_rhs_val) {
            throw RMDBError("HashJoinExecutor requires an equi-join condition between two tables.");
        }

        // 构建输出的schema
        left_cols_ = left_child_->cols();
        right_cols_ = right_child_->cols();

        // 正确地构建输出 schema 并更新右侧列的偏移量
        out_cols_ = left_cols_;
        int left_size = 0;
        for(const auto& col : left_cols_) left_size += col.len;
        for(auto col : right_cols_) { // 注意这里是值拷贝
            col.offset += left_size;
            out_cols_.push_back(col);
        }
    }

    /** 初始化哈希连接，构建哈希表 */
    void beginTuple() override {
        // === 构建阶段 (Build Phase) ===
        hash_table_.clear();
        right_child_->beginTuple();
        auto right_tuple = right_child_->Next();
        while (right_tuple != nullptr) {
            Value key = extract_join_key(right_tuple.get(), join_conds_[0].rhs_col, right_cols_);
            hash_table_[key].push_back(*right_tuple);
            right_tuple = right_child_->Next();
        }
        // 准备探测
        left_child_->beginTuple();
        current_left_tuple_ = nullptr;
        probe_finished_ = false;
    }

    /**
     * @brief 从连接结果中获取下一个元组
     * @return std::unique_ptr<RmRecord> 指向结果元组的指针，若无更多结果则为 nullptr
     */
    std::unique_ptr<RmRecord> Next() override {
        // === 探测阶段 (Probe Phase) ===
        if (probe_finished_) {
            return nullptr;
        }
        // if(!current_left_tuple_) {
        //      printf("[HJ DBG] Probe Phase Started (Probing with left child)\n");
        // }
        
        if (current_left_tuple_ != nullptr && right_matches_iterator_ != right_matches_end_) {
            auto result = combine_tuples(current_left_tuple_.get(), &(*right_matches_iterator_));
            ++right_matches_iterator_;
            return result;
        }

        while ((current_left_tuple_ = left_child_->Next()) != nullptr) {
            Value key = extract_join_key(current_left_tuple_.get(), join_conds_[0].lhs_col, left_cols_);
            auto it = hash_table_.find(key);
            
            if (it != hash_table_.end()) { 
                printf("    -> Match FOUND in hash table!\n");
                right_matches_iterator_ = it->second.begin();
                right_matches_end_ = it->second.end();
                
                if (right_matches_iterator_ != right_matches_end_) {
                    auto result = combine_tuples(current_left_tuple_.get(), &(*right_matches_iterator_));
                    ++right_matches_iterator_; // 移动迭代器，为下一次调用做准备
                    return result;
                }
            } else {
                 printf("    -> Match NOT found.\n");
            }
        }

        probe_finished_ = true;
        return nullptr;
    }

    bool is_end() const override {
        return probe_finished_;
    }

    /** @return 连接操作的输出schema */
    const std::vector<ColMeta>& cols() const override { return out_cols_; };

    /** Hash Join Executor 没有一个单一的 "当前rid"，返回基类的即可 */
    Rid& rid() override { return _abstract_rid; }

private:
    /**
     * @brief 从元组和列定义中提取连接键
     * @param tuple 元组
     * @param col 连接键所在的列
     * @param schema 对应元组的schema
     * @return Value 类型的连接键
     */
    Value extract_join_key(const RmRecord* tuple, const TabCol& col, const std::vector<ColMeta>& schema) {
        // 遍历schema找到对应列的元数据
        for (const auto& meta : schema) {
            if (meta.tab_name == col.tab_name && meta.name == col.col_name) {
                // 使用 Value 的构造函数从原始数据中创建 Value 对象
                return Value(meta.type, tuple->data + meta.offset, meta.len);
            }
        }
        throw ColumnNotFoundError("Join key column '" + col.tab_name + "." + col.col_name + "' not found in schema.");
    }
    
    /**
     * @brief 将左右两个匹配的元组合并成一个
     * @param left_tuple 左元组
     * @param right_tuple 右元组
     * @return std::unique_ptr<RmRecord> 合并后的元组
     */
    std::unique_ptr<RmRecord> combine_tuples(const RmRecord* left_tuple, const RmRecord* right_tuple) {
        int total_size = left_tuple->size + right_tuple->size;
        auto new_tuple = std::make_unique<RmRecord>(total_size);
        
        // 复制左元组的数据
        memcpy(new_tuple->data, left_tuple->data, left_tuple->size);
        // 复制右元组的数据
        memcpy(new_tuple->data + left_tuple->size, right_tuple->data, right_tuple->size);
        
        return new_tuple;
    }
};