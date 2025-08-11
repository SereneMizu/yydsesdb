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
    
    // 标记当前是否有有效的连接位置
    bool has_valid_join_;

public:
    NestedLoopJoinExecutor(std::unique_ptr<AbstractExecutor> left, std::unique_ptr<AbstractExecutor> right,
                           std::vector<Condition> conds)
    {
        left_ = std::move(left);
        right_ = std::move(right);
        len_ = left_->tupleLen() + right_->tupleLen();
        cols_ = left_->cols();
        auto right_cols = right_->cols();
        for (auto &col : right_cols)
        {
            col.offset += left_->tupleLen();
        }

        cols_.insert(cols_.end(), right_cols.begin(), right_cols.end());
        isend = false;
        fed_conds_ = std::move(conds);
    }

    void beginTuple() override
    {
        left_->beginTuple();
        right_->beginTuple();
        isend = false;
        has_valid_join_ = false;
        
        // 初始化后需要定位到第一个有效的连接位置
        if (!left_->is_end() && !right_->is_end())
        {
            // 检查当前位置是否就是有效的连接
            auto leftRecord = left_->Next();
            auto rightRecord = right_->Next();
            
            if (leftRecord != nullptr && rightRecord != nullptr)
            {
                bool match = true;
                if (!fed_conds_.empty())
                {
                    for (auto &cond : fed_conds_)
                    {
                        if (!mainJudge(cond, leftRecord.get(), rightRecord.get()))
                        {
                            match = false;
                            break;
                        }
                    }
                }
                
                if (match)
                {
                    has_valid_join_ = true;
                    return;
                }
            }
            
            // 如果当前位置不匹配，调用nextTuple()找到第一个匹配位置
            nextTuple();
        }
        else
        {
            isend = true;
        }
    }

    void nextTuple() override
    {
        has_valid_join_ = false;
        
        // 从当前位置开始查找下一个匹配的连接
        while (!left_->is_end())
        {
            // 如果右表还没结束，先尝试右表的下一个记录
            if (!right_->is_end())
            {
                right_->nextTuple();
            }
            
            // 在当前左表记录下遍历右表
            while (!right_->is_end())
            {
                auto leftRecord = left_->Next();
                auto rightRecord = right_->Next();
                
                if (leftRecord != nullptr && rightRecord != nullptr)
                {
                    bool match = true;
                    if (!fed_conds_.empty())
                    {
                        for (auto &cond : fed_conds_)
                        {
                            if (!mainJudge(cond, leftRecord.get(), rightRecord.get()))
                            {
                                match = false;
                                break;
                            }
                        }
                    }
                    
                    if (match)
                    {
                        has_valid_join_ = true;
                        return;
                    }
                }
                
                right_->nextTuple();
            }
            
            // 右表遍历完毕，移动到下一个左表记录
            left_->nextTuple();
            right_->beginTuple();
        }
        
        // 所有记录都遍历完毕
        isend = true;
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
    std::unique_ptr<RmRecord> Next() override
    {
        // 检查是否已经到达末尾或没有有效的连接位置
        if (isend || !has_valid_join_) {
            return nullptr;
        }
        
        // 获取当前位置的左右记录
        auto leftRecord = left_->Next();
        auto rightRecord = right_->Next();
        
        // 检查记录是否为空
        if (leftRecord == nullptr || rightRecord == nullptr) {
            return nullptr;
        }
        
        // 构造连接结果
        auto ret = std::make_unique<RmRecord>(len_);
        memcpy(ret->data, leftRecord->data, left_->tupleLen());
        memcpy(ret->data + left_->tupleLen(), rightRecord->data, right_->tupleLen());
        return ret;
    }

    Rid &rid() override { return _abstract_rid; }
    bool is_end() const override
    {
        return isend;
    };
    const std::vector<ColMeta> &cols() const
    {
        return cols_;
    };
};