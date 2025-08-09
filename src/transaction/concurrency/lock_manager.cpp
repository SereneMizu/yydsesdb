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
 * @description: 申请行级共享锁
 * @return {bool} 加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {Rid&} rid 加锁的目标记录ID 记录所在的表的fd
 * @param {int} tab_fd
 */
bool LockManager::lock_shared_on_record(Transaction* txn, const Rid& rid, int tab_fd) {
    // 创建锁数据ID
    LockDataId lock_data_id(tab_fd, rid, LockDataType::RECORD);

    // 获取全局锁表的锁
    std::unique_lock<std::mutex> lock(latch_);

    // 检查事务是否已经持有该记录的锁
    auto lock_set = txn->get_lock_set();
    if (lock_set->find(lock_data_id) != lock_set->end()) {
        // 事务已经持有该记录的锁，直接返回成功
        return true;
    }

    // 获取或创建该记录的锁请求队列
    auto& lock_request_queue = lock_table_[lock_data_id];

    // 检查是否可以立即获得锁
    // 共享锁与共享锁兼容，与排他锁不兼容
    bool can_grant = false;
    if (lock_request_queue.group_lock_mode_ == GroupLockMode::NON_LOCK ||
        lock_request_queue.group_lock_mode_ == GroupLockMode::S) {
        can_grant = true;
    }

    // 创建锁请求
    LockRequest lock_request(txn->get_transaction_id(), LockMode::SHARED);

    if (can_grant && lock_request_queue.request_queue_.empty()) {
        // 可以立即获得锁
        lock_request.granted_ = true;
        lock_request_queue.request_queue_.push_back(lock_request);

        // 更新队列的锁模式
        if (lock_request_queue.group_lock_mode_ == GroupLockMode::NON_LOCK) {
            lock_request_queue.group_lock_mode_ = GroupLockMode::S;
        }

        // 将锁添加到事务的锁集合中
        lock_set->insert(lock_data_id);

        return true;
    } else {
        // 不能立即获得锁，采用wait-die策略
        // 检查是否有冲突的锁持有者
        for (const auto& request : lock_request_queue.request_queue_) {
            if (request.granted_ && request.lock_mode_ == LockMode::EXCLUSIVE) {
                // 找到持有排他锁的事务，比较时间戳
                if (txn->get_transaction_id() > request.txn_id_) {
                    // 当前事务更新，应该被中止
                    throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
                }
                // 当前事务更老，等待
                break;
            }
        }
        
        // 将请求加入等待队列
        lock_request_queue.request_queue_.push_back(lock_request);
        
        try {
            // 等待锁被授予
            lock_request_queue.cv_.wait(lock, [&]() {
                // 检查当前请求是否已被授予
                for (auto& req : lock_request_queue.request_queue_) {
                    if (req.txn_id_ == txn->get_transaction_id() && req.granted_) {
                        return true;
                    }
                }
                return false;
            });
            
            // 将锁添加到事务的锁集合中
            lock_set->insert(lock_data_id);
        } catch (...) {
            // 如果等待过程中发生异常，需要清理等待队列中的请求
            auto& request_queue = lock_request_queue.request_queue_;
            auto request_it = std::find_if(request_queue.begin(), request_queue.end(),
                                           [txn](const LockRequest& request) {
                                               return request.txn_id_ == txn->get_transaction_id();
                                           });
            if (request_it != request_queue.end()) {
                request_queue.erase(request_it);
            }
            throw; // 重新抛出异常
        }
        
        return true;
    }
}

/**
 * @description: 尝试授予等待队列中的锁请求
 * @param {LockRequestQueue&} lock_request_queue 锁请求队列的引用
 */
void LockManager::grant_waiting_requests(LockRequestQueue& lock_request_queue) {
    auto& request_queue = lock_request_queue.request_queue_;
    
    // 收集可以授予的请求
    std::vector<std::reference_wrapper<LockRequest>> granted_requests;
    GroupLockMode current_mode = lock_request_queue.group_lock_mode_;
    
    // 遍历等待队列，尝试授予锁
    for (auto& request : request_queue) {
        if (!request.granted_) {
            bool can_grant = false;
            
            if (request.lock_mode_ == LockMode::SHARED) {
                // 共享锁：与IS、IX、S兼容，与X不兼容
                if (current_mode == GroupLockMode::NON_LOCK ||
                    current_mode == GroupLockMode::IS ||
                    current_mode == GroupLockMode::IX ||
                    current_mode == GroupLockMode::S) {
                    can_grant = true;
                }
            } else if (request.lock_mode_ == LockMode::EXCLUSIVE) {
                // 排他锁：只有在没有其他锁时才能授予
                if (current_mode == GroupLockMode::NON_LOCK) {
                    can_grant = true;
                }
            } else if (request.lock_mode_ == LockMode::INTENTION_SHARED) {
                // 意向共享锁：与IS、IX、S兼容，与X不兼容
                if (current_mode == GroupLockMode::NON_LOCK ||
                    current_mode == GroupLockMode::IS ||
                    current_mode == GroupLockMode::IX ||
                    current_mode == GroupLockMode::S) {
                    can_grant = true;
                }
            } else if (request.lock_mode_ == LockMode::INTENTION_EXCLUSIVE) {
                // 意向排他锁：与IS、IX兼容，与S、X不兼容
                if (current_mode == GroupLockMode::NON_LOCK ||
                    current_mode == GroupLockMode::IS ||
                    current_mode == GroupLockMode::IX) {
                    can_grant = true;
                }
            }
            
            if (can_grant) {
                // 标记为可授予
                granted_requests.push_back(std::ref(request));
                
                // 更新当前模式以便后续判断
                if (request.lock_mode_ == LockMode::SHARED) {
                    if (current_mode == GroupLockMode::NON_LOCK) {
                        current_mode = GroupLockMode::S;
                    } else if (current_mode == GroupLockMode::IS) {
                        current_mode = GroupLockMode::S;
                    }
                } else if (request.lock_mode_ == LockMode::EXCLUSIVE) {
                    current_mode = GroupLockMode::X;
                    // 排他锁授予后，停止处理后续请求
                    break;
                } else if (request.lock_mode_ == LockMode::INTENTION_SHARED) {
                    if (current_mode == GroupLockMode::NON_LOCK) {
                        current_mode = GroupLockMode::IS;
                    }
                    // IS与IX、S组合时保持原有模式
                } else if (request.lock_mode_ == LockMode::INTENTION_EXCLUSIVE) {
                    if (current_mode == GroupLockMode::NON_LOCK) {
                        current_mode = GroupLockMode::IX;
                    } else if (current_mode == GroupLockMode::IS) {
                        current_mode = GroupLockMode::IX;
                    }
                }
            } else {
                // 无法授予当前请求，停止处理后续请求
                break;
            }
        }
    }
    
    // 统一授予所有可以授予的锁
    for (auto& request_ref : granted_requests) {
        request_ref.get().granted_ = true;
    }
    
    // 更新队列的锁模式
    lock_request_queue.group_lock_mode_ = current_mode;
}

/**
 * @description: 申请行级排他锁
 * @return {bool} 加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {Rid&} rid 加锁的目标记录ID
 * @param {int} tab_fd 记录所在的表的fd
 */
bool LockManager::lock_exclusive_on_record(Transaction* txn, const Rid& rid, int tab_fd) {
    // 创建锁数据ID
    LockDataId lock_data_id(tab_fd, rid, LockDataType::RECORD);

    // 获取全局锁表的锁
    std::unique_lock<std::mutex> lock(latch_);

    // 检查事务是否已经持有该记录的锁
    auto lock_set = txn->get_lock_set();
    if (lock_set->find(lock_data_id) != lock_set->end()) {
        // 事务已经持有该记录的锁，直接返回成功
        return true;
    }

    // 获取或创建该记录的锁请求队列
    auto& lock_request_queue = lock_table_[lock_data_id];

    // 检查是否可以立即获得锁
    // 排他锁与所有其他锁都不兼容，只有在没有其他锁的情况下才能获得
    bool can_grant = false;
    if (lock_request_queue.group_lock_mode_ == GroupLockMode::NON_LOCK) {
        can_grant = true;
    }

    // 创建锁请求
    LockRequest lock_request(txn->get_transaction_id(), LockMode::EXCLUSIVE);

    if (can_grant && lock_request_queue.request_queue_.empty()) {
        // 可以立即获得锁
        lock_request.granted_ = true;
        lock_request_queue.request_queue_.push_back(lock_request);

        // 更新队列的锁模式为排他锁
        lock_request_queue.group_lock_mode_ = GroupLockMode::X;

        // 将锁添加到事务的锁集合中
        lock_set->insert(lock_data_id);

        return true;
    } else {
        // 不能立即获得锁，采用wait-die策略
        // 检查是否有冲突的锁持有者
        for (const auto& request : lock_request_queue.request_queue_) {
            if (request.granted_) {
                // 找到持有锁的事务，比较时间戳
                if (txn->get_transaction_id() > request.txn_id_) {
                    // 当前事务更新，应该被中止
                    throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
                }
                // 当前事务更老，等待
                break;
            }
        }
        
        // 将请求加入等待队列
        lock_request_queue.request_queue_.push_back(lock_request);
        
        try {
            // 等待锁被授予
            lock_request_queue.cv_.wait(lock, [&]() {
                // 检查当前请求是否已被授予
                for (auto& req : lock_request_queue.request_queue_) {
                    if (req.txn_id_ == txn->get_transaction_id() && req.granted_) {
                        return true;
                    }
                }
                return false;
            });
            
            // 将锁添加到事务的锁集合中
            lock_set->insert(lock_data_id);
        } catch (...) {
            // 如果等待过程中发生异常，需要清理等待队列中的请求
            auto& request_queue = lock_request_queue.request_queue_;
            auto request_it = std::find_if(request_queue.begin(), request_queue.end(),
                                           [txn](const LockRequest& request) {
                                               return request.txn_id_ == txn->get_transaction_id();
                                           });
            if (request_it != request_queue.end()) {
                request_queue.erase(request_it);
            }
            throw; // 重新抛出异常
        }
        
        return true;
    }
}

/**
 * @description: 申请表级读锁
 * @return {bool} 返回加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {int} tab_fd 目标表的fd
 */
bool LockManager::lock_shared_on_table(Transaction* txn, int tab_fd) {
    // 创建锁数据ID
    LockDataId lock_data_id(tab_fd, LockDataType::TABLE);

    // 获取全局锁表的锁
    std::unique_lock<std::mutex> lock(latch_);

    // 检查事务是否已经持有该表的锁
    auto lock_set = txn->get_lock_set();
    if (lock_set->find(lock_data_id) != lock_set->end()) {
        // 事务已经持有该表的锁，直接返回成功
        return true;
    }

    // 获取或创建该表的锁请求队列
    auto& lock_request_queue = lock_table_[lock_data_id];

    // 检查是否可以立即获得锁
    // 共享锁与共享锁兼容，与排他锁不兼容
    bool can_grant = false;
    if (lock_request_queue.group_lock_mode_ == GroupLockMode::NON_LOCK ||
        lock_request_queue.group_lock_mode_ == GroupLockMode::S) {
        can_grant = true;
    }

    // 创建锁请求
    LockRequest lock_request(txn->get_transaction_id(), LockMode::SHARED);

    if (can_grant && lock_request_queue.request_queue_.empty()) {
        // 可以立即获得锁
        lock_request.granted_ = true;
        lock_request_queue.request_queue_.push_back(lock_request);

        // 更新队列的锁模式
        if (lock_request_queue.group_lock_mode_ == GroupLockMode::NON_LOCK) {
            lock_request_queue.group_lock_mode_ = GroupLockMode::S;
        }

        // 将锁添加到事务的锁集合中
        lock_set->insert(lock_data_id);

        return true;
    } else {
        // 不能立即获得锁，采用wait-die策略
        // 检查是否有冲突的锁持有者
        for (const auto& request : lock_request_queue.request_queue_) {
            if (request.granted_ && request.lock_mode_ == LockMode::EXCLUSIVE) {
                // 找到持有排他锁的事务，比较时间戳
                // 需要通过事务管理器获取持有锁的事务对象
                // 这里简化处理：如果当前事务ID更大（更新），则中止当前事务
                if (txn->get_transaction_id() > request.txn_id_) {
                    // 当前事务更新，应该被中止
                    throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
                }
                // 当前事务更老，等待
                break;
            }
        }
        
        // 将请求加入等待队列
        lock_request_queue.request_queue_.push_back(lock_request);
        
        try {
            // 等待锁被授予
            lock_request_queue.cv_.wait(lock, [&]() {
                // 检查当前请求是否已被授予
                for (auto& req : lock_request_queue.request_queue_) {
                    if (req.txn_id_ == txn->get_transaction_id() && req.granted_) {
                        return true;
                    }
                }
                return false;
            });
            
            // 将锁添加到事务的锁集合中
            lock_set->insert(lock_data_id);
        } catch (...) {
            // 如果等待过程中发生异常，需要清理等待队列中的请求
            auto& request_queue = lock_request_queue.request_queue_;
            auto request_it = std::find_if(request_queue.begin(), request_queue.end(),
                                           [txn](const LockRequest& request) {
                                               return request.txn_id_ == txn->get_transaction_id();
                                           });
            if (request_it != request_queue.end()) {
                request_queue.erase(request_it);
            }
            throw; // 重新抛出异常
        }
        
        return true;
    }
}

/**
 * @description: 申请表级写锁
 * @return {bool} 返回加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {int} tab_fd 目标表的fd
 */
bool LockManager::lock_exclusive_on_table(Transaction* txn, int tab_fd) {
    // 创建锁数据ID
    LockDataId lock_data_id(tab_fd, LockDataType::TABLE);

    // 获取全局锁表的锁
    std::unique_lock<std::mutex> lock(latch_);

    // 检查事务是否已经持有该表的锁
    auto lock_set = txn->get_lock_set();
    if (lock_set->find(lock_data_id) != lock_set->end()) {
        // 事务已经持有该表的锁，直接返回成功
        return true;
    }

    // 获取或创建该表的锁请求队列
    auto& lock_request_queue = lock_table_[lock_data_id];

    // 检查是否可以立即获得锁
    // 排他锁与所有其他锁都不兼容，只有在没有其他锁的情况下才能获得
    bool can_grant = false;
    if (lock_request_queue.group_lock_mode_ == GroupLockMode::NON_LOCK) {
        can_grant = true;
    }

    // 创建锁请求
    LockRequest lock_request(txn->get_transaction_id(), LockMode::EXCLUSIVE);

    if (can_grant && lock_request_queue.request_queue_.empty()) {
        // 可以立即获得锁
        lock_request.granted_ = true;
        lock_request_queue.request_queue_.push_back(lock_request);

        // 更新队列的锁模式为排他锁
        lock_request_queue.group_lock_mode_ = GroupLockMode::X;

        // 将锁添加到事务的锁集合中
        lock_set->insert(lock_data_id);

        return true;
    } else {
        // 不能立即获得锁，采用wait-die策略
        // 检查是否有冲突的锁持有者
        for (const auto& request : lock_request_queue.request_queue_) {
            if (request.granted_) {
                // 找到持有锁的事务，比较时间戳
                // 这里简化处理：如果当前事务ID更大（更新），则中止当前事务
                if (txn->get_transaction_id() > request.txn_id_) {
                    // 当前事务更新，应该被中止
                    throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
                }
                // 当前事务更老，等待
                break;
            }
        }
        
        // 将请求加入等待队列
        lock_request_queue.request_queue_.push_back(lock_request);
        
        try {
            // 等待锁被授予
            lock_request_queue.cv_.wait(lock, [&]() {
                // 检查当前请求是否已被授予
                for (auto& req : lock_request_queue.request_queue_) {
                    if (req.txn_id_ == txn->get_transaction_id() && req.granted_) {
                        return true;
                    }
                }
                return false;
            });
            
            // 将锁添加到事务的锁集合中
            lock_set->insert(lock_data_id);
        } catch (...) {
            // 如果等待过程中发生异常，需要清理等待队列中的请求
            auto& request_queue = lock_request_queue.request_queue_;
            auto request_it = std::find_if(request_queue.begin(), request_queue.end(),
                                           [txn](const LockRequest& request) {
                                               return request.txn_id_ == txn->get_transaction_id();
                                           });
            if (request_it != request_queue.end()) {
                request_queue.erase(request_it);
            }
            throw; // 重新抛出异常
        }
        
        return true;
    }
}

/**
 * @description: 申请表级意向读锁
 * @return {bool} 返回加锁是否成功
 * @param {Transaction*} txn 要申请锁的事务对象指针
 * @param {int} tab_fd 目标表的fd
 */
bool LockManager::lock_IS_on_table(Transaction* txn, int tab_fd) {
    // 创建锁数据ID
    LockDataId lock_data_id(tab_fd, LockDataType::TABLE);

    // 获取全局锁表的锁
    std::unique_lock<std::mutex> lock(latch_);

    // 检查事务是否已经持有该表的锁
    auto lock_set = txn->get_lock_set();
    if (lock_set->find(lock_data_id) != lock_set->end()) {
        // 事务已经持有该表的锁，直接返回成功
        return true;
    }

    // 获取或创建该表的锁请求队列
    auto& lock_request_queue = lock_table_[lock_data_id];

    // 检查是否可以立即获得锁
    // 意向共享锁与IS、IX、S兼容，与X不兼容
    bool can_grant = false;
    if (lock_request_queue.group_lock_mode_ == GroupLockMode::NON_LOCK ||
        lock_request_queue.group_lock_mode_ == GroupLockMode::IS ||
        lock_request_queue.group_lock_mode_ == GroupLockMode::IX ||
        lock_request_queue.group_lock_mode_ == GroupLockMode::S) {
        can_grant = true;
    }

    // 创建锁请求
    LockRequest lock_request(txn->get_transaction_id(), LockMode::INTENTION_SHARED);

    if (can_grant && lock_request_queue.request_queue_.empty()) {
        // 可以立即获得锁
        lock_request.granted_ = true;
        lock_request_queue.request_queue_.push_back(lock_request);

        // 更新队列的锁模式
        if (lock_request_queue.group_lock_mode_ == GroupLockMode::NON_LOCK) {
            lock_request_queue.group_lock_mode_ = GroupLockMode::IS;
        } else if (lock_request_queue.group_lock_mode_ == GroupLockMode::IX) {
            // IS + IX = IX (保持更强的锁模式)
            lock_request_queue.group_lock_mode_ = GroupLockMode::IX;
        } else if (lock_request_queue.group_lock_mode_ == GroupLockMode::S) {
            // IS + S = S (保持更强的锁模式)
            lock_request_queue.group_lock_mode_ = GroupLockMode::S;
        }

        // 将锁添加到事务的锁集合中
        lock_set->insert(lock_data_id);

        return true;
    } else {
        // 不能立即获得锁，采用wait-die策略
        // 检查是否有冲突的锁持有者
        for (const auto& request : lock_request_queue.request_queue_) {
            if (request.granted_ && request.lock_mode_ == LockMode::EXCLUSIVE) {
                // 找到持有排他锁的事务，比较时间戳
                if (txn->get_transaction_id() > request.txn_id_) {
                    // 当前事务更新，应该被中止
                    throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
                }
                // 当前事务更老，等待
                break;
            }
        }
        
        // 将请求加入等待队列
        lock_request_queue.request_queue_.push_back(lock_request);
        
        try {
            // 等待锁被授予
            lock_request_queue.cv_.wait(lock, [&]() {
                // 检查当前请求是否已被授予
                for (auto& req : lock_request_queue.request_queue_) {
                    if (req.txn_id_ == txn->get_transaction_id() && req.granted_) {
                        return true;
                    }
                }
                return false;
            });
            
            // 将锁添加到事务的锁集合中
            lock_set->insert(lock_data_id);
        } catch (...) {
            // 如果等待过程中发生异常，需要清理等待队列中的请求
            auto& request_queue = lock_request_queue.request_queue_;
            auto request_it = std::find_if(request_queue.begin(), request_queue.end(),
                                           [txn](const LockRequest& request) {
                                               return request.txn_id_ == txn->get_transaction_id();
                                           });
            if (request_it != request_queue.end()) {
                request_queue.erase(request_it);
            }
            throw; // 重新抛出异常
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
bool LockManager::lock_IX_on_table(Transaction* txn, int tab_fd) {
    // 创建锁数据ID
    LockDataId lock_data_id(tab_fd, LockDataType::TABLE);

    // 获取全局锁表的锁
    std::unique_lock<std::mutex> lock(latch_);

    // 检查事务是否已经持有该表的锁
    auto lock_set = txn->get_lock_set();
    if (lock_set->find(lock_data_id) != lock_set->end()) {
        // 事务已经持有该表的锁，直接返回成功
        return true;
    }

    // 获取或创建该表的锁请求队列
    auto& lock_request_queue = lock_table_[lock_data_id];

    // 检查是否可以立即获得锁
    // 意向排他锁与IS、IX兼容，与S、X不兼容
    bool can_grant = false;
    if (lock_request_queue.group_lock_mode_ == GroupLockMode::NON_LOCK ||
        lock_request_queue.group_lock_mode_ == GroupLockMode::IS ||
        lock_request_queue.group_lock_mode_ == GroupLockMode::IX) {
        can_grant = true;
    }

    // 创建锁请求
    LockRequest lock_request(txn->get_transaction_id(), LockMode::INTENTION_EXCLUSIVE);

    if (can_grant && lock_request_queue.request_queue_.empty()) {
        // 可以立即获得锁
        lock_request.granted_ = true;
        lock_request_queue.request_queue_.push_back(lock_request);

        // 更新队列的锁模式
        if (lock_request_queue.group_lock_mode_ == GroupLockMode::NON_LOCK ||
            lock_request_queue.group_lock_mode_ == GroupLockMode::IS) {
            lock_request_queue.group_lock_mode_ = GroupLockMode::IX;
        }
        // 如果已经是IX，保持IX不变

        // 将锁添加到事务的锁集合中
        lock_set->insert(lock_data_id);

        return true;
    } else {
        // 不能立即获得锁，采用wait-die策略
        // 检查是否有冲突的锁持有者
        for (const auto& request : lock_request_queue.request_queue_) {
            if (request.granted_ && (request.lock_mode_ == LockMode::SHARED || request.lock_mode_ == LockMode::EXCLUSIVE)) {
                // 找到持有冲突锁的事务，比较时间戳
                if (txn->get_transaction_id() > request.txn_id_) {
                    // 当前事务更新，应该被中止
                    throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
                }
                // 当前事务更老，等待
                break;
            }
        }
        
        // 将请求加入等待队列
        lock_request_queue.request_queue_.push_back(lock_request);
        
        try {
            // 等待锁被授予
            lock_request_queue.cv_.wait(lock, [&]() {
                // 检查当前请求是否已被授予
                for (auto& req : lock_request_queue.request_queue_) {
                    if (req.txn_id_ == txn->get_transaction_id() && req.granted_) {
                        return true;
                    }
                }
                return false;
            });
            
            // 将锁添加到事务的锁集合中
            lock_set->insert(lock_data_id);
        } catch (...) {
            // 如果等待过程中发生异常，需要清理等待队列中的请求
            auto& request_queue = lock_request_queue.request_queue_;
            auto request_it = std::find_if(request_queue.begin(), request_queue.end(),
                                           [txn](const LockRequest& request) {
                                               return request.txn_id_ == txn->get_transaction_id();
                                           });
            if (request_it != request_queue.end()) {
                request_queue.erase(request_it);
            }
            throw; // 重新抛出异常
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
    // 获取全局锁表的锁
    std::unique_lock<std::mutex> lock(latch_);

    // 检查事务是否持有该锁
    auto lock_set = txn->get_lock_set();
    if (lock_set->find(lock_data_id) == lock_set->end()) {
        // 事务没有持有该锁，返回失败
        return false;
    }

    // 从事务的锁集合中移除该锁
    lock_set->erase(lock_data_id);

    // 查找锁请求队列
    auto it = lock_table_.find(lock_data_id);
    if (it == lock_table_.end()) {
        // 锁请求队列不存在，这种情况不应该发生
        return false;
    }

    auto& lock_request_queue = it->second;

    // 从锁请求队列中找到并移除该事务的锁请求
    auto& request_queue = lock_request_queue.request_queue_;
    auto request_it = std::find_if(request_queue.begin(), request_queue.end(),
                                   [txn](const LockRequest& request) {
                                       return request.txn_id_ == txn->get_transaction_id();
                                   });

    if (request_it == request_queue.end()) {
        // 没有找到对应的锁请求，这种情况不应该发生
        return false;
    }

    // 移除锁请求
    request_queue.erase(request_it);

    // 更新队列的锁模式并尝试授予等待的锁
    if (request_queue.empty()) {
        // 队列为空，重置锁模式
        lock_request_queue.group_lock_mode_ = GroupLockMode::NON_LOCK;
        // 可以选择从锁表中移除该条目以节省内存
        lock_table_.erase(it);
    } else {
        // 重新计算队列的锁模式
        GroupLockMode new_mode = GroupLockMode::NON_LOCK;
        for (const auto& request : request_queue) {
            if (request.granted_) {
                GroupLockMode request_mode;
                switch (request.lock_mode_) {
                    case LockMode::SHARED:
                        request_mode = GroupLockMode::S;
                        break;
                    case LockMode::EXCLUSIVE:
                        request_mode = GroupLockMode::X;
                        break;
                    case LockMode::INTENTION_SHARED:
                        request_mode = GroupLockMode::IS;
                        break;
                    case LockMode::INTENTION_EXCLUSIVE:
                        request_mode = GroupLockMode::IX;
                        break;
                    default:
                        continue;
                }

                // 选择更强的锁模式
                if (new_mode == GroupLockMode::NON_LOCK) {
                    new_mode = request_mode;
                } else if (request_mode == GroupLockMode::X || new_mode == GroupLockMode::X) {
                    new_mode = GroupLockMode::X;
                } else if (request_mode == GroupLockMode::S || new_mode == GroupLockMode::S) {
                    // S与IS/IX组合时，S优先
                    if (new_mode == GroupLockMode::IS || new_mode == GroupLockMode::IX) {
                        new_mode = GroupLockMode::S;
                    } else {
                        new_mode = GroupLockMode::S;
                    }
                } else if (request_mode == GroupLockMode::IX || new_mode == GroupLockMode::IX) {
                    new_mode = GroupLockMode::IX;
                } else {
                    new_mode = GroupLockMode::IS;
                }
            }
        }
        lock_request_queue.group_lock_mode_ = new_mode;
        
        // 尝试授予等待队列中的锁请求
        grant_waiting_requests(lock_request_queue);
        
        // 通知等待的事务
        lock_request_queue.cv_.notify_all();
    }

    return true;
}