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

class NestedLoopJoinExecutor : public AbstractExecutor
{
private:
    std::unique_ptr<AbstractExecutor> left_;  // 左儿子节点（需要join的表）
    std::unique_ptr<AbstractExecutor> right_; // 右儿子节点（需要join的表）
    size_t len_;                              // join后获得的每条记录的长度
    std::vector<ColMeta> cols_;               // join后获得的记录的字段

    std::vector<Condition> fed_conds_; // join条件
    bool isend;

    // 【新增】用于在多次调用 Next() 之间保存左表当前元组的状态
    std::unique_ptr<RmRecord> current_left_tuple_{nullptr};
public:
    // NestedLoopJoinExecutor(std::unique_ptr<AbstractExecutor> left, std::unique_ptr<AbstractExecutor> right,
    //                        std::vector<Condition> conds)
    // {
    //     left_ = std::move(left);
    //     right_ = std::move(right);
    //     len_ = left_->tupleLen() + right_->tupleLen();
    //     cols_ = left_->cols();
    //     auto right_cols = right_->cols();
    //     for (auto &col : right_cols)
    //     {
    //         col.offset += left_->tupleLen();
    //     }

    //     cols_.insert(cols_.end(), right_cols.begin(), right_cols.end());
    //     isend = false;
    //     fed_conds_ = std::move(conds);
    // }

    // void beginTuple() override
    // {
    //     left_->beginTuple();
    //     right_->beginTuple();
    //     isend = false;
    // }

    // std::unique_ptr<RmRecord> Next() override
    // {
    //     auto leftRecord = left_->Next();
    //     auto rightRecord = right_->Next();
    //     auto curRecord = std::make_unique<RmRecord>(len_);
    //     memcpy(curRecord->data, leftRecord->data, leftRecord->size);
    //     memcpy(curRecord->data + leftRecord->size, rightRecord->data, rightRecord->size);
    //     return curRecord;
    // }

    // void nextTuple() override
    // {
    //     bool result = false;
    //     if (!right_->is_end())
    //     {
    //         right_->nextTuple();
    //     }
    //     for (; !left_->is_end(); left_->nextTuple())
    //     {
    //         auto leftRecord = left_->Next();

    //         for (; !right_->is_end() && !result; right_->nextTuple())
    //         {
    //             auto rightRecord = right_->Next();
    //             bool middle = true;
    //             if (!fed_conds_.empty())
    //             {
    //                 for (auto &it : fed_conds_)
    //                 {
    //                     if (!mainJudge(it, leftRecord.get(), rightRecord.get()))
    //                     {
    //                         middle = false;
    //                         break;
    //                     }
    //                 }
    //             }

    //             if (middle)
    //             {
    //                 result = true;
    //                 return;
    //             }
    //         }
    //         if (result)
    //         {
    //             break;
    //         }
    //         right_->beginTuple();
    //     }
    //     isend = true;
    //     return;
    // }

    NestedLoopJoinExecutor(std::unique_ptr<AbstractExecutor> left, std::unique_ptr<AbstractExecutor> right,
                           std::vector<Condition> conds)
    {
        left_ = std::move(left);
        right_ = std::move(right);
        
        // 构造函数逻辑保持不变，但要确保cols()能正常工作
        auto& left_cols = left_->cols();
        auto& right_cols = right_->cols();
        
        len_ = 0;
        for(const auto& col : left_cols) len_ += col.len;
        for(const auto& col : right_cols) len_ += col.len;

        cols_ = left_cols;
        int left_len = 0;
        for(const auto& col : left_cols) left_len += col.len;

        for (auto col : right_cols)
        {
            col.offset += left_len;
            cols_.push_back(col);
        }

        fed_conds_ = std::move(conds);
    }
    
    /**
     * @brief 【修改】初始化Join的执行。获取第一个左元组，并准备开始扫描右表。
     */
    void beginTuple() override
    {
        left_->beginTuple();
        right_->beginTuple();
        // 获取第一个左元组，为Next()的首次调用做准备
        current_left_tuple_ = left_->Next();
    }

    /**
     * @brief 【核心修改】重写Next()函数，实现正确的嵌套循环连接逻辑
     */
    std::unique_ptr<RmRecord> Next() override
    {
        std::unique_ptr<RmRecord> right_tuple;
        
        // 外层循环：由 current_left_tuple_ 状态驱动
        while (current_left_tuple_ != nullptr) {
            // 内层循环：遍历右表
            while ((right_tuple = right_->Next()) != nullptr) {
                // 组合左右元组
                auto combined_tuple = std::make_unique<RmRecord>(len_);
                int left_len = 0;
                for(const auto& col : left_->cols()) left_len += col.len;
                memcpy(combined_tuple->data, current_left_tuple_->data, left_len);
                memcpy(combined_tuple->data + left_len, right_tuple->data, len_ - left_len);

                // 使用您已有的 mainJudge 逻辑来判断是否满足条件
                bool all_conds_match = true;
                if (!fed_conds_.empty()) {
                    for (auto &cond : fed_conds_) {
                        if (!mainJudge(cond, current_left_tuple_.get(), right_tuple.get())) {
                            all_conds_match = false;
                            break;
                        }
                    }
                }
                
                if (all_conds_match) {
                    return combined_tuple; // 如果满足条件，则返回这个结果
                }
            }

            // 当前的左元组已经和右表的所有元组匹配完毕
            // 获取下一个左元组
            current_left_tuple_ = left_->Next();
            if (current_left_tuple_ != nullptr) {
                // 重置右表的扫描，以便为新的左元组从头开始匹配
                right_->beginTuple();
            }
        }
        
        // 左表已经遍历完，连接结束
        return nullptr;
    }

    bool mainJudge(Condition &cond, RmRecord *leftRecord, RmRecord *rightRecord)
    {
        auto leftCol = cond.lhs_col;
        auto leftColMeta = get_col(left_->cols(), leftCol);
        auto rightCol = cond.rhs_col;
        auto rightColMeta = get_col(right_->cols(), rightCol);
        int length = leftColMeta->len;
        char *leftValue = leftRecord->data + leftColMeta->offset;
        char *rightValue = rightRecord->data + rightColMeta->offset;
        ColType type = rightColMeta->type;
        int change = ix_compare(leftValue, rightValue, type, length);
        return judgeOperator(change, cond);
    }

    bool judgeOperator(int change, Condition cond)
    {
        bool result = false;
        switch (cond.op)
        {
        case OP_NE:
        {
            if (change != 0)
            {
                result = true;
            }
            break;
        }
        case OP_LT:
        {
            if (change == -1)
            {
                result = true;
            }
            break;
        }
        case OP_GT:
        {
            if (change == 1)
            {
                result = true;
            }
            break;
        }
        case OP_LE:
        {
            if (change != 1)
            {
                result = true;
            }
            break;
        }
        case OP_GE:
        {
            if (change != -1)
            {
                result = true;
            }
            break;
        }
        case OP_EQ:
        {
            if (change == 0)
            {
                result = true;
            }
            break;
        }
        }
        return result;
    }
    
    // bool is_end() const override
    // {
    //     return isend;
    // };

    void nextTuple() override { /* now driven by Next(), this can be empty */ };
    bool is_end() const override { return current_left_tuple_ == nullptr; };
    Rid &rid() override { return _abstract_rid; }
    size_t tupleLen() const { return len_; }
    const std::vector<ColMeta> &cols() const override { return cols_; };
};