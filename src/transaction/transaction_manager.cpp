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
        txn->set_state(TransactionState::GROWING);

        // MVCC: 为事务分配读时间戳
        if (concurrency_mode_ == ConcurrencyMode::MVCC) {
            // 读时间戳使用单调递增的时间戳，确保每个事务获得唯一的读时间戳
            timestamp_t read_ts = next_timestamp_.fetch_add(1);
            txn->set_read_ts(read_ts);
            // 将事务的读时间戳添加到水位线中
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
        // MVCC: 分配提交时间戳
        timestamp_t commit_ts = next_timestamp_.fetch_add(1);
        txn->set_commit_ts(commit_ts);

        // 为事务的所有撤销日志设置提交时间戳
        for (size_t i = 0; i < txn->GetUndoLogNum(); ++i) {
            auto undo_log = txn->GetUndoLog(i);
            undo_log.ts_ = commit_ts;
            txn->ModifyUndoLog(i, std::move(undo_log));
        }

        // 将该事务创建的版本链接标记为已提交（非进行中）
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

        // 更新最后提交时间戳
        last_commit_ts_.store(commit_ts);

        // 从水位线中移除事务的读时间戳
        running_txns_.RemoveTxn(txn->get_read_ts());

        // 更新水位线的提交时间戳
        running_txns_.UpdateCommitTs(commit_ts);
    }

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
        write_set->pop_front();
    }

    auto lock_set = txn->get_lock_set();
    for (auto lock_set_it : *lock_set) {
        lock_manager_->unlock(txn, lock_set_it);
    }
    lock_set->clear();

    log_manager->flush_log_to_disk();
    txn->set_state(TransactionState::COMMITTED);

    // 从全局事务表中移除事务
    std::unique_lock<std::mutex> lock(latch_);
    txn_map.erase(txn->get_transaction_id());
    lock.unlock();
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

    auto write_set = txn->get_write_set();
    while (!write_set->empty()) {
        // 回滚
        WriteRecord* write_record = write_set->back();
        char* write_record_data = write_record->GetRecord().data;
        Context* context = new Context(lock_manager_, log_manager, txn, this);
        context->is_rollback_ = true;  // 标识当前在回滚过程中
        RmFileHandle* fh = sm_manager_->fhs_.at(write_record->GetTableName()).get();
        switch (write_record->GetWriteType()) {
            case WType::INSERT_TUPLE: {
                // 回滚插入
                fh->delete_record(write_record->GetRid(), context);
                // 下面是索引
                TabMeta tab = sm_manager_->db_.get_table(write_record->GetTableName());
                for (auto index_it : tab.indexes) {
                    IxIndexHandle* ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab.name, index_it.cols)).get();
                    std::vector<char> key;
                    for (auto col_it : index_it.cols) {
                        key.insert(key.end(), write_record_data + col_it.offset, write_record_data + col_it.offset + col_it.len);
                    }
                    ih->delete_entry(key.data(), txn);
                }
                break;
            }
            case WType::DELETE_TUPLE: {
                // 回滚删除
                Rid rid = fh->insert_record(write_record_data, context);
                // 下面是索引
                TabMeta tab = sm_manager_->db_.get_table(write_record->GetTableName());
                for (auto index_it : tab.indexes) {
                    IxIndexHandle* ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab.name, index_it.cols)).get();
                    std::vector<char> key;
                    for (auto col_it : index_it.cols) {
                        key.insert(key.end(), write_record_data + col_it.offset, write_record_data + col_it.offset + col_it.len);
                    }
                    ih->insert_entry(key.data(), rid, txn);
                }
                break;
            }
            case WType::UPDATE_TUPLE: {
                // 回滚更新
                // char* current_record_data = fh->get_record(write_record->GetRid(), context).get()->data;
                fh->update_record(write_record->GetRid(), write_record_data, context);

                // // 下面是索引
                // TabMeta tab = sm_manager_->db_.get_table(write_record->GetTableName());
                // for (auto index_it : tab.indexes) {
                //     IxIndexHandle* ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab.name, index_it.cols)).get();
                //     std::vector<char> new_key;

                //     for (auto col_it : index_it.cols) {
                //         new_key.insert(new_key.end(), current_record_data + col_it.offset, current_record_data + col_it.offset + col_it.len);
                //     }

                //     std::vector<char> old_key;
                //     for (auto col_it : index_it.cols) {
                //         old_key.insert(old_key.end(), write_record_data + col_it.offset, write_record_data + col_it.offset + col_it.len);
                //     }
                //     ih->delete_entry(new_key.data(), txn);
                //     ih->insert_entry(old_key.data(), write_record->GetRid(), txn);
                // }
                break;
            }
        }
        write_set->pop_back();
    }

    auto lock_set = txn->get_lock_set();
    for (auto lock_set_it : *lock_set) {
        lock_manager_->unlock(txn, lock_set_it);
    }
    lock_set->clear();

    // MVCC模式下的额外清理工作
    if (concurrency_mode_ == ConcurrencyMode::MVCC) {
        // 清理该事务创建的版本链接
        // 遍历所有版本信息，将属于该事务的版本链接的in_progress_标志设为false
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

        // 从运行事务列表中移除
        running_txns_.RemoveTxn(txn->get_read_ts());
    }

    log_manager->flush_log_to_disk();
    txn->set_state(TransactionState::ABORTED);

    // 从全局事务表中移除事务
    std::unique_lock<std::mutex> lock(latch_);
    txn_map.erase(txn->get_transaction_id());
    lock.unlock();
}

// MVCC相关函数实现

/**
 * @brief 更新一个撤销链接，该链接将表堆元组与第一个撤销日志连接起来。
 */
bool TransactionManager::UpdateUndoLink(Rid rid, std::optional<UndoLink> prev_link,
                                        std::function<bool(std::optional<UndoLink>)>&& check) {
    // 获取页面版本信息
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

    // 如果提供了检查函数，先进行检查
    if (check && !check(current_link)) {
        return false;
    }

    // 更新撤销链接
    if (prev_link.has_value()) {
        page_version_info->prev_version_[rid.slot_no] = VersionUndoLink{*prev_link, true};
    } else {
        page_version_info->prev_version_.erase(rid.slot_no);
    }

    return true;
}

/**
 * @brief 更新一个撤销链接，该链接将表堆元组与第一个撤销日志连接起来。
 */
bool TransactionManager::UpdateVersionLink(Rid rid, std::optional<VersionUndoLink> prev_version,
                                           std::function<bool(std::optional<VersionUndoLink>)>&& check) {
    // 获取页面版本信息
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

    // 如果提供了检查函数，先进行检查
    if (check && !check(current_version)) {
        return false;
    }

    // 更新版本链接
    if (prev_version.has_value()) {
        page_version_info->prev_version_[rid.slot_no] = *prev_version;
    } else {
        page_version_info->prev_version_.erase(rid.slot_no);
    }

    return true;
}

/** @brief 获取表堆元组的第一个撤销日志。 */
std::optional<UndoLink> TransactionManager::GetUndoLink(Rid rid) {
    std::shared_lock<std::shared_mutex> version_lock(version_info_mutex_);
    auto page_iter = version_info_.find(rid.page_no);
    if (page_iter == version_info_.end()) {
        return std::nullopt;
    }

    auto page_version_info = page_iter->second;
    version_lock.unlock();

    std::shared_lock<std::shared_mutex> page_lock(page_version_info->mutex_);
    auto slot_iter = page_version_info->prev_version_.find(rid.slot_no);

    if (slot_iter != page_version_info->prev_version_.end()) {
        return slot_iter->second.prev_;
    }

    return std::nullopt;
}

/** @brief 获取表堆元组的第一个撤销日志。*/
std::optional<VersionUndoLink> TransactionManager::GetVersionLink(Rid rid) {
    std::shared_lock<std::shared_mutex> version_lock(version_info_mutex_);
    auto page_iter = version_info_.find(rid.page_no);
    if (page_iter == version_info_.end()) {
        return std::nullopt;
    }

    auto page_version_info = page_iter->second;
    version_lock.unlock();

    std::shared_lock<std::shared_mutex> page_lock(page_version_info->mutex_);
    auto slot_iter = page_version_info->prev_version_.find(rid.slot_no);

    if (slot_iter != page_version_info->prev_version_.end()) {
        return slot_iter->second;
    }

    return std::nullopt;
}

/** @brief 访问事务撤销日志缓冲区并获取撤销日志。如果事务不存在，返回 nullopt。 */
std::optional<UndoLog> TransactionManager::GetUndoLogOptional(UndoLink link) {
    if (!link.IsValid()) {
        return std::nullopt;
    }

    std::unique_lock<std::mutex> lock(latch_);
    auto txn_iter = txn_map.find(link.prev_txn_);
    if (txn_iter == txn_map.end()) {
        return std::nullopt;
    }

    Transaction* txn = txn_iter->second;
    lock.unlock();

    if (link.prev_log_idx_ >= static_cast<int>(txn->GetUndoLogNum())) {
        return std::nullopt;
    }

    return txn->GetUndoLog(link.prev_log_idx_);
}

/** @brief 访问事务撤销日志缓冲区并获取撤销日志。 */
UndoLog TransactionManager::GetUndoLog(UndoLink link) {
    auto undo_log = GetUndoLogOptional(link);
    if (!undo_log.has_value()) {
        throw std::runtime_error("Invalid undo log link");
    }
    return *undo_log;
}

/** @brief 获取系统中的最低读时间戳。 */
timestamp_t TransactionManager::GetWatermark() {
    return running_txns_.GetWatermark();
}

/** @brief 垃圾回收。仅在所有事务都未访问时调用。 */
void TransactionManager::GarbageCollection() {
    timestamp_t watermark = GetWatermark();

    // 清理版本信息中过期的版本链
    std::unique_lock<std::shared_mutex> version_lock(version_info_mutex_);
    for (auto& page_pair : version_info_) {
        auto page_version_info = page_pair.second;
        std::unique_lock<std::shared_mutex> page_lock(page_version_info->mutex_);

        for (auto slot_iter = page_version_info->prev_version_.begin();
             slot_iter != page_version_info->prev_version_.end();) {
            // 检查版本链中的撤销日志是否可以被回收
            auto& version_link = slot_iter->second;
            if (version_link.prev_.IsValid()) {
                auto undo_log = GetUndoLogOptional(version_link.prev_);
                if (undo_log.has_value() && undo_log->ts_ < watermark) {
                    // 可以回收这个版本
                    slot_iter = page_version_info->prev_version_.erase(slot_iter);
                    continue;
                }
            }
            ++slot_iter;
        }
    }
}

/**
 * @brief 检查写入冲突，用于MVCC快照隔离
 */
bool TransactionManager::CheckWriteConflict(Transaction* txn, Rid rid) {
    // 获取当前元组的版本链接
    auto version_link = GetVersionLink(rid);

    if (!version_link.has_value()) {
        // 没有版本链，说明没有冲突
        return false;
    }

    // 检查版本链中是否存在冲突
    if (version_link->in_progress_) {
        // 情况1：发现该元组的最新时间戳属于另一个未提交的事务
        if (version_link->prev_.IsValid()) {
            auto undo_log = GetUndoLogOptional(version_link->prev_);
            if (undo_log.has_value() && undo_log->ts_ != txn->get_read_ts()) {
                // 检查该事务是否仍在运行
                std::unique_lock<std::mutex> lock(latch_);
                auto other_txn_iter = txn_map.find(version_link->prev_.prev_txn_);
                if (other_txn_iter != txn_map.end()) {
                    // 事务仍在运行，检查是否为同一事务
                    if (version_link->prev_.prev_txn_ != txn->get_transaction_id()) {
                        // 不同事务且仍在运行，存在写入冲突
                        return true;
                    }
                } else {
                    // 事务已不在txn_map中，说明已提交或回滚，不存在冲突
                    return false;
                }
            }
        }
    } else {
        // 情况2：发现该元组的最新时间戳属于另一个已提交的事务
        if (version_link->prev_.IsValid()) {
            auto undo_log = GetUndoLogOptional(version_link->prev_);
            if (undo_log.has_value() && undo_log->ts_ > txn->get_read_ts()) {
                // 该事务的提交时间戳大于当前事务的读时间戳，存在写入冲突
                return true;
            }
        }
    }

    return false;
}

/**
 * @brief 为MVCC创建撤销日志
 */
UndoLink TransactionManager::CreateUndoLog(Transaction* txn, Rid rid, const RmRecord& old_record, bool is_delete) {
    // 创建撤销日志
    UndoLog undo_log;
    undo_log.is_deleted_ = is_delete;
    // 撤销日志的时间戳在事务提交时设置，这里先设置为无效时间戳
    undo_log.ts_ = INVALID_TIMESTAMP;

    // 获取当前的版本链接作为前一个版本
    auto current_version_link = GetVersionLink(rid);
    if (current_version_link.has_value()) {
        undo_log.prev_version_ = current_version_link->prev_;
    }

    // 设置修改的字段（这里简化处理，假设所有字段都被修改）
    undo_log.modified_fields_.resize(old_record.size, true);

    // 复制旧记录数据
    undo_log.tuple_test_ = new RmRecord(old_record);

    // 将撤销日志添加到事务中
    UndoLink undo_link = txn->AppendUndoLog(std::move(undo_log));

    // 更新版本链接
    VersionUndoLink new_version_link{undo_link, true};
    UpdateVersionLink(rid, new_version_link);

    return undo_link;
}

/**
 * @brief 根据快照隔离读取元组的可见版本
 */
std::optional<RmRecord> TransactionManager::GetVisibleVersion(Transaction* txn, Rid rid, const RmRecord& current_record) {
    timestamp_t read_ts = txn->get_read_ts();

    // 获取版本链
    auto version_link = GetVersionLink(rid);

    // 如果没有版本链，直接返回当前记录
    if (!version_link.has_value()) {
        return current_record;
    }

    // 检查最新版本是否由当前事务创建
    if (version_link->prev_.IsValid() && 
        version_link->prev_.prev_txn_ == txn->get_transaction_id()) {
        // 当前事务创建的版本，返回当前记录（最新版本）
        return current_record;
    }

    // 检查最新版本是否由其他未提交事务创建
    if (version_link->in_progress_) {
        // 有其他事务正在修改，当前事务应该看到撤销日志中的旧版本
        auto undo_log = GetUndoLogOptional(version_link->prev_);
        if (undo_log.has_value()) {
            if (undo_log->is_deleted_) {
                return std::nullopt;
            }
            return *undo_log->tuple_test_;
        }
        // 如果没有撤销日志，说明这是第一次修改，返回当前记录
        return current_record;
    }

    // 最新版本已提交，检查提交时间戳
    if (version_link->prev_.IsValid()) {
        auto undo_log = GetUndoLogOptional(version_link->prev_);
        if (undo_log.has_value() && undo_log->ts_ != INVALID_TIMESTAMP) {
            if (undo_log->ts_ <= read_ts) {
                // 最新版本的提交时间戳小于等于读时间戳，可见
                return current_record;
            } else {
                // 最新版本的提交时间戳大于读时间戳，不可见，返回撤销日志中的旧版本
                if (undo_log->is_deleted_) {
                    return std::nullopt;
                }
                return *undo_log->tuple_test_;
            }
        }
    }

    // 默认返回当前记录
    return current_record;
}