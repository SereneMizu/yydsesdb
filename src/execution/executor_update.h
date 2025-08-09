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
#include "common/common.h"
#include "execution_defs.h"
#include "execution_manager.h"
#include "executor_abstract.h"
#include "index/ix.h"
#include "parser/ast.h"
#include "system/sm.h"
#include "transaction/txn_defs.h"

inline Value evaluate_expr(ast::Expr *expr, const TabMeta &tab_meta, const RmRecord *record) {
    if (auto val_expr = dynamic_cast<ast::Value *>(expr)) {
        if (auto int_lit = dynamic_cast<ast::IntLit *>(val_expr)) {
            Value v;
            v.set_int(int_lit->val);
            return v;
        }
        if (auto float_lit = dynamic_cast<ast::FloatLit *>(val_expr)) {
            Value v;
            v.set_float(float_lit->val);
            return v;
        }
        if (auto str_lit = dynamic_cast<ast::StringLit *>(val_expr)) {
            Value v;
            v.set_str(str_lit->val);
            return v;
        }
        throw InternalError("Unsupported literal type in expression.");
    }

    if (auto col_expr = dynamic_cast<ast::Col *>(expr)) {
        auto col_meta = tab_meta.get_col(col_expr->col_name);
        Value v(col_meta->type, record->data + col_meta->offset, col_meta->len);
        return v;
    }

    if (auto arith_expr = dynamic_cast<ast::ArithExpr *>(expr)) {
        Value left_val = evaluate_expr(arith_expr->left.get(), tab_meta, record);
        Value right_val = evaluate_expr(arith_expr->right.get(), tab_meta, record);

        if (left_val.type != TYPE_INT && left_val.type != TYPE_FLOAT) {
            throw InternalError("Arithmetic operation on non-numeric type.");
        }
        if (right_val.type != TYPE_INT && right_val.type != TYPE_FLOAT) {
            throw InternalError("Arithmetic operation on non-numeric type.");
        }

        float result_float;
        switch (arith_expr->op) {
            case ast::OP_PLUS:
                result_float = left_val.get_float() + right_val.get_float();
                break;
            case ast::OP_MINUS:
                result_float = left_val.get_float() - right_val.get_float();
                break;
            case ast::OP_MULTIPLY:
                result_float = left_val.get_float() * right_val.get_float();
                break;
            case ast::OP_DIVIDE:
                if (right_val.get_float() == 0) throw InternalError("Division by zero.");
                result_float = left_val.get_float() / right_val.get_float();
                break;
        }

        // 根据左操作数的原始类型决定返回类型
        Value result;
        if (left_val.type == TYPE_INT && right_val.type == TYPE_INT) {
            result.set_int(static_cast<int>(result_float));
        } else {
            result.set_float(result_float);
        }
        return result;
    }

    throw InternalError("Unsupported expression type.");
}

class UpdateExecutor : public AbstractExecutor {
   private:
    TabMeta tab_;
    std::vector<Condition> conds_;
    RmFileHandle *fh_;
    std::vector<Rid> rids_;
    std::string tab_name_;
    // std::vector<SetClause> set_clauses_;
    std::vector<std::shared_ptr<ast::SetClause>> set_clauses_;
    SmManager *sm_manager_;

   public:
    // UpdateExecutor(SmManager *sm_manager, const std::string &tab_name, std::vector<SetClause> set_clauses,
    //                std::vector<Condition> conds, std::vector<Rid> rids, Context *context) {
    //     sm_manager_ = sm_manager;
    //     tab_name_ = tab_name;
    //     set_clauses_ = set_clauses;
    //     tab_ = sm_manager_->db_.get_table(tab_name);
    //     fh_ = sm_manager_->fhs_.at(tab_name).get();
    //     conds_ = conds;
    //     rids_ = rids;
    //     context_ = context;
    // }
    UpdateExecutor(SmManager *sm_manager, const std::string &tab_name, std::vector<std::shared_ptr<ast::SetClause>> set_clauses,
                   std::vector<Condition> conds, std::vector<Rid> rids, Context *context) {
        sm_manager_ = sm_manager;
        tab_name_ = tab_name;
        set_clauses_ = std::move(set_clauses);  // 存储AST set_clauses
        tab_ = sm_manager_->db_.get_table(tab_name);
        fh_ = sm_manager_->fhs_.at(tab_name).get();
        conds_ = conds;
        rids_ = rids;
        context_ = context;
    }
    std::unique_ptr<RmRecord> Next() override {
        // 2PL: 在修改表数据前申请排他锁
        if (!context_->lock_mgr_->lock_exclusive_on_table(context_->txn_, fh_->GetFd())) {
            throw TransactionAbortException(context_->txn_->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
        }

        for (auto &it : rids_) {
            auto record = fh_->get_record(it, context_);
            RmRecord updateRecord(record->size);
            memcpy(updateRecord.data, record->data, record->size);
            std::unique_ptr<char[]> newItem(new char[record->size]);
            memcpy(newItem.get(), record->data, record->size);
            // for (SetClause &setItem : set_clauses_) {
            //     auto col_meta = tab_.get_col(setItem.lhs.col_name);
            //     memcpy(newItem.get() + col_meta->offset, setItem.rhs.raw->data, col_meta->len);
            // }
            for (const auto &setItem : set_clauses_) {
                auto col_meta = tab_.get_col(setItem->col_name);
                Value new_val = evaluate_expr(setItem->val.get(), tab_, record.get());
                if (col_meta->type != new_val.type) {
                    if ((col_meta->type == TYPE_INT && new_val.type == TYPE_FLOAT) ||
                        (col_meta->type == TYPE_FLOAT && new_val.type == TYPE_INT)) {
                        if (col_meta->type == TYPE_INT) {
                            int val_to_write = new_val.get_int();
                            memcpy(newItem.get() + col_meta->offset, &val_to_write, col_meta->len);
                        } else {
                            float val_to_write = new_val.get_float();
                            memcpy(newItem.get() + col_meta->offset, &val_to_write, col_meta->len);
                        }
                    } else {
                        throw IncompatibleTypeError(coltype2str(col_meta->type), coltype2str(new_val.type));
                    }
                } else {
                    new_val.init_raw(col_meta->len);
                    memcpy(newItem.get() + col_meta->offset, new_val.raw->data, col_meta->len);
                }
            }
            for (auto &indexItem : tab_.indexes) {
                auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, indexItem.cols));
                int length = indexItem.col_tot_len;
                char key[length];
                char *p = key;
                for (int i = 0; i < indexItem.col_num; i++) {
                    const char *move = record->data + indexItem.cols[i].offset;
                    memcpy(p, move, indexItem.cols[i].len);
                    p += indexItem.cols[i].len;
                }
                indexHandler->delete_entry(key, context_->txn_);
                // 创建key的副本以避免栈变量被引用
                char* key_copy = new char[indexItem.col_tot_len];
                memcpy(key_copy, key, indexItem.col_tot_len);
                context_->txn_->append_index_write_record(new IndexWriteRecord(WType::DELETE_TUPLE, tab_name_, it, key_copy, indexItem.col_tot_len));
                delete[] key_copy;
                
                indexHandler->insert_entry(key, it, context_->txn_);
                key_copy = new char[indexItem.col_tot_len];
                memcpy(key_copy, key, indexItem.col_tot_len);
                context_->txn_->append_index_write_record(new IndexWriteRecord(WType::INSERT_TUPLE, tab_name_, it, key_copy, indexItem.col_tot_len));
                delete[] key_copy;
            }
            // 只对被修改的索引属性进行唯一性检测
            for (auto &indexItem : tab_.indexes) {
                // 检查当前索引是否包含被修改的列
                bool index_affected = false;
                for (int i = 0; i < indexItem.col_num; i++) {
                    for (const auto &setItem : set_clauses_) {
                        if (indexItem.cols[i].name == setItem->col_name) {
                            index_affected = true;
                            break;
                        }
                    }
                    if (index_affected) break;
                }
                
                // 只有当索引包含被修改的列时才进行唯一性检测
                if (index_affected) {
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
                            throw RMDBError("index is exist");
                        }
                    }
                }
            }
            fh_->update_record(it, newItem.get(), context_);
            // 事务
            context_->txn_->append_write_record(new WriteRecord(WType::UPDATE_TUPLE, tab_name_, it, updateRecord));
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
                indexHandler->insert_entry(key, it, context_->txn_);
                // 创建key的副本以避免栈变量被引用
                char* key_copy = new char[indexItem.col_tot_len];
                memcpy(key_copy, key, indexItem.col_tot_len);
                context_->txn_->append_index_write_record(new IndexWriteRecord(WType::INSERT_TUPLE, tab_name_, it, key_copy, indexItem.col_tot_len));
                delete[] key_copy;

            }
        }
        return nullptr;
    }

    Rid &rid() override {
        return _abstract_rid;
    }
};