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
#include "optimizer/plan.h" 

class SeqScanExecutor : public AbstractExecutor {
   private:
    std::string tab_name_;              // 表的名称
    TabMeta tab_;
    std::vector<Condition> conds_;      // scan的条件
    RmFileHandle *fh_;                  // 表的数据文件句柄
    std::vector<ColMeta> cols_;         // scan后生成的记录的字段
    size_t len_;                        // scan后生成的每条记录的长度
    std::vector<Condition> fed_conds_;  // 同conds_，两个字段相同

    Rid rid_;
    std::unique_ptr<RecScan> scan_;  // table_iterator

    SmManager *sm_manager_;
    Context *context_;


    // 列裁剪所需的状态变量
    bool is_projection_inited_ = false;
    bool is_all_cols_required_ = true;
    std::vector<ColMeta> required_cols_meta_;
    size_t slim_tuple_len_;

   public:
    SeqScanExecutor(SmManager *sm_manager, std::string tab_name, std::vector<Condition> conds, Context *context) {
        sm_manager_ = sm_manager;
        tab_name_ = std::move(tab_name);
        tab_ = sm_manager_->db_.get_table(tab_name_);
        conds_ = std::move(conds);
        TabMeta &tab = sm_manager_->db_.get_table(tab_name_);
        fh_ = sm_manager_->fhs_.at(tab_name_).get();
        cols_ = tab.cols;
        // len_ = cols_.back().offset + cols_.back().len;
        len_ = 0; // 重新计算长度，避免依赖 back()
        for(const auto& col : cols_) { len_ += col.len; }
        context_ = context;
        fed_conds_ = conds_;
    }

    /**
     * @brief 【新增】用于配置投影下推的 Setter 方法
     * @param required_cols planner 计算出的需要读取的列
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

    //  /**
    //  * @brief 【修改】构造函数，现在接收一个 ScanPlan 对象
    //  * 这样做更清晰，且能获取到 planner 计算出的 required_cols_
    //  */
    // SeqScanExecutor(SmManager *sm_manager, std::shared_ptr<ScanPlan> plan, Context *context) {
    //     sm_manager_ = sm_manager;
    //     context_ = context;
    //     plan_ = std::move(plan); // 保存 plan
        
    //     // 从 plan 对象中初始化成员变量
    //     tab_name_ = plan_->tab_name_;
    //     conds_ = plan_->conds_;
    //     tab_ = sm_manager_->db_.get_table(tab_name_);
    //     fh_ = sm_manager_->fhs_.at(tab_name_).get();

    //     // 【新增】根据 Plan 初始化列裁剪信息
    //     if (plan_->required_cols_.empty()) {
    //         // 如果 planner 未指定需要的列，则表示需要所有列 (例如 SELECT *)
    //         is_all_cols_required_ = true;
    //         required_cols_meta_ = tab_.cols; // schema 就是完整的表 schema
    //     } else {
    //         is_all_cols_required_ = false;
    //         // 预先计算裁剪后的 schema 和长度
    //         for (const auto& req_col : plan_->required_cols_) {
    //             // 确保列存在，并获取其元数据
    //             auto col_meta_it = tab_.get_col(req_col.col_name);
    //             required_cols_meta_.push_back(*col_meta_it);
    //         }
    //     }
        
    //     // 重新计算裁剪后的元组长度
    //     slim_tuple_len_ = 0;
    //     for(const auto& col : required_cols_meta_) { slim_tuple_len_ += col.len; }
    // }

    // void beginTuple() override {
    //     scan_ = std::make_unique<RmScan>(fh_);
    //     if (scan_->is_end()) {
    //         return;
    //     }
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
    //     }
    //     return;
    // }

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
    //     }
    // }
    // std::unique_ptr<RmRecord> Next() override {
    //     return fh_->get_record(rid_, context_);
    // }
    /**
     * @brief 【修改】初始化扫描。只创建/重置扫描器，不提前寻找记录。
     */
    void beginTuple() override {
        scan_ = std::make_unique<RmScan>(fh_); // 您的 RecScan 或 RmScan
    }

    // /**
    //  * @brief 【核心修改】实现正确的迭代逻辑。
    //  * 每次调用，都会寻找并返回下一个满足条件的记录。
    //  */
    // std::unique_ptr<RmRecord> Next() override {
    //     // 循环直到找到一个满足所有条件的元组，或者扫描结束
    //     while (!scan_->is_end()) {
    //         // 1. 获取当前位置的 rid 和 record
    //         rid_ = scan_->rid();
    //         auto record = fh_->get_record(rid_, context_);

    //         // 2. 立刻将扫描器向前推进，为下一次调用 Next() 做准备
    //         scan_->next();

    //         // 3. 检查刚刚获取的 record 是否满足所有 WHERE 条件
    //         bool conditions_met = true;
    //         for (auto &cond : conds_) {
    //             if (!mainJudge(cond, record.get())) {
    //                 conditions_met = false;
    //                 break;
    //             }
    //         }
            
    //         if (conditions_met) {
    //             return record; // 满足条件，返回这条记录
    //         }
    //         // 如果不满足，循环会继续，此时 scan_ 已经指向了下一个位置
    //     }
        
    //     // 如果循环结束（因为 scan_->is_end() 为 true），则说明已到达表末尾
    //     return nullptr;
    // }

    /**
     * @brief 【核心修改】Next() 方法现在会执行列裁剪
     */
    std::unique_ptr<RmRecord> Next() override {
        // 断言，确保在执行前已经调用了 init_projection
        assert(is_projection_inited_ && "FATAL: SeqScanExecutor::init_projection() was not called before Next()");
        
        while (!scan_->is_end()) {
            rid_ = scan_->rid();
            // 1. 从磁盘读取完整的原始记录
            auto full_record = fh_->get_record(rid_, context_);
            scan_->next();

            // 2. 在完整的原始记录上进行条件判断 (使用您已有的 mainJudge)
            bool conditions_met = true;
            for (auto &cond : conds_) {
                if (!mainJudge(cond, full_record.get())) {
                    conditions_met = false;
                    break;
                }
            }
            
            if (conditions_met) {
                // ======================= 【在这里加入调试代码】 =======================
                printf("[SEQ_SCAN DBG] Found a matching record. Full tuple size on disk: %zu bytes\n", full_record->size);
                // ====================================================================

                // 【修正 Bug #1】确保返回的 RmRecord 拥有数据的所有权
                if (is_all_cols_required_) {
                    // 创建一个副本，而不是直接返回指向缓冲区的指针
                    int full_size = 0;
                    for(const auto& col : tab_.cols) full_size += col.len;
                    auto record_copy = std::make_unique<RmRecord>(full_size);
                    memcpy(record_copy->data, full_record->data, full_size);
                    return record_copy;
                }

                // 执行列裁剪
                auto slim_record = std::make_unique<RmRecord>(slim_tuple_len_);
                char* dest_ptr = slim_record->data;
                // ======================= 【这是本次最关键的修复】 =======================
                // 遍历我们为“瘦”元组生成的新 schema (required_cols_meta_)
                for (const auto& slim_meta : required_cols_meta_) {
                    // 对于新 schema 中的每一列，去原始的完整 schema (tab_) 中查找它的信息，
                    // 以获取它在 full_record_from_buffer 中的正确原始偏移量
                    auto full_meta_it = tab_.get_col(slim_meta.name);
                    
                    // 从 full_record 中使用【原始偏移量】读取数据，
                    // 拷贝到新元组的【当前位置】
                    memcpy(dest_ptr, full_record->data + full_meta_it->offset, slim_meta.len);
                    dest_ptr += slim_meta.len;
                }
                // ====================================================================
                // ======================= 【在这里加入调试代码】 =======================
                printf("    -> Column pruning applied. Returning slim tuple size: %zu bytes\n", slim_record->size);
                // ====================================================================
                return slim_record; // 返回裁剪后的元组
            }
        }
        return nullptr;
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

    void nextTuple() override { /* ... 保留为空即可 ... */ }
    Rid &rid() override { return rid_; }
    size_t tupleLen() const { return len_; };
    bool is_end() const override { return scan_ == nullptr || scan_->is_end(); };
    // const std::vector<ColMeta> &cols() const { return cols_; };
    // 【修改】cols() 函数现在应该返回裁剪后的 schema
    const std::vector<ColMeta>& cols() const override { return is_projection_inited_ ? required_cols_meta_ : cols_; }
};