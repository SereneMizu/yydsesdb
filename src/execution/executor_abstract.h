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
#include "common/common.h"
#include "index/ix.h"
#include "system/sm.h"


class AbstractExecutor {
   public:
    Rid _abstract_rid;

    Context *context_;

    virtual ~AbstractExecutor() = default;

    virtual size_t len() const { return 0; };

    virtual const std::vector<ColMeta> &cols() const {
        std::vector<ColMeta> *_cols = nullptr;
        return *_cols;
    };

    virtual std::string getType() { return "AbstractExecutor"; };

    virtual void beginTuple(){};

    virtual void nextTuple(){};

    virtual bool is_end() const { return true; };

    virtual Rid &rid() = 0;

    virtual std::unique_ptr<RmRecord> Next() = 0;

    // virtual ColMeta get_col_offset(const TabCol &target) {
    //     return ColMeta();
    // };
    virtual ColMeta get_col_offset(const TabCol &target) {
        const auto& output_cols = this->cols();
        for (const auto& col_meta : output_cols) {
            if (col_meta.tab_name == target.tab_name && col_meta.name == target.col_name) {
                return col_meta;
            }
        }

        throw ColumnNotFoundError("Column '" + target.tab_name + "." + target.col_name + "' not found in current executor's output.");
    }

    std::vector<ColMeta>::const_iterator get_col(const std::vector<ColMeta> &rec_cols, const TabCol &target) {
        auto pos = std::find_if(rec_cols.begin(), rec_cols.end(), [&](const ColMeta &col) {
            return col.tab_name == target.tab_name && col.name == target.col_name;
        });
        if (pos == rec_cols.end()) {
            throw ColumnNotFoundError(target.tab_name + '.' + target.col_name);
        }
        return pos;
    }

    std::vector<ColMeta>::const_iterator get_agg_col(const std::vector<ColMeta> &rec_cols, const TabCol &target) {
      auto pos = std::find_if(rec_cols.begin(), rec_cols.end(), [&](const ColMeta &col) {
        return col.tab_name == target.tab_name && col.name == target.col_name && col.ailas == target.alias;
      });
      if (pos == rec_cols.end()) {
        throw ColumnNotFoundError(target.tab_name + '.' + target.col_name);
      }
      return pos;
    }

    bool Compare(const Condition &cond, const ColMeta &leftCol, ColType left_t, char *left,
                    ColType right_t, char *right) {
        // int cmp = 0;
        // bool res = false;
        int cmp;
        bool res;
        if (left_t != right_t) {
            if (!((left_t == ColType::TYPE_INT && right_t == ColType::TYPE_FLOAT) ||
                (left_t == ColType::TYPE_FLOAT && right_t == ColType::TYPE_INT))) {
                throw InternalError("Type mismatch");
            }
        }
        if (left_t == ColType::TYPE_INT && right_t == ColType::TYPE_FLOAT) {
            char *left_float_buf = new char[sizeof(float)];
            *(float *)left_float_buf = static_cast<float>(*(int *)left);
            cmp = ix_compare(left_float_buf, right, right_t, leftCol.len);
            delete[] left_float_buf;
        } 
        else if (left_t == ColType::TYPE_FLOAT && right_t == ColType::TYPE_INT) {
            char *right_float_buf = new char[sizeof(float)];
            *(float *)right_float_buf = static_cast<float>(*(int *)right);
            cmp = ix_compare(left, right_float_buf, left_t, leftCol.len);
            delete[] right_float_buf;
        }
        else { // 如果类型匹配，或者是不支持的类型交叉转换但不是 INT/FLOAT
            cmp = ix_compare(left, right, right_t, leftCol.len);
        }
    //   if (left_t == ColType::TYPE_INT && right_t == ColType::TYPE_FLOAT) {
    //     char *left_float = new char[4];
    //     *(float *)left_float = *(int *)left;
    //     cmp = ix_compare(left_float, right, right_t, leftCol.len);
    //     delete[] left_float;
    //   } 
    //   else if (left_t == ColType::TYPE_FLOAT && right_t == ColType::TYPE_INT) {
    //     char *right_float = new char[4];
    //     *(float *)right_float = *(int *)right;
    //     cmp = ix_compare(left, right_float, left_t, leftCol.len);
    //     delete[] right_float;
    //   } 
    //   else if (left_t != right_t) {
    //     throw InternalError("Type mismatch");
    //   } else {
    //     cmp = ix_compare(left, right, right_t, leftCol.len);
    //   }
      
        switch (cond.op) {
            case OP_NE:
                res = cmp != 0;
                break;
            case OP_LT:
                res = cmp < 0;
                break;
            case OP_GT:
                res = cmp > 0;
                break;
            case OP_EQ:
                res = cmp == 0;
                break;
            case OP_GE:
                res = cmp >= 0;
                break;
            case OP_LE:
                res = cmp <= 0;
                break;
            default:
                throw InternalError("Unexpected op type");
        }
      return res;
    }

    // bool Check(const std::vector<ColMeta>& rec_cols,
    //         const std::vector<Condition> &conds, 
    //         const std::unique_ptr<RmRecord> &rec) {
    //   bool res = true;
    //   for (auto &cond : conds) {
    //       auto cond_col = cond.lhs_col;
    //       auto &left_col = *get_col(rec_cols, cond_col);

    //       ColType left_t = left_col.type;
    //       char *left = rec->data + left_col.offset;

    //       ColType right_t;
    //       char *right;

    //       std::unique_ptr<RmRecord> query_rec;

    //       if (cond.is_rhs_val && cond.query == nullptr && !cond.is_in) {
    //           right_t = cond.rhs_val.type;
    //           right = cond.rhs_val.raw->data;
    //       }else if(cond.exec != nullptr && !cond.is_in) {
    //           cond.exec->beginTuple();
    //           query_rec= cond.exec->Next();
    //           cond.exec->nextTuple();
    //           auto cols = cond.exec->cols();
    //           if(query_rec == nullptr) return false;
    //           if(!cond.exec->is_end()) {
    //               throw InternalError("Subquery return more than one row");
    //           }
    //           if(cols.size()>1) {
    //               throw InternalError("Subquery return more than one column");
    //           }
    //           right_t = cols[0].type;
    //           right = query_rec->data;
    //       }else if(cond.exec != nullptr && cond.is_in) {
    //           bool in_res = false;
    //           cond.exec->beginTuple();
    //           while(!cond.exec->is_end()) {
    //               query_rec = cond.exec->Next();
    //               if(query_rec == nullptr) return false;
    //               auto cols = cond.exec->cols();
    //               if(cols.size()>1) {
    //                   throw InternalError("Subquery return more than one column");
    //               }
    //              if(Compare(cond,left_col,left_t,left,cols[0].type,query_rec->data)) {
    //                 in_res = true;
    //                 break;
    //              }
    //               cond.exec->nextTuple();
    //           }
    //           if(!in_res) return false;
    //           continue;
    //       }else if(cond.is_in && !cond.values.empty()) {
    //           bool in_res = false;
    //           for(auto& val : cond.values) {
    //               if(Compare(cond,left_col,left_t,left,val->type,val->raw->data)) {
    //                   in_res = true;
    //                   break;
    //               }
    //           }
    //           if(!in_res) return false;
    //           continue;
    //       }
    //       else{
    //       auto right_col = *get_col(rec_cols, cond.rhs_col);
    //       right = rec->data + right_col.offset;
    //       right_t = right_col.type;
    //       }
    //       res = Compare(cond,left_col,left_t,left,right_t,right);
    //       if(!res) break;
    //   }
    //   return res;
    // }
    bool Check(const std::vector<ColMeta>& rec_cols,
               const std::vector<Condition> &conds,
               const std::unique_ptr<RmRecord> &rec) {
      
      bool res = true;

      for (auto &cond : conds) {
          auto cond_col = cond.lhs_col;
          auto &left_col = *get_col(rec_cols, cond_col);
          ColType left_t = left_col.type;
          char *left = rec->data + left_col.offset;

          ColType right_t;
          char *right;
          std::unique_ptr<RmRecord> query_rec;

          if (cond.exec != nullptr) {
              if (!cond.is_in) {
                  cond.exec->beginTuple();
                  query_rec = cond.exec->Next();
                  cond.exec->nextTuple();

                  if (query_rec == nullptr) {
                      res = false;
                      break;
                  }
                  if (!cond.exec->is_end()) {
                      throw InternalError("Subquery must return at most one row for scalar comparison");
                  }
                  auto cols = cond.exec->cols();
                  if (cols.size() > 1) {
                      throw InternalError("Subquery for scalar comparison must return exactly one column");
                  }
                  right_t = cols[0].type;
                  right = query_rec->data;
              } 
              else {
                  bool in_res = false;
                  cond.exec->beginTuple();

                  while (!cond.exec->is_end()) {
                      query_rec = cond.exec->Next(); 
                      if (query_rec == nullptr) { 
                          res = false; 
                          break;
                      }
                      auto cols = cond.exec->cols(); 
                      if (cols.size() > 1) {
                          throw InternalError("Subquery for IN clause must return exactly one column");
                      }
                     
                     if (Compare(cond, left_col, left_t, left, cols[0].type, query_rec->data)) {
                        in_res = true;
                        break;
                     }
                      cond.exec->nextTuple();
                  }
                  if (!in_res) {
                      res = false;
                  }
                  continue;
              }
          } 
          else if (cond.is_in && !cond.values.empty()) { 
              bool in_res = false;

              for (auto& val : cond.values) {
                  if (Compare(cond, left_col, left_t, left, val->type, val->raw->data)) {
                      in_res = true;
                      break;
                  }
              }
              if (!in_res) {
                  res = false;
              }
              continue;
          } 
          else if (cond.is_rhs_val && cond.query == nullptr) {
              right_t = cond.rhs_val.type;
              right = cond.rhs_val.raw->data;
          } 
          else {
              auto right_col = *get_col(rec_cols, cond.rhs_col);
              right = rec->data + right_col.offset;
              right_t = right_col.type;
          }

          if (res) {
              res = Compare(cond, left_col, left_t, left, right_t, right);
          } else {
              break;
          }

          if (!res) {
              break;
          }
      }

      return res;
    }
};