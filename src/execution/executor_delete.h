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

class DeleteExecutor : public AbstractExecutor {
   private:
    TabMeta tab_;                   // 表的元数据
    std::vector<Condition> conds_;  // delete的条件
    RmFileHandle *fh_;              // 表的数据文件句柄
    // std::vector<Rid> rids_;         // 需要删除的记录的位置
    std::string tab_name_;          // 表名称
    SmManager *sm_manager_;
    std::unique_ptr<AbstractExecutor> prev_; // 上游执行器

   public:
    DeleteExecutor(
            std::unique_ptr<AbstractExecutor> prev_executor,
            SmManager *sm_manager,
            const std::string &tab_name, 
            std::vector<Condition> conds,
            // std::vector<Rid> rids, 
            Context *context
    ){
        prev_ = std::move(prev_executor);
        sm_manager_ = sm_manager;
        tab_name_ = tab_name;
        tab_ = sm_manager_->db_.get_table(tab_name);
        fh_ = sm_manager_->fhs_.at(tab_name).get();
        conds_ = std::move(conds);
        // rids_ = rids;
        context_ = context;
    }

    std::unique_ptr<RmRecord> Next() override {
        // for(auto it:rids_){
        //     auto ridRecord=fh_->get_record(it,context_);
        //     RmRecord delete_record(ridRecord->size);
        //     memcpy(delete_record.data, ridRecord->data, ridRecord->size);
        //     //留了加索引相关的位置
        //     fh_->delete_record(it, context_);
        // }
        // return nullptr;

        // 1. 启动上游执行器
        prev_->beginTuple();
        
        // 2. 遍历上游执行器返回的所有记录
        while (!prev_->is_end()) {
            auto record_to_delete = prev_->Next(); // 获取记录
            Rid record_rid = prev_->rid();      // 获取记录的 Rid

            if (record_to_delete) { // 确保记录非空
                // 留了加索引相关的位置 (如果需要删除索引项)
                // 假设 IndexManager 实例是可用的
                // 例如：ix_manager_->delete_entry(tab.indexes, record_to_delete.get(), record_rid, context_);

                // 执行删除操作
                fh_->delete_record(record_rid, context_);
            }
            prev_->nextTuple(); // 移动到上游下一条记录
        }
        
        // 操作完成后返回 nullptr，表示没有更多记录可以发出
        return nullptr;
    }

    Rid &rid() override { return _abstract_rid; }

    const std::vector<ColMeta>& cols()  const override {
        return prev_->cols(); // 或者返回一个表示“受影响行数”的特殊列
    }

    bool is_end() const override {
        // DML 执行器通常只执行一次，所以第一次 Next() 返回后，就是结束了
        // 或者 Next() 会执行所有操作，然后 always true
        return true; // DML Executor 在其 Next() 完成后即结束
    }

    void beginTuple() override {
        // 对于 DML 执行器，beginTuple 通常只是重置内部状态，或者启动上游
        // 这里的 Next() 方法已经包含了 beginTuple/nextTuple 流程，
        // 所以这个 beginTuple 可以为空或确保不再重复调用 Next 内部的流程
        // prev_->beginTuple(); // 如果 Next() 内部有完整的 beginTuple/nextTuple/Next 循环，这里应该就够了
    }

    void nextTuple() override {
        // 对于 DML 执行器，Next() 通常执行整个操作。nextTuple 应该为空
    }
};