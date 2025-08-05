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
            timestamp_t read_ts = last_commit_ts_.load();
            if (read_ts == 0) {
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
    auto newLog = new BeginLogRecord(txn->get_transaction_id());
    newLog->prev_lsn_ = txn->get_prev_lsn();
    txn->set_prev_lsn(log_manager->add_log_to_buffer(newLog));
    log_manager->flush_log_to_disk();
    delete newLog;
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

    if (concurrency_mode_ == ConcurrencyMode::MVCC && txn->get_txn_mode()) {
        // 处理显式事务的延迟索引删除操作
        // 在MVCC模式下，只对显式事务执行延迟的索引删除操作
        auto index_write_set = txn->get_index_write_set();
        for (const auto& index_write_record : *index_write_set) {
            if (index_write_record->GetWriteType() == WType::DELETE_TUPLE) {
                // 获取表的索引信息
                TabMeta& tab = sm_manager_->db_.get_table(index_write_record->GetTableName());
                // 找到对应的索引并执行删除
                for (auto& indexItem : tab.indexes) {
                    // 构建索引键
                    char* key = new char[indexItem.col_tot_len];
                    size_t offset = 0;
                    for (size_t i = 0; i < indexItem.col_num; ++i) {
                        memcpy(key + offset, index_write_record->GetKey() + offset, indexItem.cols[i].len);
                        offset += indexItem.cols[i].len;
                    }
                    
                    auto& indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(index_write_record->GetTableName(), indexItem.cols));
                    // 执行延迟的索引删除
                    indexHandler->delete_entry(key, nullptr);
                    delete[] key;
                }
            }
        }
        
        std::map<Rid, WType> record_lifecycle;
        auto write_set = txn->get_write_set();

        for (const auto& write_record : *write_set) {
            Rid rid = write_record->GetRid();
            WType write_type = write_record->GetWriteType();

            if (write_type == WType::INSERT_TUPLE) {
                record_lifecycle[rid] = WType::INSERT_TUPLE;
            } else if (write_type == WType::DELETE_TUPLE) {
                if (record_lifecycle.count(rid) && record_lifecycle[rid] == WType::INSERT_TUPLE) {
                    record_lifecycle[rid] = WType::UPDATE_TUPLE;
                } else {
                    record_lifecycle[rid] = WType::DELETE_TUPLE;
                }
            }
        }

        for (const auto& pair : record_lifecycle) {
            if (pair.second == WType::UPDATE_TUPLE) {
                Rid rid_to_purge = pair.first;

                for (const auto& write_record : *write_set) {
                    if (write_record->GetRid() == rid_to_purge && write_record->GetWriteType() == WType::INSERT_TUPLE) {
                        RmFileHandle* fh = sm_manager_->fhs_.at(write_record->GetTableName()).get();

                        Context physical_delete_context(nullptr, nullptr, nullptr);
                        physical_delete_context.force_physical_delete_ = true;

                        fh->delete_record(rid_to_purge, &physical_delete_context);
                        break;
                    }
                }
            }
        }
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
        WriteRecord* write_record = write_set->front();
        write_set->pop_front();
        delete write_record;  // 释放WriteRecord对象内存
    }

    auto lock_set = txn->get_lock_set();
    for (auto lock_set_it : *lock_set) {
        lock_manager_->unlock(txn, lock_set_it);
    }
    lock_set->clear();
    auto newLog = new CommitLogRecord(txn->get_transaction_id());
    newLog->prev_lsn_ = txn->get_prev_lsn();
    txn->set_prev_lsn(log_manager->add_log_to_buffer(newLog));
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

    // 对于单条语句事务（txn_mode为false），需要释放事务对象内存
    if (!txn->get_txn_mode()) {
        delete txn;
    }

    // 对于单条语句事务（txn_mode为false），需要释放事务对象内存
    if (!txn->get_txn_mode()) {
        delete txn;
    }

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
                // 下面是索引
                TabMeta& tab = sm_manager_->db_.get_table(write_record->GetTableName());
                // for (auto index_it : tab.indexes) {
                //     IxIndexHandle* ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab.name, index_it.cols)).get();
                //     std::vector<char> key;
                //     for (auto col_it : index_it.cols) {
                //         key.insert(key.end(), write_record_data + col_it.offset, write_record_data + col_it.offset + col_it.len);
                //     }
                //     ih->delete_entry(key.data(), txn);
                // }
                for (auto& index : tab.indexes) {
                    auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(write_record->GetTableName(), index.cols)).get();
                    char* key = new char[index.col_tot_len];
                    size_t offset = 0;
                    for (size_t i = 0; i < index.col_num; ++i) {
                        memcpy(key + offset, write_record_data + index.cols[i].offset, index.cols[i].len);
                        offset += index.cols[i].len;
                    }
                    ih->delete_entry(key, nullptr);
                    delete[] key;
                }
                break;
            }
            case WType::DELETE_TUPLE: {
                // 回滚删除
                Rid rid = fh->insert_record(write_record_data, context);
                // 下面是索引
                TabMeta& tab = sm_manager_->db_.get_table(write_record->GetTableName());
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
                char* current_record_data = fh->get_record(write_record->GetRid(), context).get()->data;
                fh->update_record(write_record->GetRid(), write_record_data, context);

                // // 下面是索引
                TabMeta& tab = sm_manager_->db_.get_table(write_record->GetTableName());
                for (auto index_it : tab.indexes) {
                    IxIndexHandle* ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab.name, index_it.cols)).get();
                    std::vector<char> new_key;

                    for (auto col_it : index_it.cols) {
                        new_key.insert(new_key.end(), current_record_data + col_it.offset, current_record_data + col_it.offset + col_it.len);
                    }

                    std::vector<char> old_key;
                    for (auto col_it : index_it.cols) {
                        old_key.insert(old_key.end(), write_record_data + col_it.offset, write_record_data + col_it.offset + col_it.len);
                    }
                    ih->delete_entry(new_key.data(), txn);
                    ih->insert_entry(old_key.data(), write_record->GetRid(), txn);
                }
                break;
            }
            case WType::DELETE_INTENT:
                break;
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
    auto newLog = new AbortLogRecord(txn->get_transaction_id());
    newLog->prev_lsn_ = txn->get_prev_lsn();
    txn->set_prev_lsn(log_manager->add_log_to_buffer(newLog));
    log_manager->flush_log_to_disk();
    txn->set_state(TransactionState::ABORTED);

    std::unique_lock<std::mutex> lock(latch_);
    txn_map.erase(txn->get_transaction_id());
    lock.unlock();

    // 对于单条语句事务（txn_mode为false），需要释放事务对象内存
    if (!txn->get_txn_mode()) {
        delete txn;
    }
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
            auto& version_link = slot_iter->second;
            if (version_link.prev_.IsValid()) {
                auto undo_log = GetUndoLogOptional(version_link.prev_);
                if (undo_log.has_value() && undo_log->ts_ < watermark) {
                    if (undo_log->operation_type_ == WType::DELETE_TUPLE) {
                        ++slot_iter;
                        continue;
                    }
                    slot_iter = page_version_info->prev_version_.erase(slot_iter);
                    continue;
                }
            }
            ++slot_iter;
        }
    }
}

bool TransactionManager::CheckDeleteIntentConflict(Transaction* current_txn, const std::string& table_name) {
    if (concurrency_mode_ != ConcurrencyMode::MVCC) {
        return false;
    }

    std::unique_lock<std::mutex> lock(latch_);
    for (auto& txn_pair : txn_map) {
        if (txn_pair.first != current_txn->get_transaction_id()) {
            auto write_set = txn_pair.second->get_write_set();
            for (auto& write_record : *write_set) {
                if ((write_record->GetWriteType() == WType::DELETE_INTENT ||
                     write_record->GetWriteType() == WType::DELETE_TUPLE) &&
                    write_record->GetTableName() == table_name) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool TransactionManager::CheckInsertConflict(Transaction* current_txn, const std::string& table_name) {
    if (concurrency_mode_ != ConcurrencyMode::MVCC) {
        return false;
    }

    std::unique_lock<std::mutex> lock(latch_);
    for (auto& txn_pair : txn_map) {
        if (txn_pair.first != current_txn->get_transaction_id()) {
            auto write_set = txn_pair.second->get_write_set();
            for (auto& write_record : *write_set) {
                if (write_record->GetWriteType() == WType::INSERT_TUPLE &&
                    write_record->GetTableName() == table_name) {
                    return true;
                }
            }
        }
    }
    return false;  // 没有冲突
}

bool TransactionManager::CheckDuplicateInsertConflict(Transaction* current_txn, const std::string& table_name, const RmRecord& record) {
    if (concurrency_mode_ != ConcurrencyMode::MVCC) {
        return false;
    }

    std::unique_lock<std::mutex> lock(latch_);
    for (auto& txn_pair : txn_map) {
        if (txn_pair.first != current_txn->get_transaction_id()) {
            auto write_set = txn_pair.second->get_write_set();
            for (auto& write_record : *write_set) {
                if (write_record->GetWriteType() == WType::INSERT_TUPLE &&
                    write_record->GetTableName() == table_name) {
                    const auto& other_record = write_record->GetRecord();
                    if (record.size == other_record.size &&
                        memcmp(record.data, other_record.data, record.size) == 0) {
                        return true;
                    }
                }
            }
        }
    }
    return false;  // 没有冲突
}

bool TransactionManager::CheckSelfDuplicateInsert(Transaction* current_txn, const std::string& table_name, const RmRecord& record) {
    auto write_set = current_txn->get_write_set();
    for (auto& write_record : *write_set) {
        if (write_record->GetWriteType() == WType::INSERT_TUPLE &&
            write_record->GetTableName() == table_name) {
            const auto& other_record = write_record->GetRecord();
            if (record.size == other_record.size &&
                memcmp(record.data, other_record.data, record.size) == 0) {
                return true;
            }
        }
    }
    return false;  // 没有重复
}

/**
 * @brief 检查写入冲突
 * @param txn 当前事务
 * @param rid 要检查的记录ID
 * @return true表示存在写入冲突，false表示无冲突
 */
bool TransactionManager::CheckWriteConflict(Transaction* txn, Rid rid) {
    // 首先检查版本链中是否有其他事务正在进行的操作
    auto version_link = GetVersionLink(rid);
    if (version_link.has_value()) {
        if (version_link->in_progress_) {
            if (version_link->prev_.prev_txn_ != txn->get_transaction_id()) {
                return true;
            }
        } else {
            std::shared_lock<std::shared_mutex> lock(committed_undo_logs_mutex_);
            auto it = committed_undo_logs_.find(version_link->prev_.prev_txn_);
            if (it != committed_undo_logs_.end()) {
                if (it->second.commit_ts_ > txn->get_read_ts()) {
                    return true;
                }
            }
        }
    }
    
    // 检查其他活跃事务是否正在对同一记录进行写操作
    std::unique_lock<std::mutex> lock(latch_);
    for (auto& txn_pair : txn_map) {
        if (txn_pair.first != txn->get_transaction_id()) {
            auto write_set = txn_pair.second->get_write_set();
            for (auto& write_record : *write_set) {
                if (write_record->GetRid() == rid && 
                    (write_record->GetWriteType() == WType::DELETE_TUPLE ||
                     write_record->GetWriteType() == WType::UPDATE_TUPLE ||
                     write_record->GetWriteType() == WType::DELETE_INTENT)) {
                    return true;
                }
            }
        }
    }
    
    return false;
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

    undo_log.modified_fields_.resize(old_record.size, true);
    undo_log.tuple_test_ = new RmRecord(old_record);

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
            return findVisibleVersion(*undo_log.tuple_test_,
                                      VersionUndoLink::FromOptionalUndoLink(undo_log.prev_version_));
        }

        bool is_creator_visible = (undo_log.ts_ != INVALID_TIMESTAMP && undo_log.ts_ <= read_ts);

        if (is_creator_visible) {
            if (undo_log.operation_type_ == WType::DELETE_TUPLE) {
                return std::nullopt;
            }
            return record;
        } else {
            if (undo_log.operation_type_ == WType::INSERT_TUPLE) {
                return std::nullopt;
            }

            return findVisibleVersion(*undo_log.tuple_test_,
                                      VersionUndoLink::FromOptionalUndoLink(undo_log.prev_version_));
        }
    };

    auto version_link = GetVersionLink(rid);
    return findVisibleVersion(current_record, version_link);
}

bool TransactionManager::CheckTableDuplicateRecord(Transaction* current_txn, const std::string& table_name, const RmRecord& record) {
    auto table_handle = sm_manager_->fhs_.at(table_name).get();
    Context temp_context(lock_manager_, nullptr, current_txn);

    for (RmScan scan(table_handle); !scan.is_end(); scan.next()) {
        auto rid = scan.rid();
        auto current_record = table_handle->get_record(rid, &temp_context);

        if (concurrency_mode_ == ConcurrencyMode::MVCC) {
            auto visible_record = GetVisibleVersion(current_txn, rid, *current_record);
            if (visible_record.has_value()) {
                if (record.size == visible_record->size &&
                    memcmp(record.data, visible_record->data, record.size) == 0) {
                    return true;
                }
            }
        } else {
            if (record.size == current_record->size &&
                memcmp(record.data, current_record->data, record.size) == 0) {
                return true;
            }
        }
    }

    return false;  // 没有发现相同的记录
}