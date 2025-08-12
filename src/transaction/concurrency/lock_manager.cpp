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

/**
 * @description: 申请行级排他锁
 * @return {bool} 加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {Rid&} rid 加锁的目标记录ID
 * @param {int} tab_fd 记录所在的表的fd
 */
bool LockManager::lock_exclusive_on_record(Transaction* txn, const Rid& rid, int tab_fd) {
    std::unique_lock<std::mutex> lock(latch_);

    // 创建锁数据ID
    LockDataId lock_data_id(tab_fd, rid, LockDataType::RECORD);

    // 检查事务状态
    if (txn->get_state() == TransactionState::SHRINKING) {
        throw TransactionAbortException(txn->get_transaction_id(), AbortReason::LOCK_ON_SHIRINKING);
    }

    // 检查事务是否已经持有该锁
    if (txn->has_lock(lock_data_id)) {
        return true;  // 已经持有锁
    }

    // 获取或创建锁请求队列
    auto& lock_request_queue = lock_table_[lock_data_id];

    // 检查是否可以立即获得锁
    bool can_grant = true;
    txn_id_t current_txn_id = txn->get_transaction_id();

    for (auto& request : lock_request_queue.request_queue_) {
        if (request.granted_ && request.lock_mode_ == LockMode::EXCLUSIVE) {
            // 已有排他锁，需要等待或abort
            if (current_txn_id < request.txn_id_) {
                // wait-die: 当前事务更老，等待
                can_grant = false;
                break;
            } else if (current_txn_id > request.txn_id_) {
                // wait-die: 当前事务更年轻，abort
                throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
            }
            // 如果事务ID相等，说明是同一个事务，应该已经在前面检查过了
        }
    }

    // 创建锁请求
    LockRequest lock_request(current_txn_id, LockMode::EXCLUSIVE);

    if (can_grant && lock_request_queue.request_queue_.empty()) {
        // 可以立即获得锁
        lock_request.granted_ = true;
        lock_request_queue.request_queue_.push_back(lock_request);
        lock_request_queue.group_lock_mode_ = GroupLockMode::X;
        txn->insert_lock(lock_data_id);

        // 实现两阶段锁协议：获得锁时，如果事务还未开始，则进入GROWING阶段
        if (txn->get_state() == TransactionState::DEFAULT) {
            txn->set_state(TransactionState::GROWING);
        }

        return true;
    } else {
        // 需要等待
        lock_request_queue.request_queue_.push_back(lock_request);

        while (!can_grant) {
            lock_request_queue.cv_.wait(lock);

            // 重新检查是否可以获得锁，并应用wait-die策略
            can_grant = true;
            for (auto& request : lock_request_queue.request_queue_) {
                if (request.granted_ && request.lock_mode_ == LockMode::EXCLUSIVE && request.txn_id_ != current_txn_id) {
                    // 已有其他事务的排他锁，需要等待或abort
                    if (current_txn_id < request.txn_id_) {
                        // wait-die: 当前事务更老，等待
                        can_grant = false;
                        break;
                    } else {
                        // wait-die: 当前事务更年轻，abort
                        throw TransactionAbortException(current_txn_id, AbortReason::DEADLOCK_PREVENTION);
                    }
                }
            }
        }

        // 找到当前事务的请求并授予锁
        for (auto& request : lock_request_queue.request_queue_) {
            if (request.txn_id_ == current_txn_id && request.lock_mode_ == LockMode::EXCLUSIVE) {
                request.granted_ = true;
                lock_request_queue.group_lock_mode_ = GroupLockMode::X;
                txn->insert_lock(lock_data_id);

                // 实现两阶段锁协议：获得锁时，如果事务还未开始，则进入GROWING阶段
                if (txn->get_state() == TransactionState::DEFAULT) {
                    txn->set_state(TransactionState::GROWING);
                }

                break;
            }
        }

        return true;
    }
}
/**
 * @description: 申请表级意向写锁
 * @return {bool} 返回加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {int} tab_fd 目标表的fd
 */
bool LockManager::lock_intention_exclusive_on_table(Transaction* txn, int tab_fd) {
    std::unique_lock<std::mutex> lock(latch_);

    // 创建锁数据ID
    LockDataId lock_data_id(tab_fd, LockDataType::TABLE);

    // 检查事务状态
    if (txn->get_state() == TransactionState::SHRINKING) {
        throw TransactionAbortException(txn->get_transaction_id(), AbortReason::LOCK_ON_SHIRINKING);
    }

    // 检查事务是否已经持有该锁
    if (txn->has_lock(lock_data_id)) {
        return true;  // 已经持有锁
    }

    // 获取或创建锁请求队列
    auto& lock_request_queue = lock_table_[lock_data_id];

    // 检查是否可以立即获得锁
    bool can_grant = true;
    txn_id_t current_txn_id = txn->get_transaction_id();

    for (auto& request : lock_request_queue.request_queue_) {
        if (request.granted_ && request.txn_id_ != current_txn_id) {
            // IX锁与其他锁的兼容性检查
            if (request.lock_mode_ == LockMode::EXCLUSIVE) {
                // IX锁与X锁不兼容
                if (current_txn_id < request.txn_id_) {
                    // wait-die: 当前事务更老，等待
                    can_grant = false;
                    break;
                } else {
                    // wait-die: 当前事务更年轻，abort
                    throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
                }
            }
            // IX锁与IX锁兼容，可以继续
        }
    }

    // 创建锁请求
    LockRequest lock_request(current_txn_id, LockMode::INTENTION_EXCLUSIVE);

    if (can_grant) {
        // 可以立即获得锁
        lock_request.granted_ = true;
        lock_request_queue.request_queue_.push_back(lock_request);

        // 更新组锁模式
        if (lock_request_queue.group_lock_mode_ == GroupLockMode::NON_LOCK) {
            lock_request_queue.group_lock_mode_ = GroupLockMode::IX;
        }

        txn->insert_lock(lock_data_id);

        // 实现两阶段锁协议：获得锁时，如果事务还未开始，则进入GROWING阶段
        if (txn->get_state() == TransactionState::DEFAULT) {
            txn->set_state(TransactionState::GROWING);
        }

        return true;
    } else {
        // 需要等待
        lock_request_queue.request_queue_.push_back(lock_request);

        while (!can_grant) {
            lock_request_queue.cv_.wait(lock);

            // 重新检查是否可以获得锁，并应用wait-die策略
            can_grant = true;
            for (auto& request : lock_request_queue.request_queue_) {
                if (request.granted_ && request.txn_id_ != current_txn_id) {
                    // IX锁与其他锁的兼容性检查
                    if (request.lock_mode_ == LockMode::EXCLUSIVE) {
                        // IX锁与X锁不兼容
                        if (current_txn_id < request.txn_id_) {
                            // wait-die: 当前事务更老，等待
                            can_grant = false;
                            break;
                        } else {
                            // wait-die: 当前事务更年轻，abort
                            throw TransactionAbortException(current_txn_id, AbortReason::DEADLOCK_PREVENTION);
                        }
                    }
                    // IX锁与IX锁兼容，可以继续
                }
            }
        }

        // 找到当前事务的请求并授予锁
        for (auto& request : lock_request_queue.request_queue_) {
            if (request.txn_id_ == current_txn_id && request.lock_mode_ == LockMode::INTENTION_EXCLUSIVE) {
                request.granted_ = true;

                // 更新组锁模式
                if (lock_request_queue.group_lock_mode_ == GroupLockMode::NON_LOCK) {
                    lock_request_queue.group_lock_mode_ = GroupLockMode::IX;
                }

                txn->insert_lock(lock_data_id);

                // 实现两阶段锁协议：获得锁时，如果事务还未开始，则进入GROWING阶段
                if (txn->get_state() == TransactionState::DEFAULT) {
                    txn->set_state(TransactionState::GROWING);
                }

                break;
            }
        }

        return true;
    }
}

/**
 * @description: 释放锁
 * @return {bool} 返回解锁是否成功
 * @param {Transaction*} txn 要释放锁的事务对象指针
 * @param {LockDataId} lock_data_id 要释放的锁ID
 */
bool LockManager::unlock(Transaction* txn, LockDataId lock_data_id) {
    std::unique_lock<std::mutex> lock(latch_);

    txn_id_t txn_id = txn->get_transaction_id();

    // 修复：确保锁释放过程的原子性
    // 检查事务是否持有该锁
    if (!txn->has_lock(lock_data_id)) {
        return false;  // 事务没有持有该锁
    }

    // 从锁表中找到对应的锁请求队列
    auto it = lock_table_.find(lock_data_id);
    if (it == lock_table_.end()) {
        return false;  // 锁不存在
    }

    auto& lock_request_queue = it->second;
    auto& request_queue = lock_request_queue.request_queue_;
    
    // 修复：原子性地执行锁释放操作
    bool lock_found = false;
    LockMode released_lock_mode;
    
    // 从请求队列中移除该事务的锁请求
    for (auto req_it = request_queue.begin(); req_it != request_queue.end(); ++req_it) {
        if (req_it->txn_id_ == txn_id && req_it->granted_) {
            released_lock_mode = req_it->lock_mode_;
            request_queue.erase(req_it);
            lock_found = true;
            break;
        }
    }
    
    if (!lock_found) {
        return false;  // 未找到对应的锁请求
    }

    // 从事务的锁集合中移除
    bool erased = txn->erase_lock(lock_data_id);
    assert(erased && "Failed to erase LockDataId from lock_set (hash collision or invalid id)");
    
    // 实现两阶段锁协议：第一次释放锁时，事务进入SHRINKING阶段
    if (txn->get_state() == TransactionState::GROWING) {
        txn->set_state(TransactionState::SHRINKING);
    }

    // 原子性地更新组锁模式
    lock_request_queue.group_lock_mode_ = GroupLockMode::NON_LOCK;
    for (auto& request : request_queue) {
        if (request.granted_) {
            switch (request.lock_mode_) {
                case LockMode::EXCLUSIVE:
                    lock_request_queue.group_lock_mode_ = GroupLockMode::X;
                    break;
                case LockMode::INTENTION_EXCLUSIVE:
                    if (lock_request_queue.group_lock_mode_ == GroupLockMode::NON_LOCK) {
                        lock_request_queue.group_lock_mode_ = GroupLockMode::IX;
                    }
                    break;
            }
        }
    }

    // 如果队列为空，从锁表中移除
    if (request_queue.empty()) {
        lock_table_.erase(it);
    } else {
        // 唤醒等待的事务
        lock_request_queue.cv_.notify_all();
    }

    return true;
}