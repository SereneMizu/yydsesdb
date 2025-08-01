/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "lock_manager.h"
#include "common/exception.h"

/*****************************************************************************************************************
 * * 私有辅助函数 (Private Helper Functions)
 * *****************************************************************************************************************/
// 【新增】实现 get_partition_index 函数
size_t LockManager::get_partition_index(const LockDataId& lock_data_id) {
    // 使用 C++ 标准库提供的 hash 函数，结合取模运算来确定分区
    return std::hash<LockDataId>{}(lock_data_id) % PARTITION_COUNT;
}

/**
 * @brief 检查请求的锁模式是否与队列中已授予的锁模式冲突
 * @param request_queue 锁请求队列
 * @param requested_mode 请求的锁模式
 * @return true 如果存在冲突
 * @return false 如果不存在冲突
 */
bool LockManager::check_conflict(LockManager::LockRequestQueue &request_queue, LockManager::LockMode requested_mode) {
    for (const auto &req : request_queue.request_queue_) {
        if (req.granted_) {
            switch (requested_mode) {
                case LockManager::LockMode::SHARED:
                    if (req.lock_mode_ == LockManager::LockMode::EXLUCSIVE ||
                        req.lock_mode_ == LockManager::LockMode::INTENTION_EXCLUSIVE ||
                        req.lock_mode_ == LockManager::LockMode::S_IX) {
                        return true;
                    }
                    break;
                case LockManager::LockMode::EXLUCSIVE:
                    return true;
                case LockManager::LockMode::INTENTION_SHARED:
                    if (req.lock_mode_ == LockManager::LockMode::EXLUCSIVE) {
                        return true;
                    }
                    break;
                case LockManager::LockMode::INTENTION_EXCLUSIVE:
                    if (req.lock_mode_ == LockManager::LockMode::SHARED ||
                        req.lock_mode_ == LockManager::LockMode::EXLUCSIVE ||
                        req.lock_mode_ == LockManager::LockMode::S_IX) {
                        return true;
                    }
                    break;
                case LockManager::LockMode::S_IX:
                    return true;
            }
        }
    }
    return false;
}

/**
 * @brief 检查请求的锁是否会导致死锁，并根据WAIT-DIE策略处理
 * @param txn 请求锁的事务
 * @param request_queue 锁请求队列
 * @return true 如果应该中止事务 (Die)
 * @return false 如果可以等待 (Wait)
 */
bool LockManager::apply_wait_die(Transaction* txn, LockManager::LockRequestQueue &request_queue) {
    for (const auto &req : request_queue.request_queue_) {
        if (req.granted_ && req.txn_id_ != txn->get_transaction_id()) {
            if (txn->get_transaction_id() > req.txn_id_) {
                return true; // Die
            }
        }
    }
    return false; // Wait
}

/**
 * @brief 模板函数，处理所有类型的加锁请求
 * @param txn 请求锁的事务
 * @param lock_data_id 要加锁的资源ID
 * @param lock_mode 请求的锁类型
 * @return true 如果成功获取锁
 */
bool LockManager::lock_template(Transaction* txn, LockDataId lock_data_id, LockManager::LockMode lock_mode) {
    // 【修改】根据 lock_data_id 计算出它所属的分区
    size_t partition_idx = get_partition_index(lock_data_id);

    // 【修改】只锁定该分区对应的锁，而不是全局锁
    std::unique_lock<std::mutex> lock(latches_[partition_idx]);

    // 【修改】从该分区对应的表中获取请求队列
    LockRequestQueue &request_queue = lock_tables_[partition_idx][lock_data_id];

    if (check_conflict(request_queue, lock_mode)) {
        if (apply_wait_die(txn, request_queue)) {
            txn->set_state(TransactionState::ABORTED);
            throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
        }
    }

    request_queue.request_queue_.emplace_back(txn->get_transaction_id(), lock_mode);
    auto &new_req = request_queue.request_queue_.back();

    request_queue.cv_.wait(lock, [&]() -> bool {
        if (!check_conflict(request_queue, lock_mode)) {
            new_req.granted_ = true;
            txn->get_lock_set()->insert(lock_data_id);
            return true;
        }
        return false;
    });

    return true;
}

/*****************************************************************************************************************
 * * 公共接口实现 (Public API Implementation)
 * *****************************************************************************************************************/

/**
 * @description: 申请行级共享锁
 * @return {bool} 加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {Rid&} rid 加锁的目标记录ID 记录所在的表的fd
 * @param {int} tab_fd
 */
bool LockManager::lock_shared_on_record(Transaction* txn, const Rid& rid, int tab_fd) {
    LockDataId lock_data_id(tab_fd, rid, LockDataType::RECORD);
    return lock_template(txn, lock_data_id, LockMode::SHARED);
    // return true;
}

/**
 * @description: 申请行级排他锁
 * @return {bool} 加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {Rid&} rid 加锁的目标记录ID
 * @param {int} tab_fd 记录所在的表的fd
 */
bool LockManager::lock_exclusive_on_record(Transaction* txn, const Rid& rid, int tab_fd) {
    LockDataId lock_data_id(tab_fd, rid, LockDataType::RECORD);
    return lock_template(txn, lock_data_id, LockMode::EXLUCSIVE);
    // return true;
}

/**
 * @description: 申请表级读锁
 * @return {bool} 返回加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {int} tab_fd 目标表的fd
 */
bool LockManager::lock_shared_on_table(Transaction* txn, int tab_fd) {
    LockDataId lock_data_id(tab_fd, LockDataType::TABLE);
    return lock_template(txn, lock_data_id, LockMode::SHARED);
    // return true;
}

/**
 * @description: 申请表级写锁
 * @return {bool} 返回加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {int} tab_fd 目标表的fd
 */
bool LockManager::lock_exclusive_on_table(Transaction* txn, int tab_fd) {
    LockDataId lock_data_id(tab_fd, LockDataType::TABLE);
    return lock_template(txn, lock_data_id, LockMode::EXLUCSIVE);
    // return true;
}

/**
 * @description: 申请表级意向读锁
 * @return {bool} 返回加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {int} tab_fd 目标表的fd
 */
bool LockManager::lock_IS_on_table(Transaction* txn, int tab_fd) {
    LockDataId lock_data_id(tab_fd, LockDataType::TABLE);
    return lock_template(txn, lock_data_id, LockMode::INTENTION_SHARED);
    // return true;
}

/**
 * @description: 申请表级意向写锁
 * @return {bool} 返回加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {int} tab_fd 目标表的fd
 */
bool LockManager::lock_IX_on_table(Transaction* txn, int tab_fd) {
    LockDataId lock_data_id(tab_fd, LockDataType::TABLE);
    return lock_template(txn, lock_data_id, LockMode::INTENTION_EXCLUSIVE);
    // return true;
}

/**
 * @description: 释放锁
 * @return {bool} 返回解锁是否成功
 * @param {Transaction*} txn 要释放锁的事务对象指针
 * @param {LockDataId} lock_data_id 要释放的锁ID
 */
bool LockManager::unlock(Transaction* txn, LockDataId lock_data_id) {
    // 【修改】根据 lock_data_id 计算出它所属的分区
    size_t partition_idx = get_partition_index(lock_data_id);

    // 【修改】只锁定该分区对应的锁
    std::unique_lock<std::mutex> lock(latches_[partition_idx]);
    
    // 【修改】从该分区对应的表中获取请求队列
    auto& partition_table = lock_tables_[partition_idx];
    if (partition_table.find(lock_data_id) == partition_table.end()) {
        return false; 
    }

    LockRequestQueue &request_queue = partition_table.at(lock_data_id);
    
    // 从队列中移除该事务的请求
    request_queue.request_queue_.remove_if(
        [&](const LockRequest &req) { return req.txn_id_ == txn->get_transaction_id(); });
    
    // 从事务的持有锁集合中移除
    txn->get_lock_set()->erase(lock_data_id);

    // 唤醒所有等待该资源的线程，让他们重新检查是否能获得锁
    request_queue.cv_.notify_all();
    
    return true;
}