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
                if (request.granted_ && request.lock_mode_ == LockMode::EXCLUSIVE) {
                    // 已有排他锁，需要等待或abort
                    if (current_txn_id < request.txn_id_) {
                        // wait-die: 当前事务更老，等待
                        can_grant = false;
                        break;
                    } else if (current_txn_id > request.txn_id_) {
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
        if (request.granted_) {
            // IX锁与其他锁的兼容性检查
            if (request.lock_mode_ == LockMode::EXCLUSIVE) {
                // IX锁与X、S、SIX锁不兼容
                if (current_txn_id < request.txn_id_) {
                    // wait-die: 当前事务更老，等待
                    can_grant = false;
                    break;
                } else {
                    // wait-die: 当前事务更年轻，abort
                    throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
                }
            }
            // IX锁与IS、IX锁兼容，可以继续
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
                if (request.granted_) {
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
 * @description: 申请表级排他锁
 * @return {bool} 返回加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {int} tab_fd 目标表的fd
 */
bool LockManager::lock_exclusive_on_table(Transaction* txn, int tab_fd) {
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

    // 表级排他锁与任何其他锁都不兼容
    for (auto& request : lock_request_queue.request_queue_) {
        if (request.granted_) {
            // 已有任何类型的锁，都需要等待或abort
            if (current_txn_id < request.txn_id_) {
                // wait-die: 当前事务更老，等待
                can_grant = false;
                break;
            } else {
                // wait-die: 当前事务更年轻，abort
                throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
            }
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
                if (request.granted_) {
                    // 已有任何类型的锁，都需要等待或abort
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

bool LockManager::unlock(Transaction* txn, LockDataId lock_data_id) {
    std::unique_lock<std::mutex> lock(latch_);

    // 检查事务是否持有该锁
    if (!txn->has_lock(lock_data_id)) {
        return true;  // 没有持有锁，直接返回
    }

    // 获取锁请求队列
    auto& lock_request_queue = lock_table_.at(lock_data_id);

    // 找到并移除当前事务的锁请求
    auto it = lock_request_queue.request_queue_.begin();
    while (it != lock_request_queue.request_queue_.end()) {
        if (it->txn_id_ == txn->get_transaction_id()) {
            it = lock_request_queue.request_queue_.erase(it);
            break;
        }
        ++it;
    }

    // 更新组锁模式
    if (lock_request_queue.request_queue_.empty()) {
        lock_request_queue.group_lock_mode_ = GroupLockMode::NON_LOCK;
    } else {
        bool has_exclusive = false;
        bool has_intention_exclusive = false;

        for (const auto& request : lock_request_queue.request_queue_) {
            if (request.granted_) {
                if (request.lock_mode_ == LockMode::EXCLUSIVE) {
                    has_exclusive = true;
                } else if (request.lock_mode_ == LockMode::INTENTION_EXCLUSIVE) {
                    has_intention_exclusive = true;
                }
            }
        }

        if (has_exclusive) {
            lock_request_queue.group_lock_mode_ = GroupLockMode::X;
        } else if (has_intention_exclusive) {
            lock_request_queue.group_lock_mode_ = GroupLockMode::IX;
        } else {
            lock_request_queue.group_lock_mode_ = GroupLockMode::NON_LOCK;
        }
    }

    // 从事务的锁集合中移除该锁
    txn->erase_lock(lock_data_id);

    // 实现两阶段锁协议：释放锁时，事务进入SHRINKING阶段
    if (txn->get_state() == TransactionState::GROWING) {
        txn->set_state(TransactionState::SHRINKING);
    }

    // 唤醒等待的事务
    lock_request_queue.cv_.notify_all();

    return true;
}