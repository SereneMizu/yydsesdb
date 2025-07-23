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

class IndexScanExecutor : public AbstractExecutor {
   private:
    std::string tab_name_;              // 表名称
    TabMeta tab_;                       // 表的元数据
    std::vector<Condition> conds_;      // 扫描条件
    RmFileHandle *fh_;                  // 表的数据文件句柄
    std::vector<ColMeta> cols_;         // 需要读取的字段
    size_t len_;                        // 选取出来的一条记录的长度
    std::vector<Condition> fed_conds_;  // 扫描条件，和conds_字段相同

    std::vector<std::string> index_col_names_;
    IndexMeta index_meta_;

    Rid rid_;
    // std::unique_ptr<RecScan> scan_;
    std::unique_ptr<IxScan> scan_{nullptr}; // 【修改】类型应为 IxScan

    SmManager *sm_manager_;
    Iid left;
    Iid right;


    // 列裁剪所需的状态变量
    bool is_projection_inited_ = false;
    bool is_all_cols_required_ = true;
    std::vector<ColMeta> required_cols_meta_;
    size_t slim_tuple_len_;

   public:
    IndexScanExecutor(SmManager *sm_manager, std::string tab_name, std::vector<Condition> conds, std::vector<std::string> index_col_names,
                      Context *context) {
        sm_manager_ = sm_manager;
        context_ = context;
        tab_name_ = std::move(tab_name);
        tab_ = sm_manager_->db_.get_table(tab_name_);
        conds_ = std::move(conds);
        index_col_names_ = index_col_names;
        index_meta_ = *(tab_.get_index_meta(index_col_names_));
        fh_ = sm_manager_->fhs_.at(tab_name_).get();
        cols_ = tab_.cols;
        // len_ = cols_.back().offset + cols_.back().len;
        len_ = 0;
        for(const auto& col : cols_) { len_ += col.len; }
        std::map<CompOp, CompOp> swap_op = {
            {OP_EQ, OP_EQ},
            {OP_NE, OP_NE},
            {OP_LT, OP_GT},
            {OP_GT, OP_LT},
            {OP_LE, OP_GE},
            {OP_GE, OP_LE},
        };

        for (auto &cond : conds_) {
            if (cond.lhs_col.tab_name != tab_name_) {
                // lhs is on other table, now rhs must be on this table
                assert(!cond.is_rhs_val && cond.rhs_col.tab_name == tab_name_);
                // swap lhs and rhs
                std::swap(cond.lhs_col, cond.rhs_col);
                cond.op = swap_op.at(cond.op);
            }
        }
        fed_conds_ = conds_;
    }

    /**
     * @brief 【新增】用于配置投影下推的 Setter 方法
     */
    void init_projection(const std::vector<TabCol>& required_cols) {
        // 【修正 Bug #2】使用更可靠的方式判断是否需要所有列
        if (required_cols.size() == tab_.cols.size()) {
            is_all_cols_required_ = true;
            required_cols_meta_ = tab_.cols;
        } else {
            is_all_cols_required_ = false;
            slim_tuple_len_ = 0;
            required_cols_meta_.clear(); // 清空旧数据
            
            // ======================= 【这是本次最关键的修复】 =======================
            int current_offset = 0; // 新的偏移量从0开始计算
            for (const auto& req_col : required_cols) {
                auto col_meta_it = tab_.get_col(req_col.col_name);
                ColMeta new_meta = *col_meta_it; // 复制一份元数据
                
                new_meta.offset = current_offset; // 【关键】设置新的、相对于“瘦”元组的正确偏移量
                
                required_cols_meta_.push_back(new_meta);
                slim_tuple_len_ += new_meta.len;
                current_offset += new_meta.len;
            }
            // ====================================================================
        }
        is_projection_inited_ = true;
    }

    void beginTuple() override {
        RmRecord lowKey(index_meta_.col_tot_len), highKey(index_meta_.col_tot_len);

        size_t offset = 0;
        for (const auto &col : index_meta_.cols) {
            Value high = create_bound_value(col.type, true, col.len);
            Value low = create_bound_value(col.type, false, col.len);
            for (auto cond : fed_conds_) {
                if (cond.lhs_col.col_name == col.name && cond.is_rhs_val) {
                    TabCol rightCol;
                    rightCol.col_name = cond.lhs_col.col_name;
                    rightCol.tab_name = tab_name_;
                    auto rightColMeta = get_col(cols_, rightCol);
                    if (cond.op == OP_EQ) {
                        if (ix_compare(cond.rhs_val.raw->data, low.raw->data, rightColMeta->type, col.len) == 1) low = cond.rhs_val;
                        if (ix_compare(cond.rhs_val.raw->data, high.raw->data, rightColMeta->type, col.len) == -1) high = cond.rhs_val;
                    } else if (cond.op == OP_GT || cond.op == OP_GE) {
                        if (ix_compare(cond.rhs_val.raw->data, low.raw->data, rightColMeta->type, col.len) == 1) low = cond.rhs_val;
                    } else if (cond.op == OP_LT || cond.op == OP_LE) {
                        if (ix_compare(cond.rhs_val.raw->data, high.raw->data, rightColMeta->type, col.len) == -1) high = cond.rhs_val;
                    }
                }
            }
            memcpy(highKey.data + offset, high.raw->data, col.len);
            memcpy(lowKey.data + offset, low.raw->data, col.len);
            offset += col.len;
        }
        auto ih_ = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab_name_, index_col_names_)).get();
        left = ih_->lower_bound(lowKey.data);
        right = ih_->upper_bound(highKey.data);
        scan_ = std::make_unique<IxScan>(ih_, left, right, sm_manager_->get_bpm());
        // if (scan_->is_end()) {
        //     return;
        // }
        // while (!scan_->is_end()) {
        //     bool judge = true;
        //     rid_ = scan_->rid();
        //     auto RecordPtr = fh_->get_record(rid_, context_);
        //     for (auto &it : fed_conds_) {
        //         if (!mainJudge(it, RecordPtr.get())) {
        //             judge = false;
        //             break;
        //         }
        //     }
        //     if (judge) {
        //         break;
        //     }
        //     scan_->next();
        //     if (scan_->is_end()) {
        //         break;
        //     }
        // }
    }

    /**
     * @brief 【核心修改】Next() 方法现在驱动整个迭代、过滤和裁剪过程
     */
    std::unique_ptr<RmRecord> Next() override {
        assert(is_projection_inited_ && "FATAL: IndexScanExecutor::init_projection() was not called");

        // 循环直到从索引中找到一个满足所有条件的记录，或者扫描结束
        while (!scan_->is_end()) {
            // 1. 从索引扫描器获取 rid
            rid_ = scan_->rid();
            // 2. 从数据文件获取完整的原始记录
            auto full_record = fh_->get_record(rid_, context_);
            // 3. 立刻将索引扫描器向前推进
            scan_->next();

            // 4. 在完整的原始记录上进行所有条件的判断
            bool conditions_met = true;
            for (auto &it : conds_) {
                if (!mainJudge(it, full_record.get())) {
                    conditions_met = false;
                    break;
                }
            }
            
            if (conditions_met) {
                if (is_all_cols_required_) {
                    int full_size = 0;
                    for(const auto& col : cols_) full_size += col.len;
                    auto record_copy = std::make_unique<RmRecord>(full_size);
                    memcpy(record_copy->data, full_record->data, full_size);
                    return record_copy;
                }
                auto slim_record = std::make_unique<RmRecord>(slim_tuple_len_);
                char* dest_ptr = slim_record->data;
                for (const auto& slim_meta : required_cols_meta_) {
                    auto full_meta_it = tab_.get_col(slim_meta.name);
                    
                    memcpy(dest_ptr, full_record->data + full_meta_it->offset, slim_meta.len);
                    dest_ptr += slim_meta.len;
                }
                return slim_record;
            }
        }
        return nullptr; // 索引扫描结束
    }

    // void nextTuple() override {
    //     if (scan_->is_end()) {
    //         return;
    //     }
    //     scan_->next();
    //     while (!scan_->is_end()) {
    //         bool judge = true;
    //         rid_ = scan_->rid();
    //         auto RecordPtr = fh_->get_record(rid_, context_);
    //         for (auto &it : fed_conds_) {
    //             if (!mainJudge(it, RecordPtr.get())) {
    //                 judge = false;
    //                 break;
    //             }
    //         }
    //         if (judge) {
    //             break;
    //         }
    //         scan_->next();
    //         if (scan_->is_end()) {
    //             break;
    //         }
    //     }
    // }

    // std::unique_ptr<RmRecord> Next() override {
    //     return fh_->get_record(rid_, context_);
    // }
    
    Value create_bound_value(ColType type, bool is_upper, size_t len) {
        Value val;
        switch (type) {
            case TYPE_INT:
                val.set_int(is_upper ? INT32_MAX : INT32_MIN);
                break;
            case TYPE_FLOAT:
                val.set_float(is_upper ? __FLT_MAX__ : -__FLT_MAX__);
                break;
            case TYPE_STRING: {
                char fill_char = is_upper ? static_cast<char>(255) : static_cast<char>(0);
                val.set_str(std::string(len, fill_char));
                break;
            }
            default:
                throw RMDBError("Unsupported column type for index scan");
        }
        val.init_raw(len);
        return val;
    }
    bool mainJudge(Condition &cond, RmRecord *aim) {
        ColType type;
        auto leftCol = cond.lhs_col;
        auto leftColMeta = get_col(cols_, leftCol);
        int length = leftColMeta->len;
        char *leftValue = aim->data + leftColMeta->offset;
        char *rightValue;
        if (cond.is_rhs_val) {
            type = cond.rhs_val.type;
            rightValue = cond.rhs_val.raw->data;
        } else {
            auto rightCol = cond.rhs_col;
            auto rightColMeta = get_col(cols_, rightCol);
            type = rightColMeta->type;
            rightValue = aim->data + rightColMeta->offset;
        }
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

    // 其他接口函数
    void nextTuple() override { }
    Rid &rid() override { return rid_; }
    bool is_end() const override { return scan_->is_end(); };
    // const std::vector<ColMeta> &cols() const { return cols_; };
    // 【修改】cols() 函数现在应该返回裁剪后的 schema
    const std::vector<ColMeta>& cols() const override { return is_projection_inited_ ? required_cols_meta_ : cols_; }
    size_t tupleLen() const { return len_; };
};