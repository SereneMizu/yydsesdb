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

#include <stdexcept>

#include "index/ix_index_handle.h"
#include "record/rm_file_handle.h"
#include "record/rm_scan.h"
#include "system/sm_manager.h"
#include "system/sm_meta.h"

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
        txn->set_state(TransactionState::GROWING);

        if (concurrency_mode_ == ConcurrencyMode::MVCC) {
            // 在快照隔离级别下，事务的读时间戳应该是事务开始时最后一个已提交事务的时间戳
            // 这样事务就只能看到在它开始之前已经提交的数据快照，实现真正的快照隔离
            timestamp_t read_ts = last_commit_ts_.load();
            if (read_ts == 0) {
                // 如果还没有任何事务提交过，使用当前时间戳
                read_ts = next_timestamp_.fetch_add(1);
            }
            txn->set_read_ts(read_ts);
            running_txns_.AddTxn(read_ts);
        } else {
            txn->set_start_ts(next_timestamp_.fetch_add(1));
        }
    }

    std::unique_lock<std::mutex> lock(latch_);
    txn_map[txn->get_transaction_id()] = txn;
    lock.unlock();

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

    if (concurrency_mode_ == ConcurrencyMode::MVCC) {
        timestamp_t commit_ts = next_timestamp_.fetch_add(1);
        txn->set_commit_ts(commit_ts);

        for (size_t i = 0; i < txn->GetUndoLogNum(); ++i) {
            auto undo_log = txn->GetUndoLog(i);
            undo_log.ts_ = commit_ts;
            txn->ModifyUndoLog(i, std::move(undo_log));
        }

        std::unique_lock<std::shared_mutex> version_lock(version_info_mutex_);
        for (auto& page_pair : version_info_) {
            auto page_version_info = page_pair.second;
            std::unique_lock<std::shared_mutex> page_lock(page_version_info->mutex_);

            for (auto& slot_pair : page_version_info->prev_version_) {
                auto& version_link = slot_pair.second;
                if (version_link.prev_.IsValid() &&
                    version_link.prev_.prev_txn_ == txn->get_transaction_id()) {
                    // 将该事务创建的版本链接标记为非进行中
                    version_link.in_progress_ = false;
                }
            }
        }
        version_lock.unlock();
        last_commit_ts_.store(commit_ts);
        running_txns_.RemoveTxn(txn->get_read_ts());
        running_txns_.UpdateCommitTs(commit_ts);
    }

    // if (concurrency_mode_ == ConcurrencyMode::MVCC) {
    //     std::map<Rid, WType> record_lifecycle;
    //     auto write_set = txn->get_write_set();

    //     for (const auto& write_record : *write_set) {
    //         Rid rid = write_record->GetRid();
    //         WType write_type = write_record->GetWriteType();

    //         if (write_type == WType::INSERT_TUPLE) {
    //             record_lifecycle[rid] = WType::INSERT_TUPLE;
    //         } else if (write_type == WType::DELETE_TUPLE) {
    //             if (record_lifecycle.count(rid) && record_lifecycle[rid] == WType::INSERT_TUPLE) {
    //                 record_lifecycle[rid] = WType::UPDATE_TUPLE;
    //             } else {
    //                 record_lifecycle[rid] = WType::DELETE_TUPLE;
    //             }
    //         }
    //     }

    //     for (const auto& pair : record_lifecycle) {
    //         if (pair.second == WType::UPDATE_TUPLE) {
    //             Rid rid_to_purge = pair.first;

    //             for (const auto& write_record : *write_set) {
    //                 if (write_record->GetRid() == rid_to_purge && write_record->GetWriteType() == WType::INSERT_TUPLE) {
    //                     RmFileHandle* fh = sm_manager_->fhs_.at(write_record->GetTableName()).get();

    //                     Context physical_delete_context(nullptr, nullptr, nullptr);
    //                     physical_delete_context.force_physical_delete_ = true;

    //                     fh->delete_record(rid_to_purge, &physical_delete_context);
    //                     break;
    //                 }
    //             }
    //         }
    //     }
    // }

    auto write_set = txn->get_write_set();
    while (!(write_set->empty())) {
        WriteRecord* write_record = write_set->front();
        write_set->pop_front();
        delete write_record;  // 释放WriteRecord对象内存
    }

    auto lock_set = txn->get_lock_set();
    for (auto lock_set_it : *lock_set) {
        lock_manager_->unlock(txn, lock_set_it);
    }
    lock_set->clear();

    log_manager->flush_log_to_disk();
    txn->set_state(TransactionState::COMMITTED);

    if (concurrency_mode_ == ConcurrencyMode::MVCC && txn->GetUndoLogNum() > 0) {
        CommittedUndoInfo info;
        info.commit_ts_ = txn->get_commit_ts();
        info.undo_logs_ = txn->TakeUndoLogs();

        std::unique_lock<std::shared_mutex> lock(committed_undo_logs_mutex_);
        committed_undo_logs_[txn->get_transaction_id()] = std::move(info);
    }

    std::unique_lock<std::mutex> lock(latch_);
    txn_map.erase(txn->get_transaction_id());
    lock.unlock();

    GarbageCollection();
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
                    ih->delete_entry(index_write_record->GetKey(), txn);
                    break;
                }
                case WType::DELETE_TUPLE: {
                    ih->insert_entry(index_write_record->GetKey(), index_write_record->GetRid(), txn);
                    break;
                }
                default: {
                    // update被拆成了insert和delete
                    break;
                }
            }
        }
        index_write_set->pop_back();
        delete index_write_record;
    }

    // 回滚数据写操作
    auto write_set = txn->get_write_set();
    while (!write_set->empty()) {
        WriteRecord* write_record = write_set->back();
        char* write_record_data = write_record->GetRecord().data;
        Context* context = new Context(lock_manager_, log_manager, txn, this);
        context->is_rollback_ = true;
        RmFileHandle* fh = sm_manager_->fhs_.at(write_record->GetTableName()).get();

        switch (write_record->GetWriteType()) {
            case WType::INSERT_TUPLE: {
                // 回滚插入：删除记录
                fh->delete_record(write_record->GetRid(), context);
                break;
            }
            case WType::DELETE_TUPLE: {
                // 回滚删除：在MVCC模式下，删除是逻辑删除，原记录仍存在
                // 只需要移除undo log，不需要插入新记录
                // fh->insert_record(write_record_data, context); // 注释掉，避免重复记录
                break;
            }
            case WType::UPDATE_TUPLE: {
                // 回滚更新：恢复旧记录
                fh->update_record(write_record->GetRid(), write_record_data, context);
                break;
            }
        }
        delete write_record;  // 释放WriteRecord对象内存
        write_set->pop_back();
        delete context;
    }

    auto lock_set = txn->get_lock_set();
    for (auto lock_set_it : *lock_set) {
        lock_manager_->unlock(txn, lock_set_it);
    }
    lock_set->clear();

    if (concurrency_mode_ == ConcurrencyMode::MVCC) {
        // 首先清理undo log中的old_record_内存
        for (size_t i = 0; i < txn->GetUndoLogNum(); ++i) {
            auto undo_log = txn->GetUndoLog(i);
            if (undo_log.old_record_ != nullptr) {
                delete undo_log.old_record_;
                undo_log.old_record_ = nullptr;
                txn->ModifyUndoLog(i, std::move(undo_log));
            }
        }

        // 清理该事务创建的所有版本链接
        try {
            std::unique_lock<std::shared_mutex> version_lock(version_info_mutex_);
            
            for (auto& page_pair : version_info_) {
                auto page_version_info = page_pair.second;
                std::unique_lock<std::shared_mutex> page_lock(page_version_info->mutex_);
                
                // 使用迭代器安全地删除或修改元素
                for (auto it = page_version_info->prev_version_.begin(); 
                     it != page_version_info->prev_version_.end();) {
                    auto& version_link = it->second;
                    
                    if (version_link.prev_.IsValid() &&
                        version_link.prev_.prev_txn_ == txn->get_transaction_id()) {
                        // 如果这是该事务创建的版本链接，需要恢复到之前的状态
                        auto undo_log_opt = GetUndoLogOptional(version_link.prev_);
                        if (undo_log_opt.has_value()) {
                            // 恢复到前一个版本
                            if (undo_log_opt->prev_version_.IsValid()) {
                                version_link.prev_ = undo_log_opt->prev_version_;
                                version_link.in_progress_ = false;
                                ++it;
                            } else {
                                // 如果没有前一个版本，删除这个版本链接
                                it = page_version_info->prev_version_.erase(it);
                            }
                        } else {
                            // 无法获取undo log，直接删除
                            it = page_version_info->prev_version_.erase(it);
                        }
                    } else {
                        ++it;
                    }
                }
            }
            
            version_lock.unlock();
        } catch (const std::exception& e) {
            // 记录错误但不影响abort流程
            // 可以添加日志记录，这里暂时忽略错误
        }

        running_txns_.RemoveTxn(txn->get_read_ts());
    }

    log_manager->flush_log_to_disk();
    txn->set_state(TransactionState::ABORTED);

    std::unique_lock<std::mutex> lock(latch_);
    txn_map.erase(txn->get_transaction_id());
    lock.unlock();
}

/**
 * @brief 更新一个撤销链接，该链接将表堆元组与第一个撤销日志连接起来
 * @param rid 记录标识符，包含页号和槽号
 * @param prev_link 新的撤销链接，如果为nullopt则删除链接
 * @param check 可选的检查函数，用于验证当前链接状态
 * @return 更新成功返回true，检查失败返回false
 */
bool TransactionManager::UpdateUndoLink(Rid rid, std::optional<UndoLink> prev_link,
                                        std::function<bool(std::optional<UndoLink>)>&& check) {
    std::shared_lock<std::shared_mutex> version_lock(version_info_mutex_);
    auto page_iter = version_info_.find(rid.page_no);

    if (page_iter == version_info_.end()) {
        version_lock.unlock();
        std::unique_lock<std::shared_mutex> version_write_lock(version_info_mutex_);
        version_info_[rid.page_no] = std::make_shared<PageVersionInfo>();
        page_iter = version_info_.find(rid.page_no);
        version_write_lock.unlock();
        version_lock.lock();
    }

    auto page_version_info = page_iter->second;
    version_lock.unlock();

    std::unique_lock<std::shared_mutex> page_lock(page_version_info->mutex_);
    auto slot_iter = page_version_info->prev_version_.find(rid.slot_no);

    std::optional<UndoLink> current_link = std::nullopt;
    if (slot_iter != page_version_info->prev_version_.end()) {
        current_link = slot_iter->second.prev_;
    }

    if (check && !check(current_link)) {
        return false;
    }

    if (prev_link.has_value()) {
        page_version_info->prev_version_[rid.slot_no] = VersionUndoLink{*prev_link, true};
    } else {
        page_version_info->prev_version_.erase(rid.slot_no);
    }

    return true;  // 更新成功
}

/**
 * @brief 更新版本链接
 * @param rid 记录标识符
 * @param prev_version 新的版本链接
 * @param check 可选的检查函数
 * @return 更新成功返回true，检查失败返回false
 */
bool TransactionManager::UpdateVersionLink(Rid rid, std::optional<VersionUndoLink> prev_version,
                                           std::function<bool(std::optional<VersionUndoLink>)>&& check) {
    std::shared_lock<std::shared_mutex> version_lock(version_info_mutex_);
    auto page_iter = version_info_.find(rid.page_no);

    if (page_iter == version_info_.end()) {
        version_lock.unlock();
        std::unique_lock<std::shared_mutex> version_write_lock(version_info_mutex_);
        version_info_[rid.page_no] = std::make_shared<PageVersionInfo>();
        page_iter = version_info_.find(rid.page_no);
        version_write_lock.unlock();
        version_lock.lock();
    }

    auto page_version_info = page_iter->second;
    version_lock.unlock();

    std::unique_lock<std::shared_mutex> page_lock(page_version_info->mutex_);
    auto slot_iter = page_version_info->prev_version_.find(rid.slot_no);

    std::optional<VersionUndoLink> current_version = std::nullopt;
    if (slot_iter != page_version_info->prev_version_.end()) {
        current_version = slot_iter->second;
    }

    if (check && !check(current_version)) {
        return false;
    }

    if (prev_version.has_value()) {
        page_version_info->prev_version_[rid.slot_no] = *prev_version;
    } else {
        page_version_info->prev_version_.erase(rid.slot_no);
    }

    return true;
}

/**
 * @brief 获取撤销日志链接
 * @param rid 记录标识符
 * @return 撤销链接，如果不存在则返回nullopt
 */
std::optional<UndoLink> TransactionManager::GetUndoLink(Rid rid) {
    std::shared_lock<std::shared_mutex> version_lock(version_info_mutex_);
    auto page_iter = version_info_.find(rid.page_no);

    if (page_iter == version_info_.end()) {
        return std::nullopt;
    }

    auto page_version_info = page_iter->second;
    version_lock.unlock();

    std::unique_lock<std::shared_mutex> page_lock(page_version_info->mutex_);
    auto slot_iter = page_version_info->prev_version_.find(rid.slot_no);

    if (slot_iter != page_version_info->prev_version_.end()) {
        return slot_iter->second.prev_;
    }

    return std::nullopt;
}

/**
 * @brief 检查写写冲突 - 当前事务尝试修改已被其他活跃事务修改的记录
 * @param txn 当前事务
 * @param rid 要检查的记录位置
 * @throws TransactionAbortException 如果发生写写冲突
 */
void TransactionManager::CheckWriteWriteConflict(Transaction* txn, Rid rid) {
    if (concurrency_mode_ != ConcurrencyMode::MVCC) {
        return;
    }

    auto version_link = GetVersionLink(rid);
    if (!version_link.has_value()) {
        return;
    }

    // 检查当前版本链接
    if (version_link->in_progress_ && version_link->prev_.IsValid()) {
        txn_id_t other_txn_id = version_link->prev_.prev_txn_;
        if (other_txn_id != txn->get_transaction_id()) {
            // 直接遍历txn_map查找活跃事务，避免断言失败
            std::unique_lock<std::mutex> lock(latch_);
            auto it = txn_map.find(other_txn_id);
            if (it != txn_map.end()) {
                Transaction* other_txn = it->second;
                if (other_txn != nullptr &&
                    (other_txn->get_state() != TransactionState::COMMITTED &&
                     other_txn->get_state() != TransactionState::ABORTED)) {
                    lock.unlock();
                    throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DELETE_CONFLICT);
                }
            }
            lock.unlock();
        }
    }

    // 递归检查版本链中的其他活跃事务
    std::optional<UndoLink> current_link = version_link->prev_;
    while (current_link.has_value() && current_link->IsValid()) {
        auto undo_log_opt = GetUndoLogOptional(*current_link);
        if (!undo_log_opt.has_value()) break;
        
        txn_id_t creator_txn_id = current_link->prev_txn_;
        if (creator_txn_id != txn->get_transaction_id()) {
            // 直接遍历txn_map查找活跃事务，避免断言失败
            std::unique_lock<std::mutex> lock(latch_);
            auto it = txn_map.find(creator_txn_id);
            if (it != txn_map.end()) {
                Transaction* creator_txn = it->second;
                if (creator_txn != nullptr &&
                    (creator_txn->get_state() != TransactionState::COMMITTED &&
                     creator_txn->get_state() != TransactionState::ABORTED)) {
                    lock.unlock();
                    throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DELETE_CONFLICT);
                }
            }
            lock.unlock();
        }
        
        current_link = undo_log_opt->prev_version_;
    }
}
/**
 * @brief 检查读写冲突 - 当前事务尝试读取已被其他活跃事务修改的记录
 * @param txn 当前事务
 * @param rid 要检查的记录位置
 * @throws TransactionAbortException 如果发生读写冲突且无法解决
 */
void TransactionManager::CheckReadWriteConflict(Transaction* txn, Rid rid) {
    if (concurrency_mode_ != ConcurrencyMode::MVCC) {
        return;
    }

    auto version_link = GetVersionLink(rid);
    if (!version_link.has_value()) {
        return;  // 没有版本链，无冲突
    }

    // 在MVCC中，读写冲突通过多版本控制解决
    // 如果当前记录被其他事务修改且仍在进行中，
    // 我们通过GetVisibleVersion来获取对当前事务可见的版本
    // 这里主要是为了检测一些特殊情况，比如记录被删除且删除事务仍在进行中
    if (version_link->in_progress_ && version_link->prev_.IsValid()) {
        auto undo_log = GetUndoLogOptional(version_link->prev_);
        if (undo_log.has_value() && undo_log->operation_type_ == WType::DELETE_TUPLE) {
            txn_id_t other_txn_id = version_link->prev_.prev_txn_;
            if (other_txn_id != txn->get_transaction_id()) {
                // 直接遍历txn_map查找活跃事务，避免断言失败
                std::unique_lock<std::mutex> lock(latch_);
                auto it = txn_map.find(other_txn_id);
                if (it != txn_map.end()) {
                    Transaction* other_txn = it->second;
                    if (other_txn != nullptr &&
                        (other_txn->get_state() != TransactionState::COMMITTED &&
                         other_txn->get_state() != TransactionState::ABORTED)) {
                        // 记录正在被其他事务删除，当前事务读取时需要等待或中止
                        // 在快照隔离下，我们选择让读取返回空结果而不是中止事务
                        // 这个检查主要用于调试和监控目的
                    }
                }
                lock.unlock();
            }
        }
    }
}

/**
 * @brief 检查插入删除冲突 - 当前事务尝试插入的记录是否与其他活跃事务的删除操作冲突
 * @param txn 当前事务
 * @param tab_name 表名
 * @param record 要插入的记录
 * @throws TransactionAbortException 如果发生插入删除冲突
 */
void TransactionManager::CheckInsertDeleteConflict(Transaction* txn, const std::string& tab_name, const RmRecord& record) {
    if (concurrency_mode_ != ConcurrencyMode::MVCC) {
        return;
    }

    // 遍历所有活跃事务，检查是否有删除相同记录的操作
    std::unique_lock<std::mutex> lock(latch_);
    for (const auto& [other_txn_id, other_txn] : txn_map) {
        if (other_txn_id == txn->get_transaction_id() || 
            other_txn == nullptr ||
            other_txn->get_state() == TransactionState::COMMITTED ||
            other_txn->get_state() == TransactionState::ABORTED) {
            continue;
        }

        // 检查该事务的写集中是否有删除相同记录的操作
        auto write_set = other_txn->get_write_set();
        for (const auto& write_record : *write_set) {
            if (write_record->GetWriteType() == WType::DELETE_TUPLE &&
                write_record->GetTableName() == tab_name) {
                
                // 比较整个记录的内容是否相同
                const auto& delete_record = write_record->GetRecord();
                if (record.size == delete_record.size &&
                    memcmp(record.data, delete_record.data, record.size) == 0) {
                    lock.unlock();
                    // 发现冲突：当前事务尝试插入的记录与其他未提交事务删除的记录完全相同
                    throw TransactionAbortException(txn->get_transaction_id(), AbortReason::DELETE_CONFLICT);
                }
            }
        }
    }
    lock.unlock();
}

/**
 * @brief 获取版本链接信息
 * @param rid 记录标识符
 * @return 版本链接，如果不存在则返回nullopt
 */
std::optional<VersionUndoLink> TransactionManager::GetVersionLink(Rid rid) {
    std::shared_lock<std::shared_mutex> version_lock(version_info_mutex_);
    auto page_iter = version_info_.find(rid.page_no);

    if (page_iter == version_info_.end()) {
        return std::nullopt;
    }

    auto page_version_info = page_iter->second;
    version_lock.unlock();

    std::unique_lock<std::shared_mutex> page_lock(page_version_info->mutex_);
    auto slot_iter = page_version_info->prev_version_.find(rid.slot_no);

    if (slot_iter != page_version_info->prev_version_.end()) {
        return slot_iter->second;
    }

    return std::nullopt;
}

/**
 * @brief 获取撤销日志
 * @param link 撤销链接
 * @return 撤销日志，如果不存在则返回nullopt
 */
std::optional<UndoLog> TransactionManager::GetUndoLogOptional(UndoLink link) {
    if (!link.IsValid()) {
        return std::nullopt;
    }

    // 检查活跃事务
    {
        std::unique_lock<std::mutex> lock(latch_);
        auto txn_iter = txn_map.find(link.prev_txn_);
        if (txn_iter != txn_map.end()) {
            Transaction* txn = txn_iter->second;
            lock.unlock();
            if (link.prev_log_idx_ >= static_cast<int>(txn->GetUndoLogNum())) {
                return std::nullopt;
            }
            return txn->GetUndoLog(link.prev_log_idx_);
        }
    }

    // 检查已提交的事务
    {
        std::shared_lock<std::shared_mutex> lock(committed_undo_logs_mutex_);
        auto committed_iter = committed_undo_logs_.find(link.prev_txn_);
        if (committed_iter != committed_undo_logs_.end()) {
            const auto& info = committed_iter->second;
            if (link.prev_log_idx_ >= static_cast<int>(info.undo_logs_.size())) {
                return std::nullopt;
            }
            return info.undo_logs_[link.prev_log_idx_];
        }
    }

    return std::nullopt;
}

/**
 * @brief 获取撤销日志（强制版本）
 * @param link 撤销链接
 * @return 撤销日志
 * @throws std::runtime_error 如果撤销链接无效
 */
UndoLog TransactionManager::GetUndoLog(UndoLink link) {
    auto undo_log = GetUndoLogOptional(link);

    if (!undo_log.has_value()) {
        throw std::runtime_error("Invalid undo log link");
    }

    return *undo_log;
}

/**
 * @brief 垃圾回收函数
 */
void TransactionManager::GarbageCollection() {
    timestamp_t watermark = GetWatermark();
    std::unique_lock<std::shared_mutex> version_lock(version_info_mutex_);

    for (auto& page_pair : version_info_) {
        auto page_version_info = page_pair.second;
        std::unique_lock<std::shared_mutex> page_lock(page_version_info->mutex_);

        for (auto slot_iter = page_version_info->prev_version_.begin();
             slot_iter != page_version_info->prev_version_.end();) {
            // 检查版本链是否有效
            auto& version_link = slot_iter->second;
            if (!version_link.prev_.IsValid()) {
                ++slot_iter;
                continue;
            }

            // 获取undo log
            auto undo_log = GetUndoLogOptional(version_link.prev_);
            if (!undo_log.has_value() || undo_log->ts_ >= watermark) {
                ++slot_iter;
                continue;
            }

            // 判断是否可以回收此版本
            bool can_reclaim = false;

            if (undo_log->operation_type_ == WType::DELETE_TUPLE) {
                // DELETE操作：需要检查整个版本链是否可以安全回收
                // 只有当DELETE操作指向的前一个版本也可以回收时，才能回收整个链
                can_reclaim = true;
                if (undo_log->prev_version_.IsValid()) {
                    auto prev_undo_log = GetUndoLogOptional(undo_log->prev_version_);
                    if (prev_undo_log.has_value() && prev_undo_log->ts_ >= watermark) {
                        can_reclaim = false;  // 前一个版本还不能回收，保留整个链
                    }
                }
            } else {
                // 非DELETE操作：直接回收
                can_reclaim = true;
            }

            if (can_reclaim) {
                slot_iter = page_version_info->prev_version_.erase(slot_iter);
            } else {
                ++slot_iter;
            }
        }
    }
}

/**
 * @brief 创建撤销日志
 * @param txn 当前事务
 * @param rid 记录标识符
 * @param old_record 修改前的记录数据
 * @param operation_type 操作类型
 * @return 新创建的撤销链接
 */
UndoLink TransactionManager::CreateUndoLog(Transaction* txn, Rid rid, const RmRecord& old_record, WType operation_type) {
    UndoLog undo_log;
    undo_log.operation_type_ = operation_type;
    undo_log.ts_ = INVALID_TIMESTAMP;

    auto current_version_link = GetVersionLink(rid);
    if (current_version_link.has_value()) {
        undo_log.prev_version_ = current_version_link->prev_;
    }

    undo_log.old_record_ = new RmRecord(old_record);

    UndoLink undo_link = txn->AppendUndoLog(std::move(undo_log));
    VersionUndoLink new_version_link{undo_link, true};
    UpdateVersionLink(rid, new_version_link);

    return undo_link;
}

/**
 * @brief 获取可见版本
 * @param txn 当前事务
 * @param rid 记录标识符
 * @param current_record 当前记录数据
 * @return 可见的记录版本
 */
std::optional<RmRecord> TransactionManager::GetVisibleVersion(Transaction* txn, Rid rid, const RmRecord& current_record) {
    // 在快照隔离级别下，事务只能看到在事务开始时已提交的数据
    timestamp_t read_ts = txn->get_read_ts();

    std::function<std::optional<RmRecord>(const RmRecord&, std::optional<VersionUndoLink>)>
        findVisibleVersion =
            [&](const RmRecord& record, std::optional<VersionUndoLink> version_link) -> std::optional<RmRecord> {
        if (!version_link.has_value() || !version_link->prev_.IsValid()) {
            return record;
        }

        auto creator_txn_id = version_link->prev_.prev_txn_;
        auto undo_log_opt = GetUndoLogOptional(version_link->prev_);

        if (!undo_log_opt.has_value()) {
            return record;
        }
        const auto& undo_log = *undo_log_opt;

        // 如果是当前事务自己的修改，则可见
        if (creator_txn_id == txn->get_transaction_id()) {
            if (undo_log.operation_type_ == WType::DELETE_TUPLE) {
                return std::nullopt;
            }
            return record;
        }

        // 检查版本是否还在进行中（未提交）
        if (version_link->in_progress_) {
            // 对于进行中的事务，其修改对其他事务不可见
            // 应该跳过这个版本，查看更早的版本
            if (undo_log.operation_type_ == WType::INSERT_TUPLE) {
                return std::nullopt;
            }
            return findVisibleVersion(*undo_log.old_record_,
                                      VersionUndoLink::FromOptionalUndoLink(undo_log.prev_version_));
        }

        // 快照隔离级别：只有在事务开始前已提交的修改才可见
        // 检查提交时间戳是否小于等于当前事务的读时间戳
        bool is_creator_visible = (undo_log.ts_ != INVALID_TIMESTAMP && undo_log.ts_ <= read_ts);

        if (is_creator_visible) {
            if (undo_log.operation_type_ == WType::DELETE_TUPLE) {
                return std::nullopt;
            }
            return record;
        } else {
            // 如果修改不可见，且是插入操作，则记录不存在
            if (undo_log.operation_type_ == WType::INSERT_TUPLE) {
                return std::nullopt;
            }

            // 否则，继续查找更早的版本
            return findVisibleVersion(*undo_log.old_record_,
                                      VersionUndoLink::FromOptionalUndoLink(undo_log.prev_version_));
        }
    };

    auto version_link = GetVersionLink(rid);
    return findVisibleVersion(current_record, version_link);
}