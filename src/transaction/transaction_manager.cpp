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
            // Snapshot Isolation: 使用当前最大已提交时间戳作为读时间戳
            // 这确保事务只能看到在其开始时刻已经提交的数据版本
            timestamp_t read_ts = last_commit_ts_.load();
            // 如果系统刚启动，还没有任何提交的事务，使用当前时间戳
            if (read_ts == 0) {
                read_ts = next_timestamp_.fetch_add(1);
            }
            txn->set_read_ts(read_ts);
            // 将事务的读时间戳添加到水位线中
            running_txns_.AddTxn(read_ts);
        } else {
            txn->set_start_ts(next_timestamp_.fetch_add(1));
        }
    }

    std::unique_lock<std::mutex> lock(latch_);
    txn_map[txn->get_transaction_id()] = txn;
    txn->set_prev_lsn(log_manager->add_log_to_buffer(new BeginLogRecord(txn->get_transaction_id())));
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

    // ============================ 新增修改：写操作结算 ============================
    // 在这里，我们分析事务的所有写操作，以处理那些“先插入后删除”的记录。
    if (concurrency_mode_ == ConcurrencyMode::MVCC) {
        std::map<Rid, WType> record_lifecycle;
        auto write_set = txn->get_write_set();

        // 1. 分析每条记录在本事务内的生命周期
        for (const auto& write_record : *write_set) {
            Rid rid = write_record->GetRid();
            WType write_type = write_record->GetWriteType();

            if (write_type == WType::INSERT_TUPLE) {
                record_lifecycle[rid] = WType::INSERT_TUPLE;
            } else if (write_type == WType::DELETE_TUPLE) {
                if (record_lifecycle.count(rid) && record_lifecycle[rid] == WType::INSERT_TUPLE) {
                    // 这条记录在本事务中被插入，然后又被删除。
                    // 我们用一个特殊标记（这里借用UPDATE_TUPLE）来标识它需要被物理删除。
                    record_lifecycle[rid] = WType::UPDATE_TUPLE; 
                } else {
                    record_lifecycle[rid] = WType::DELETE_TUPLE;
                }
            }
        }

        // 2. 对需要物理删除的记录执行操作
        for (const auto& pair : record_lifecycle) {
            if (pair.second == WType::UPDATE_TUPLE) { // 检查我们的特殊标记
                Rid rid_to_purge = pair.first;
                
                // 为了找到表句柄(RmFileHandle)，我们需要再次遍历写集合找到对应的WriteRecord
                for (const auto& write_record : *write_set) {
                    if (write_record->GetRid() == rid_to_purge && write_record->GetWriteType() == WType::INSERT_TUPLE) {
                        RmFileHandle* fh = sm_manager_->fhs_.at(write_record->GetTableName()).get();
                        
                        // 创建一个带有“强制物理删除”指令的特殊Context
                        Context physical_delete_context(nullptr, nullptr, nullptr);
                        physical_delete_context.force_physical_delete_ = true;
                        
                        // 调用delete_record，它会读懂Context中的指令并执行物理删除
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
        write_set->pop_front();
    }

    auto lock_set = txn->get_lock_set();
    for (auto lock_set_it : *lock_set) {
        lock_manager_->unlock(txn, lock_set_it);
    }
    lock_set->clear();
    txn->set_prev_lsn(log_manager->add_log_to_buffer(new CommitLogRecord(txn->get_transaction_id())));
    log_manager->flush_log_to_disk();
    txn->set_state(TransactionState::COMMITTED);

    // ============================ 修改开始 ============================
    // 在从全局事务表移除事务对象之前，将其撤销日志保存下来
    if (concurrency_mode_ == ConcurrencyMode::MVCC && txn->GetUndoLogNum() > 0) {
        // 1. 创建一个结构来保存提交后的信息
        CommittedUndoInfo info;
        info.commit_ts_ = txn->get_commit_ts();
        
        // 2. 从事务对象中“取走”撤销日志。
        // 这需要您已在 Transaction 类中实现 TakeUndoLogs 方法
        info.undo_logs_ = txn->TakeUndoLogs(); 
        
        // 3. 在写锁的保护下，将信息存入 committed_undo_logs_ 表
        std::unique_lock<std::shared_mutex> lock(committed_undo_logs_mutex_);
        committed_undo_logs_[txn->get_transaction_id()] = std::move(info);
    }
    // ============================= 修改结束 =============================


    // 从全局事务表中移除事务
    std::unique_lock<std::mutex> lock(latch_);
    txn_map.erase(txn->get_transaction_id());
    lock.unlock();

    // GC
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
                char* current_record_data = fh->get_record(write_record->GetRid(), context).get()->data;
                fh->update_record(write_record->GetRid(), write_record_data, context);

                // // 下面是索引
                TabMeta tab = sm_manager_->db_.get_table(write_record->GetTableName());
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
    txn->set_prev_lsn(log_manager->add_log_to_buffer(new AbortLogRecord(txn->get_transaction_id())));
    log_manager->flush_log_to_disk();
    txn->set_state(TransactionState::ABORTED);

    // 从全局事务表中移除事务
    std::unique_lock<std::mutex> lock(latch_);
    txn_map.erase(txn->get_transaction_id());
    lock.unlock();
}

// MVCC相关函数实现

/**
 * @brief 更新一个撤销链接，该链接将表堆元组与第一个撤销日志连接起来
 * @param rid 记录标识符，包含页号和槽号
 * @param prev_link 新的撤销链接，如果为nullopt则删除链接
 * @param check 可选的检查函数，用于验证当前链接状态
 * @return 更新成功返回true，检查失败返回false
 */
bool TransactionManager::UpdateUndoLink(Rid rid, std::optional<UndoLink> prev_link,
                                        std::function<bool(std::optional<UndoLink>)>&& check) {
    // 获取页面版本信息，使用共享锁保护读取操作
    std::shared_lock<std::shared_mutex> version_lock(version_info_mutex_);
    auto page_iter = version_info_.find(rid.page_no);

    // 如果页面版本信息不存在，需要创建新的页面版本信息
    if (page_iter == version_info_.end()) {
        version_lock.unlock();  // 释放共享锁
        // 获取独占锁来创建新的页面版本信息
        std::unique_lock<std::shared_mutex> version_write_lock(version_info_mutex_);
        version_info_[rid.page_no] = std::make_shared<PageVersionInfo>();
        page_iter = version_info_.find(rid.page_no);
        version_write_lock.unlock();  // 释放独占锁
        version_lock.lock();          // 重新获取共享锁
    }

    auto page_version_info = page_iter->second;
    version_lock.unlock();  // 释放版本信息锁

    // 获取页面级别的独占锁来修改版本链接
    std::unique_lock<std::shared_mutex> page_lock(page_version_info->mutex_);
    auto slot_iter = page_version_info->prev_version_.find(rid.slot_no);

    // 获取当前的撤销链接
    std::optional<UndoLink> current_link = std::nullopt;
    if (slot_iter != page_version_info->prev_version_.end()) {
        current_link = slot_iter->second.prev_;
    }

    // 如果提供了检查函数，先进行检查
    // 检查函数可以验证当前状态是否满足更新条件
    if (check && !check(current_link)) {
        return false;  // 检查失败，不进行更新
    }

    // 更新撤销链接
    if (prev_link.has_value()) {
        // 设置新的撤销链接，标记为进行中状态
        page_version_info->prev_version_[rid.slot_no] = VersionUndoLink{*prev_link, true};
    } else {
        // 删除撤销链接（通常在事务回滚时使用）
        page_version_info->prev_version_.erase(rid.slot_no);
    }

    return true;  // 更新成功
}

/**
 * @brief 更新版本链接，包含撤销链接和进行中状态标记
 * @param rid 记录标识符，包含页号和槽号
 * @param prev_version 新的版本链接，包含撤销链接和状态信息
 * @param check 可选的检查函数，用于验证当前版本链接状态
 * @return 更新成功返回true，检查失败返回false
 */
bool TransactionManager::UpdateVersionLink(Rid rid, std::optional<VersionUndoLink> prev_version,
                                           std::function<bool(std::optional<VersionUndoLink>)>&& check) {
    // 获取页面版本信息，使用共享锁保护读取操作
    std::shared_lock<std::shared_mutex> version_lock(version_info_mutex_);
    auto page_iter = version_info_.find(rid.page_no);

    // 如果页面版本信息不存在，需要创建新的页面版本信息
    if (page_iter == version_info_.end()) {
        version_lock.unlock();  // 释放共享锁
        // 获取独占锁来创建新的页面版本信息
        std::unique_lock<std::shared_mutex> version_write_lock(version_info_mutex_);
        version_info_[rid.page_no] = std::make_shared<PageVersionInfo>();
        page_iter = version_info_.find(rid.page_no);
        version_write_lock.unlock();  // 释放独占锁
        version_lock.lock();          // 重新获取共享锁
    }

    auto page_version_info = page_iter->second;
    version_lock.unlock();  // 释放版本信息锁

    // 获取页面级别的独占锁来修改版本链接
    std::unique_lock<std::shared_mutex> page_lock(page_version_info->mutex_);
    auto slot_iter = page_version_info->prev_version_.find(rid.slot_no);

    // 获取当前的版本链接（包含撤销链接和状态信息）
    std::optional<VersionUndoLink> current_version = std::nullopt;
    if (slot_iter != page_version_info->prev_version_.end()) {
        current_version = slot_iter->second;
    }

    // 如果提供了检查函数，先进行检查
    // 检查函数可以验证当前版本状态是否满足更新条件
    if (check && !check(current_version)) {
        return false;  // 检查失败，不进行更新
    }

    // 更新版本链接
    if (prev_version.has_value()) {
        // 设置新的版本链接（包含撤销链接和进行中状态）
        page_version_info->prev_version_[rid.slot_no] = *prev_version;
    } else {
        // 删除版本链接（通常在事务回滚或垃圾回收时使用）
        page_version_info->prev_version_.erase(rid.slot_no);
    }

    return true;  // 更新成功
}

/**
 * @brief 获取表堆元组的第一个撤销日志链接
 * @param rid 记录标识符，包含页号和槽号
 * @return 撤销链接，如果不存在则返回nullopt
 */
std::optional<UndoLink> TransactionManager::GetUndoLink(Rid rid) {
    // 获取页面版本信息的共享锁
    std::shared_lock<std::shared_mutex> version_lock(version_info_mutex_);
    auto page_iter = version_info_.find(rid.page_no);

    // 如果页面版本信息不存在，说明该页面没有任何版本历史
    if (page_iter == version_info_.end()) {
        return std::nullopt;
    }

    auto page_version_info = page_iter->second;
    version_lock.unlock();  // 释放版本信息锁

    // 获取页面级别的共享锁来读取版本链接
    std::shared_lock<std::shared_mutex> page_lock(page_version_info->mutex_);
    auto slot_iter = page_version_info->prev_version_.find(rid.slot_no);

    // 如果找到了版本链接，返回其中的撤销链接部分
    if (slot_iter != page_version_info->prev_version_.end()) {
        return slot_iter->second.prev_;  // 返回撤销链接
    }

    return std::nullopt;  // 没有找到版本链接
}

/**
 * @brief 获取表堆元组的完整版本链接信息
 * @param rid 记录标识符，包含页号和槽号
 * @return 版本链接，包含撤销链接和进行中状态，如果不存在则返回nullopt
 */
std::optional<VersionUndoLink> TransactionManager::GetVersionLink(Rid rid) {
    // 获取页面版本信息的共享锁
    std::shared_lock<std::shared_mutex> version_lock(version_info_mutex_);
    auto page_iter = version_info_.find(rid.page_no);

    // 如果页面版本信息不存在，说明该页面没有任何版本历史
    if (page_iter == version_info_.end()) {
        return std::nullopt;
    }

    auto page_version_info = page_iter->second;
    version_lock.unlock();  // 释放版本信息锁

    // 获取页面级别的共享锁来读取版本链接
    std::shared_lock<std::shared_mutex> page_lock(page_version_info->mutex_);
    auto slot_iter = page_version_info->prev_version_.find(rid.slot_no);

    // 如果找到了版本链接，返回完整的版本链接信息
    if (slot_iter != page_version_info->prev_version_.end()) {
        return slot_iter->second;  // 返回完整的版本链接（包含撤销链接和状态）
    }

    return std::nullopt;  // 没有找到版本链接
}

/**
 * @brief 安全地访问事务撤销日志缓冲区并获取撤销日志
 * @param link 撤销链接，包含事务ID和日志索引
 * @return 撤销日志，如果事务不存在或索引无效则返回nullopt
 */
std::optional<UndoLog> TransactionManager::GetUndoLogOptional(UndoLink link) {
    // // 检查撤销链接是否有效
    // if (!link.IsValid()) {
    //     return std::nullopt;  // 无效链接
    // }

    // // 获取事务映射表的锁来查找事务
    // std::unique_lock<std::mutex> lock(latch_);
    // auto txn_iter = txn_map.find(link.prev_txn_);

    // // 如果事务不存在（可能已经提交或回滚），返回nullopt
    // if (txn_iter == txn_map.end()) {
    //     return std::nullopt;
    // }

    // Transaction* txn = txn_iter->second;
    // lock.unlock();  // 释放锁，避免长时间持有

    // // 检查日志索引是否在有效范围内
    // if (link.prev_log_idx_ >= static_cast<int>(txn->GetUndoLogNum())) {
    //     return std::nullopt;  // 索引超出范围
    // }

    // // 返回指定索引的撤销日志
    // return txn->GetUndoLog(link.prev_log_idx_);
    if (!link.IsValid()) {
        return std::nullopt;
    }

    // 1. 检查活跃事务 (当前逻辑)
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

    // 2. 如果没找到，则检查已提交的事务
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
 * @brief 访问事务撤销日志缓冲区并获取撤销日志（强制版本）
 * @param link 撤销链接，包含事务ID和日志索引
 * @return 撤销日志
 * @throws std::runtime_error 如果撤销链接无效或事务不存在
 */
UndoLog TransactionManager::GetUndoLog(UndoLink link) {
    // 尝试获取撤销日志
    auto undo_log = GetUndoLogOptional(link);

    // 如果获取失败，抛出异常
    if (!undo_log.has_value()) {
        throw std::runtime_error("Invalid undo log link");
    }

    return *undo_log;  // 返回撤销日志
}

/**
 * @brief 获取系统中的最低读时间戳（水位线）
 * 水位线表示系统中所有活跃事务的最小读时间戳，
 * 用于垃圾回收时确定哪些版本可以安全删除
 * @return 最低读时间戳
 */
timestamp_t TransactionManager::GetWatermark() {
    return running_txns_.GetWatermark();  // 从活跃事务管理器获取水位线
}

/**
 * @brief 垃圾回收函数（当前被注释掉）
 * 用于清理不再需要的版本信息，释放内存空间
 * 只有当所有活跃事务都不再需要访问某个版本时，该版本才能被安全回收
 *
 * 工作原理：
 * 1. 获取当前系统的水位线（最小读时间戳）
 * 2. 遍历所有页面的版本信息
 * 3. 对于每个版本，检查其时间戳是否小于水位线
 * 4. 如果小于水位线，说明没有事务会再访问该版本，可以安全删除
 *
 * 注意：此函数目前被注释掉，可能是因为：
 * - 垃圾回收策略还在完善中
 * - 需要更复杂的回收逻辑
 * - 性能考虑，暂时禁用自动回收
 */
void TransactionManager::GarbageCollection() {
    // 获取系统水位线，表示所有活跃事务的最小读时间戳
    timestamp_t watermark = GetWatermark();

    // 获取版本信息的独占锁，确保回收过程中不会有并发修改
    std::unique_lock<std::shared_mutex> version_lock(version_info_mutex_);

    // 遍历所有页面的版本信息
    for (auto& page_pair : version_info_) {
        auto page_version_info = page_pair.second;
        // 获取页面级别的独占锁
        std::unique_lock<std::shared_mutex> page_lock(page_version_info->mutex_);

        // 遍历页面中所有槽位的版本链
        for (auto slot_iter = page_version_info->prev_version_.begin();
             slot_iter != page_version_info->prev_version_.end();) {
            // 检查版本链中的撤销日志是否可以被回收
            auto& version_link = slot_iter->second;
            if (version_link.prev_.IsValid()) {
                // 获取撤销日志信息
                auto undo_log = GetUndoLogOptional(version_link.prev_);
                // 如果撤销日志的时间戳小于水位线，说明没有事务会再访问
                if (undo_log.has_value() && undo_log->ts_ < watermark) {
                    // 可以安全回收这个版本
                    slot_iter = page_version_info->prev_version_.erase(slot_iter);
                    continue;  // 继续处理下一个版本
                }
            }
            ++slot_iter;  // 移动到下一个槽位
        }
    }
}

/**
 * @brief 检查写入冲突，用于MVCC快照隔离
 * 支持递归检查版本链，确保在多层版本链中正确检测冲突
 * @param txn 当前事务
 * @param rid 要检查的记录ID
 * @return true表示存在写入冲突，false表示无冲突
 */
bool TransactionManager::CheckWriteConflict(Transaction* txn, Rid rid) {
    timestamp_t read_ts = txn->get_read_ts();
    
    // 递归检查版本链冲突的辅助函数
    std::function<bool(std::optional<VersionUndoLink>)> 
        checkConflictRecursive = [&](std::optional<VersionUndoLink> version_link) -> bool {
        
        // 检查版本链是否存在且有效
        if (!version_link.has_value() || !version_link->prev_.IsValid()) {
            return false;  // 无冲突：没有更多版本需要检查
        }
        
        // 检查是否为同一事务的操作
        if (version_link->prev_.prev_txn_ == txn->get_transaction_id()) {
            return false;  // 无冲突：同一事务可以多次修改自己的记录
        }
        
        // 获取撤销日志
        auto undo_log = GetUndoLogOptional(version_link->prev_);
        if (!undo_log.has_value()) {
            return false;  // 无冲突：无法获取撤销日志，保守处理为无冲突
        }
        
        // 情况1：检查未提交事务冲突
        if (version_link->in_progress_) {
            std::unique_lock<std::mutex> lock(latch_);  // 加锁保护txn_map访问
            // 检查创建该版本的事务是否仍在运行
            if (txn_map.find(version_link->prev_.prev_txn_) != txn_map.end()) {
                return true;  // 存在冲突：另一个未提交事务正在修改此记录
            }
            // 该事务已结束，继续检查更旧的版本
        } else {
            // 情况2：检查已提交事务冲突
            if (undo_log->ts_ != INVALID_TIMESTAMP && undo_log->ts_ > read_ts) {
                return true;  // 存在冲突：违反快照隔离的可重复读要求
            }
        }
        
        // 递归检查前一个版本
        if (undo_log->prev_version_.IsValid()) {
            VersionUndoLink prev_version_link{undo_log->prev_version_, false};
            return checkConflictRecursive(prev_version_link);
        }
        
        return false;  // 无冲突：已检查完整个版本链
    };
    
    // 获取记录的版本链信息，开始递归检查
    auto version_link = GetVersionLink(rid);
    return checkConflictRecursive(version_link);
}

/**
 * @brief 为MVCC创建撤销日志，记录修改前的数据状态
 * @param txn 当前事务指针
 * @param rid 被修改记录的标识符
 * @param old_record 修改前的记录数据
 * @param operation_type 操作类型（INSERT_TUPLE/DELETE_TUPLE/UPDATE_TUPLE）
 * @return 新创建的撤销链接
 */
UndoLink TransactionManager::CreateUndoLog(Transaction* txn, Rid rid, const RmRecord& old_record, WType operation_type) {
    // 创建新的撤销日志条目
    UndoLog undo_log;
    undo_log.operation_type_ = operation_type;  // 设置操作类型

    // 撤销日志的时间戳在事务提交时设置，这里先设置为无效时间戳
    // 这样可以区分已提交和未提交的撤销日志
    undo_log.ts_ = INVALID_TIMESTAMP;

    // 获取当前的版本链接作为前一个版本，构建版本链
    auto current_version_link = GetVersionLink(rid);
    if (current_version_link.has_value()) {
        // 将当前版本链接设置为新撤销日志的前一个版本
        undo_log.prev_version_ = current_version_link->prev_;
    }

    // 设置修改的字段标记（这里简化处理，假设所有字段都被修改）
    // 在实际实现中，可以根据具体修改的字段进行优化
    undo_log.modified_fields_.resize(old_record.size, true);

    // 复制旧记录数据，保存修改前的状态用于回滚
    undo_log.tuple_test_ = new RmRecord(old_record);

    // 将撤销日志添加到事务的撤销日志缓冲区中
    UndoLink undo_link = txn->AppendUndoLog(std::move(undo_log));

    // 更新版本链接，将新的撤销链接设置为当前记录的最新版本
    // 标记为进行中状态，表示事务尚未提交
    VersionUndoLink new_version_link{undo_link, true};
    UpdateVersionLink(rid, new_version_link);

    return undo_link;  // 返回新创建的撤销链接
}

/**
 * @brief 根据快照隔离原则读取元组的可见版本
 * 实现MVCC的核心读取逻辑，确保事务只能看到符合快照一致性的数据版本
 * 支持递归查找版本链，直到找到对当前事务可见的版本
 * @param txn 当前事务指针
 * @param rid 要读取的记录标识符
 * @param current_record 当前记录的最新数据
 * @return 对当前事务可见的记录版本，如果记录已被删除则返回nullopt
 */
// std::optional<RmRecord> TransactionManager::GetVisibleVersion(Transaction* txn, Rid rid, const RmRecord& current_record) {
//     timestamp_t read_ts = txn->get_read_ts();  // 获取事务的读时间戳
    
//     // 递归查找可见版本的辅助函数
//     std::function<std::optional<RmRecord>(const RmRecord&, std::optional<VersionUndoLink>)> 
//         findVisibleVersion = [&](const RmRecord& record, std::optional<VersionUndoLink> version_link) -> std::optional<RmRecord> {
        
//         // 情况1：如果没有版本链，说明记录从未被修改过
//         // 直接返回当前记录作为可见版本
//         if (!version_link.has_value() || !version_link->prev_.IsValid()) {
//             return record;
//         }
        
//         // 获取撤销日志
//         auto undo_log = GetUndoLogOptional(version_link->prev_);
//         if (!undo_log.has_value()) {
//             return record;  // 无法获取撤销日志，返回当前记录
//         }
        
//         // 情况2：检查是否由当前事务创建
//         if (version_link->prev_.prev_txn_ == txn->get_transaction_id()) {
//             // 根据操作类型判断当前事务执行的操作
//             if (undo_log->operation_type_ == WType::INSERT_TUPLE) {
//                 // 插入操作：当前事务插入的记录，对自己可见
//                 return record;
//             } else if (undo_log->operation_type_ == WType::DELETE_TUPLE) {
//                 // 删除操作：当前事务删除的记录，对自己不可见
//                 return std::nullopt;
//             } else if (undo_log->operation_type_ == WType::UPDATE_TUPLE) {
//                 // 更新操作：当前事务更新的记录，对自己可见（看到最新版本）
//                 return record;
//             }
//             return record;
//         }
        
//         // 情况3：检查是否由其他未提交事务创建
//         if (version_link->in_progress_) {
//             // 有其他事务正在修改，当前事务应该看到撤销日志中的旧版本
//             if (undo_log->operation_type_ == WType::INSERT_TUPLE) {
//                 // 其他事务正在插入，当前事务看不到未提交的插入
//                 return std::nullopt;
//             } else {
//                 // 其他事务正在删除或更新，递归查找更旧的版本
//                 if (undo_log->prev_version_.IsValid()) {
//                     // 构造前一个版本的链接信息，继续递归查找
//                     VersionUndoLink prev_version_link{undo_log->prev_version_, false};
//                     return findVisibleVersion(*undo_log->tuple_test_, prev_version_link);
//                 } else {
//                     // 没有更旧的版本，返回撤销日志中的数据
//                     return *undo_log->tuple_test_;
//                 }
//             }
//         }
        
//         // 情况4：最新版本已提交，需要检查提交时间戳与读时间戳的关系
//         if (undo_log->ts_ != INVALID_TIMESTAMP) {
//             if (undo_log->ts_ <= read_ts) {
//                 // 最新版本的提交时间戳小于等于读时间戳，该版本对当前事务可见
//                 return record;
//             } else {
//                 // 最新版本的提交时间戳大于读时间戳，该版本不可见
//                 // 需要递归查找更旧的版本
//                 if (undo_log->operation_type_ == WType::INSERT_TUPLE) {
//                     return std::nullopt;  // 插入操作的旧版本表示记录不存在
//                 }
                
//                 // 递归查找前一个版本
//                 if (undo_log->prev_version_.IsValid()) {
//                     // 构造前一个版本的链接信息，继续递归查找
//                     VersionUndoLink prev_version_link{undo_log->prev_version_, false};
//                     return findVisibleVersion(*undo_log->tuple_test_, prev_version_link);
//                 } else {
//                     // 没有更旧的版本，返回撤销日志中的数据
//                     return *undo_log->tuple_test_;
//                 }
//             }
//         }
        
//         // 默认情况：返回当前记录
//         return record;
//     };
    
//     // 获取记录的版本链信息，开始递归查找
//     auto version_link = GetVersionLink(rid);
//     return findVisibleVersion(current_record, version_link);
// }
std::optional<RmRecord> TransactionManager::GetVisibleVersion(Transaction* txn, Rid rid, const RmRecord& current_record) {
    timestamp_t read_ts = txn->get_read_ts();

    // --- 修改点 1: 统一的递归结构 ---
    // 旧逻辑可能使用多个分散的if-else来处理。
    // 新逻辑将所有判断封装在一个递归函数 findVisibleVersion 中，使整个流程更清晰、健壮。
    std::function<std::optional<RmRecord>(const RmRecord&, std::optional<VersionUndoLink>)> 
        findVisibleVersion = 
            [&](const RmRecord& record, std::optional<VersionUndoLink> version_link) -> std::optional<RmRecord> {

        // --- 修改点 2: 清晰的递归终止条件 ---
        // 这是递归的基础。如果版本链已经走完，说明传入的 record 就是最终可见的版本。
        if (!version_link.has_value() || !version_link->prev_.IsValid()) {
            return record;
        }

        auto creator_txn_id = version_link->prev_.prev_txn_;
        auto undo_log_opt = GetUndoLogOptional(version_link->prev_);
        
        if (!undo_log_opt.has_value()) {
            return record; 
        }
        const auto& undo_log = *undo_log_opt;

        // --- 修改点 3: 优先处理“读自己写” ---
        // 新增了明确的分支来处理事务读取自己所做修改的场景，逻辑更独立。
        if (creator_txn_id == txn->get_transaction_id()) {
            if (undo_log.operation_type_ == WType::DELETE_TUPLE) {
                return std::nullopt; // 自己删了就看不见
            }
            return record; // 自己插入或更新的，总能看见最新版
        }

        // --- 修改点 4: 核心判断逻辑的根本性改变 ---
        // 旧逻辑：可能依赖于 `in_progress_` 标志来判断事务是否“未提交”。
        // 新逻辑：不再使用 `in_progress_` 作为主要判断依据，而是定义了一个更准确的“可见性”概念。
        // 一个版本的创建者事务，只有“已提交”并且“提交时间戳早于等于我的读取时间戳”，才算可见。
        bool is_creator_visible = (undo_log.ts_ != INVALID_TIMESTAMP && undo_log.ts_ <= read_ts);

        if (is_creator_visible) {
            // 如果创建者可见，那么它所做的修改就是我们应该看到的状态。
            // 直接返回当前页面上的数据 `record` 即可，递归结束。
            return record;
        } else {
            // --- 修改点 5: 修正 Bug 的关键代码 ---
            // 如果创建者对我们不可见（因为它未提交或提交太晚），我们需要“撤销”它的操作。
            // 旧逻辑在这里出错：它没有正确处理一个“不可见的INSERT”操作，导致错误地看到了不该看的数据。
            // 新逻辑明确规定：如果一个INSERT操作对我们不可见，那整条记录就相当于不存在。
            if (undo_log.operation_type_ == WType::INSERT_TUPLE) {
                return std::nullopt;
            }

            // --- 修改点 6: 正确的递归回溯 ---
            // 对于不可见的 UPDATE 或 DELETE，我们需要根据撤销日志恢复到“修改前”的状态，
            // 然后带着这个“修改前”的状态，继续往更早的版本链回溯。
            return findVisibleVersion(*undo_log.tuple_test_,
                                      VersionUndoLink::FromOptionalUndoLink(undo_log.prev_version_));
        }
    };

    // 从版本链的头部开始进行递归判断
    auto version_link = GetVersionLink(rid);
    return findVisibleVersion(current_record, version_link);
}