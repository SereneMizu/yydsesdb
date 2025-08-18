// /* Copyright (c) 2023 Renmin University of China
// RMDB is licensed under Mulan PSL v2.
// You can use this software according to the terms and conditions of the Mulan PSL v2.
// You may obtain a copy of Mulan PSL v2 at:
//         http://license.coscl.org.cn/MulanPSL2
// THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
// EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
// MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
// See the Mulan PSL v2 for more details. */

// #pragma once
// #include "execution_defs.h"
// #include "execution_manager.h"
// #include "executor_abstract.h"
// #include "index/ix.h"
// #include "system/sm.h"

// class SemiJoinExecutor : public AbstractExecutor {
//    private:
//     std::unique_ptr<AbstractExecutor> left_;   // 左儿子节点（需要join的表）
//     std::unique_ptr<AbstractExecutor> right_;  // 右儿子节点（需要join的表）
//     size_t len_;                               // join后获得的每条记录的长度
//     std::vector<ColMeta> cols_;                // join后获得的记录的字段

//     std::vector<Condition> fed_conds_;  // join条件
//     bool isend;

//    public:
//     SemiJoinExecutor(std::unique_ptr<AbstractExecutor> left, std::unique_ptr<AbstractExecutor> right,
//                      std::vector<Condition> conds) {
//         left_ = std::move(left);
//         right_ = std::move(right);
//         len_ = left_->tupleLen() + right_->tupleLen();
//         // len_ = left_->tupleLen();

//         cols_ = left_->cols();
//         auto right_cols = right_->cols();
//         for (auto &col : right_cols) {
//             col.offset += left_->tupleLen();
//         }

//         cols_.insert(cols_.end(), right_cols.begin(), right_cols.end());
//         isend = false;
//         fed_conds_ = std::move(conds);
//     }

//     void beginTuple() override {
//         left_->beginTuple();
//         right_->beginTuple();
//         isend = left_->is_end();  // 左表空则直接结束
//         if (isend) {
//             return;
//         }
//         // 找第一项
//         auto leftRecord = left_->Next();
//         if (!right_->is_end()) {
//             auto rightRecord = right_->Next();
//             bool matched = true;

//             if (!fed_conds_.empty()) {
//                 for (auto &cond : fed_conds_) {
//                     if (!mainJudge(cond, leftRecord.get(), rightRecord.get())) {
//                         matched = false;
//                         break;
//                     }
//                 }
//             }
//             if (matched) {
//                 return;
//             }
//         }
//         nextTuple();
//     }

//     void nextTuple() override {
//         if (isend) {
//             return;
//         }
//         if (!left_->is_end()) {
//             left_->nextTuple();
//         }

//         while (!left_->is_end()) {
//             auto leftRecord = left_->Next();
//             // std::cout << "检查左表记录：";
//             // std::cout.write(leftRecord->data, leftRecord->size);
//             // std::cout << std::endl;
//             // 右表全扫一遍
//             right_->beginTuple();
//             while (!right_->is_end()) {
//                 auto rightRecord = right_->Next();

//                 // std::cout << "检查右表记录：";
//                 // std::cout.write(rightRecord->data, rightRecord->size);
//                 // std::cout << std::endl;
//                 bool matched = true;

//                 // 评估所有连接条件
//                 if (!fed_conds_.empty()) {
//                     for (auto &cond : fed_conds_) {
//                         if (!mainJudge(cond, leftRecord.get(), rightRecord.get())) {
//                             matched = false;
//                             break;
//                         }
//                     }
//                 }

//                 if (matched) {
//                     // std::cout << "找到了" << std::endl;
//                     return;  // 找到后选用左表下一个并返回
//                 }
//                 // std::cout << "没找到" << std::endl;
//                 right_->nextTuple();
//             }

//             left_->nextTuple();
//             isend = left_->is_end();
//         }
//         // std::cout << "找不到，结束" << std::endl;
//         isend = true;
//         return;
//     }

//     bool mainJudge(Condition &cond, RmRecord *leftRecord, RmRecord *rightRecord) {
//         auto leftCol = cond.lhs_col;
//         auto leftColMeta = get_col(left_->cols(), leftCol);
//         auto rightCol = cond.rhs_col;
//         auto rightColMeta = get_col(right_->cols(), rightCol);
//         int length = leftColMeta->len;
//         char *leftValue = leftRecord->data + leftColMeta->offset;
//         char *rightValue = rightRecord->data + rightColMeta->offset;
//         ColType type = rightColMeta->type;
//         int change = ix_compare(leftValue, rightValue, type, length);
//         return judgeOperator(change, cond);
//     }
//     bool judgeOperator(int change, Condition cond) {
//         bool result = false;
//         switch (cond.op) {
//             case OP_NE: {
//                 if (change != 0) {
//                     result = true;
//                 }
//                 break;
//             }
//             case OP_LT: {
//                 if (change == -1) {
//                     result = true;
//                 }
//                 break;
//             }
//             case OP_GT: {
//                 if (change == 1) {
//                     result = true;
//                 }
//                 break;
//             }
//             case OP_LE: {
//                 if (change != 1) {
//                     result = true;
//                 }
//                 break;
//             }
//             case OP_GE: {
//                 if (change != -1) {
//                     result = true;
//                 }
//                 break;
//             }
//             case OP_EQ: {
//                 if (change == 0) {
//                     result = true;
//                 }
//                 break;
//             }
//         }
//         return result;
//     }
//     std::unique_ptr<RmRecord> Next() override {
//         // std::cout << "Next返回：";
//         // std::cout.write(left_->Next()->data, left_->Next()->size);
//         // std::cout << std::endl;
//         return left_->Next();
//     }

//     Rid &rid() override {
//         return _abstract_rid;
//     }
//     bool is_end() const override {
//         return isend;
//     };
//     const std::vector<ColMeta> &cols() const {
//         return cols_;
//     };
// };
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

class SemiJoinExecutor : public AbstractExecutor {
   private:
    std::unique_ptr<AbstractExecutor> left_;   // 左儿子节点（需要join的表）
    std::unique_ptr<AbstractExecutor> right_;  // 右儿子节点（需要join的表）
    size_t len_;                               // join后获得的每条记录的长度
    std::vector<ColMeta> cols_;                // join后获得的记录的字段

    std::vector<Condition> fed_conds_;  // join条件
    bool isend;

   public:
    SemiJoinExecutor(std::unique_ptr<AbstractExecutor> left, std::unique_ptr<AbstractExecutor> right,
                     std::vector<Condition> conds) {
        left_ = std::move(left);
        right_ = std::move(right);
        len_ = left_->tupleLen() + right_->tupleLen();
        // len_ = left_->tupleLen();

        cols_ = left_->cols();
        auto right_cols = right_->cols();
        for (auto &col : right_cols) {
            col.offset += left_->tupleLen();
        }

        cols_.insert(cols_.end(), right_cols.begin(), right_cols.end());
        isend = false;
        fed_conds_ = std::move(conds);
    }

    void beginTuple() override {
        left_->beginTuple();
        right_->beginTuple();
        isend = left_->is_end();  // 左表空则直接结束
        if (isend) {
            return;
        }
        // 找第一项
        auto leftRecord = left_->Next();
        if (!right_->is_end()) {
            auto rightRecord = right_->Next();
            bool matched = false;

            if (!fed_conds_.empty()) {
                for (auto &cond : fed_conds_) {
                    if (mainJudge(cond, leftRecord.get(), rightRecord.get())) {
                        matched = true;
                        break;
                    }
                }
            }
            if (!matched) {
                return;
            }
        }
        nextTuple();
    }

    void nextTuple() override {
        if (isend) {
            return;
        }
        if (!left_->is_end()) {
            left_->nextTuple();
        }

        while (!left_->is_end()) {
            auto leftRecord = left_->Next();
            // std::cout << "检查左表记录：";
            // std::cout.write(leftRecord->data, leftRecord->size);
            // std::cout << std::endl;
            // 右表全扫一遍
            right_->beginTuple();
            while (!right_->is_end()) {
                auto rightRecord = right_->Next();

                // std::cout << "检查右表记录：";
                // std::cout.write(rightRecord->data, rightRecord->size);
                // std::cout << std::endl;
                bool matched = false;

                // 评估所有连接条件
                if (!fed_conds_.empty()) {
                    for (auto &cond : fed_conds_) {
                        if (mainJudge(cond, leftRecord.get(), rightRecord.get())) {
                            matched = true;
                            break;
                        }
                    }
                }

                if (!matched) {
                    // std::cout << "找到了" << std::endl;
                    return;  // 找到后选用左表下一个并返回
                }
                // std::cout << "没找到" << std::endl;
                right_->nextTuple();
            }

            left_->nextTuple();
            isend = left_->is_end();
        }
        // std::cout << "找不到，结束" << std::endl;
        isend = true;
        return;
    }

    bool mainJudge(Condition &cond, RmRecord *leftRecord, RmRecord *rightRecord) {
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
    bool judgeOperator(int change, Condition cond) {
        bool result = false;
        switch (cond.op) {
            case OP_NE: {
                if (change != 0) {
                    result = true;
                }
                break;
            }
            case OP_LT: {
                if (change == -1) {
                    result = true;
                }
                break;
            }
            case OP_GT: {
                if (change == 1) {
                    result = true;
                }
                break;
            }
            case OP_LE: {
                if (change != 1) {
                    result = true;
                }
                break;
            }
            case OP_GE: {
                if (change != -1) {
                    result = true;
                }
                break;
            }
            case OP_EQ: {
                if (change == 0) {
                    result = true;
                }
                break;
            }
        }
        return result;
    }
    std::unique_ptr<RmRecord> Next() override {
        return left_->Next();
    }

    Rid &rid() override {
        return _abstract_rid;
    }
    bool is_end() const override {
        return isend;
    };
    const std::vector<ColMeta> &cols() const {
        return cols_;
    };
};