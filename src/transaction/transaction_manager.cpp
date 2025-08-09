/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "transaction_manager.h"

#include "record/rm_file_handle.h"
#include "system/sm_manager.h"

std::unordered_map<txn_id_t, Transaction*> TransactionManager::txn_map = {};

/**
 * @description: 事务的开始方法
 * @return {Transaction*} 开始事务的指针
 * @param {Transaction*} txn 事务指针，空指针代表需要创建新事务，否则开始已有事务
 * @param {LogManager*} log_manager 日志管理器指针
 */
Transaction* TransactionManager::begin(Transaction* txn, LogManager* log_manager) {
    // Todo:
    // 1. 判断传入事务参数是否为空指针
    // 2. 如果为空指针，创建新事务
    // 3. 把开始事务加入到全局事务表中
    // 4. 返回当前事务指针
    // 如果需要支持MVCC请在上述过程中添加代码
    if (txn == nullptr) {
        txn_id_t new_txn_id = next_txn_id_.fetch_add(1);
        txn = new Transaction(new_txn_id);
        txn->set_txn_mode(true);
        txn->set_state(TransactionState::DEFAULT);
        txn->set_start_ts(next_timestamp_.fetch_add(1));
    }
    std::unique_lock<std::mutex> lock(latch_);
    txn_map[txn->get_transaction_id()] = txn;
    return txn;
}

/**
 * @description: 事务的提交方法
 * @param {Transaction*} txn 需要提交的事务
 * @param {LogManager*} log_manager 日志管理器指针
 */
void TransactionManager::commit(Transaction* txn, LogManager* log_manager) {
    // Todo:
    // 1. 如果存在未提交的写操作，提交所有的写操作
    // 2. 释放所有锁
    // 3. 释放事务相关资源，eg.锁集
    // 4. 把事务日志刷入磁盘中
    // 5. 更新事务状态
    // 如果需要支持MVCC请在上述过程中添加代码
    auto write_set = txn->get_write_set();
    while (!(write_set->empty())) {
        // XXX: 这部分需要吗？不需要
        // WriteRecord* write_record = write_set->front();
        // Context* context = new Context(lock_manager_, log_manager, txn);
        // RmFileHandle* fh_ = sm_manager_->fhs_.at(write_record->GetTableName()).get();
        // switch (write_record->GetWriteType()) {
        //     case WType::INSERT_TUPLE:
        //         fh_->insert_record(write_record->GetRecord().data, context);
        //         break;
        //     case WType::DELETE_TUPLE:
        //         fh_->delete_record(write_record->GetRid(), context);
        //         break;
        //     case WType::UPDATE_TUPLE:
        //         fh_->update_record(write_record->GetRid(), write_record->GetRecord().data, context);
        //         break;
        // }
        WriteRecord* write_record = write_set->front();
        write_set->pop_front();
        delete write_record;  // 释放WriteRecord对象内存
    }

    auto lock_set = txn->get_lock_set();
    // 创建锁集合的副本，避免在遍历时修改原集合导致迭代器失效
    std::unordered_set<LockDataId> lock_set_copy = *lock_set;
    for (auto& lock_set_it : lock_set_copy) {
        lock_manager_->unlock(txn, lock_set_it);
    }
    // lock_set在unlock中已经被清空，这里不需要再次清空

    log_manager->flush_log_to_disk();
    
    // 在锁保护下更新事务状态并从全局事务表中移除
    std::unique_lock<std::mutex> lock(latch_);
    txn->set_state(TransactionState::COMMITTED);
    txn_map.erase(txn->get_transaction_id());
    lock.unlock();
    // 注释掉delete txn，避免悬空指针问题
    // delete txn;
}

/**
 * @description: 事务的终止（回滚）方法
 * @param {Transaction *} txn 需要回滚的事务
 * @param {LogManager} *log_manager 日志管理器指针
 */
void TransactionManager::abort(Transaction* txn, LogManager* log_manager) {
    // Todo:
    // 1. 回滚所有写操作
    // 2. 释放所有锁
    // 3. 清空事务相关资源，eg.锁集
    // 4. 把事务日志刷入磁盘中
    // 5. 更新事务状态
    // 如果需要支持MVCC请在上述过程中添加代码

    // 回滚索引写操作
    auto index_write_set = txn->get_index_write_set();
    while (!index_write_set->empty()) {
        IndexWriteRecord* index_write_record = index_write_set->back();
        TabMeta& tab_ = sm_manager_->db_.get_table(index_write_record->GetTableName());
        for (auto& indexItem : tab_.indexes) {
            // 获取索引处理器
            auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(index_write_record->GetTableName(), indexItem.cols)).get();
            switch (index_write_record->GetWriteType()) {
                case WType::INSERT_TUPLE: {
                    ih->delete_entry(index_write_record->GetKey(), nullptr);
                    break;
                }
                case WType::DELETE_TUPLE: {
                    ih->insert_entry(index_write_record->GetKey(), index_write_record->GetRid(), nullptr);
                    break;
                }
                case WType::UPDATE_TUPLE: {
                    break;
                }
            }
        }
        index_write_set->pop_back();
        delete index_write_record;
    }

    // 回滚记录写操作
    auto write_set = txn->get_write_set();
    while (!write_set->empty()) {
        // 回滚
        WriteRecord* write_record = write_set->back();
        char* write_record_data = write_record->GetRecord().data;
        Context* context = new Context(lock_manager_, log_manager, txn);
        RmFileHandle* fh = sm_manager_->fhs_.at(write_record->GetTableName()).get();
        switch (write_record->GetWriteType()) {
            case WType::INSERT_TUPLE: {
                // 回滚插入
                fh->delete_record(write_record->GetRid(), context);
                break;
            }
            case WType::DELETE_TUPLE: {
                // 回滚删除
                fh->insert_record(write_record_data, context);
                break;
            }
            case WType::UPDATE_TUPLE: {
                // 回滚更新
                fh->update_record(write_record->GetRid(), write_record_data, context);
                break;
            }
        }
        delete context;

        delete write_record;  // 释放WriteRecord对象内存
        write_set->pop_back();
    }

    auto lock_set = txn->get_lock_set();
    // 创建锁集合的副本，避免在遍历时修改原集合导致迭代器失效
    std::unordered_set<LockDataId> lock_set_copy = *lock_set;
    for (auto& lock_set_it : lock_set_copy) {
        lock_manager_->unlock(txn, lock_set_it);
    }
    // lock_set在unlock中已经被清空，这里不需要再次清空

    log_manager->flush_log_to_disk();
    
    // 在锁保护下更新事务状态并从全局事务表中移除
    std::unique_lock<std::mutex> lock(latch_);
    txn->set_state(TransactionState::ABORTED);
    txn_map.erase(txn->get_transaction_id());
    lock.unlock();
    // 注释掉delete txn，避免悬空指针问题
    // delete txn;
}