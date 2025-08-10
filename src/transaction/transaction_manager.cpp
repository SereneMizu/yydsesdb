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

#include <algorithm>
#include <memory>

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
        // MV2PL模式使用快照隔离级别，结合锁机制
        txn = new Transaction(new_txn_id);
        txn->set_txn_mode(true);
        txn->set_state(TransactionState::DEFAULT);
    }

    txn->set_state(TransactionState::DEFAULT);
    // MV2PL模式需要时间戳管理
    timestamp_t begin_ts = next_timestamp_.fetch_add(1);
    txn->set_begin_ts(begin_ts);
    running_txns_.AddTxn(begin_ts);

    // 将事务加入全局事务表
    std::unique_lock<std::mutex> lock(latch_);
    txn_map[txn->get_transaction_id()] = txn;
    lock.unlock();

    // 为事务创建ReadView，实现快照隔离
    auto read_view = CreateReadView(txn);
    txn->SetReadView(read_view);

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
        // 在MV2PL模式下，写操作在执行时已经生效，这里只需要清理write_set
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

    // log_manager->flush_log_to_disk();
    txn->set_state(TransactionState::COMMITTED);

    // MV2PL模式需要分配提交时间戳并更新版本信息
    timestamp_t commit_ts = next_timestamp_.fetch_add(1);
    txn->set_commit_ts(commit_ts);
    last_commit_ts_.store(commit_ts);
    // 更新水位线的提交时间戳
    running_txns_.UpdateCommitTs(commit_ts);
    // 从运行事务水位线中移除事务
    running_txns_.RemoveTxn(txn->get_begin_ts());

    // 遍历事务的所有undo_log，更新提交时间戳
    size_t undo_log_num = txn->GetUndoLogNum();
    for (size_t i = 0; i < undo_log_num; i++) {
        UndoLog undo_log = txn->GetUndoLog(i);
        undo_log.ts_ = commit_ts;         // 设置提交时间戳
        txn->ModifyUndoLog(i, undo_log);  // 更新undo_log
    }

    // 遍历所有版本信息，将该事务创建的版本标记为已提交
    std::shared_lock<std::shared_mutex> version_guard(version_info_mutex_);
    for (auto& [page_id, page_version_info] : version_info_) {
        std::unique_lock<std::shared_mutex> page_guard(page_version_info->mutex_);
        for (auto& [slot_no, version_link] : page_version_info->prev_version_) {
            if (version_link.prev_.IsValid() &&
                version_link.prev_.prev_txn_ == txn->get_transaction_id() &&
                version_link.in_progress_) {
                version_link.in_progress_ = false;  // 标记为已提交
            }
        }
    }

    // 注意：不从txn_map中移除已提交的事务，因为快照隔离需要根据事务状态判断版本可见性
    // std::unique_lock<std::mutex> lock(latch_);
    // txn_map.erase(txn->get_transaction_id());
    // lock.unlock();

    // 增加commit计数器，每100次commit触发一次垃圾回收
    int current_commit_count = commit_count_.fetch_add(1) + 1;
    if (current_commit_count % GC_TRIGGER_THRESHOLD == 0) {
        // GarbageCollection();
    }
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

    // 第一步：使用WriteRecord回滚所有记录操作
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

    // 回滚记录写操作 - 使用WriteRecord进行物理回滚
    auto write_set = txn->get_write_set();
    while (!write_set->empty()) {
        WriteRecord* write_record = write_set->back();
        char* write_record_data = write_record->GetRecord().data;

        RmFileHandle* fh = sm_manager_->fhs_.at(write_record->GetTableName()).get();
        switch (write_record->GetWriteType()) {
            case WType::INSERT_TUPLE: {
                // 回滚插入：物理删除记录，传递nullptr避免创建新的MVCC版本链
                fh->delete_record(write_record->GetRid(), nullptr);
                break;
            }
            case WType::DELETE_TUPLE: {
                // 回滚删除：清理undolog之后自动可见，即回退删除操作
                // fh->insert_record(write_record->GetRid(), write_record_data);
                break;
            }
            case WType::UPDATE_TUPLE: {
                // 回滚更新：物理恢复原始数据，传递nullptr避免创建新的MVCC版本链
                fh->update_record(write_record->GetRid(), write_record_data, nullptr);
                break;
            }
        }

        delete write_record;  // 释放WriteRecord对象内存
        write_set->pop_back();
    }

    // 第二步：清理版本链，移除该事务创建的未提交版本
    std::shared_lock<std::shared_mutex> version_guard(version_info_mutex_);
    for (auto& [page_id, page_version_info] : version_info_) {
        std::unique_lock<std::shared_mutex> page_guard(page_version_info->mutex_);
        auto iter = page_version_info->prev_version_.begin();
        while (iter != page_version_info->prev_version_.end()) {
            auto& version_link = iter->second;
            if (version_link.prev_.IsValid() &&
                version_link.prev_.prev_txn_ == txn->get_transaction_id() &&
                version_link.in_progress_) {
                // 对于该事务创建的未提交版本，需要清理版本链
                auto undo_log_opt = GetUndoLogOptional(version_link.prev_);
                if (undo_log_opt.has_value()) {
                    auto& undo_log = undo_log_opt.value();
                    if (undo_log.prev_version_.IsValid()) {
                        // 恢复到前一个版本
                        version_link.prev_ = undo_log.prev_version_;
                        version_link.in_progress_ = false;
                        ++iter;
                    } else {
                        // 没有前一个版本，移除版本链
                        iter = page_version_info->prev_version_.erase(iter);
                    }
                } else {
                    // 无法获取撤销日志，直接移除版本链
                    iter = page_version_info->prev_version_.erase(iter);
                }
            } else {
                ++iter;
            }
        }
    }

    // 第三步：释放所有锁
    auto lock_set = txn->get_lock_set();
    // 创建锁集合的副本，避免在遍历时修改原集合导致迭代器失效
    std::unordered_set<LockDataId> lock_set_copy = *lock_set;
    for (auto& lock_set_it : lock_set_copy) {
        lock_manager_->unlock(txn, lock_set_it);
    }
    // lock_set在unlock中已经被清空，这里不需要再次清空

    // 第四步：从运行事务水位线中移除事务
    running_txns_.RemoveTxn(txn->get_begin_ts());

    // 第五步：更新事务状态
    txn->set_state(TransactionState::ABORTED);

    // 注意：不从txn_map中移除已中止的事务，因为快照隔离需要根据事务状态判断版本可见性
    // std::unique_lock<std::mutex> lock(latch_);
    // txn_map.erase(txn->get_transaction_id());
    // lock.unlock();

    // 增加abort计数器，每100次abort触发一次垃圾回收
    int current_abort_count = abort_count_.fetch_add(1) + 1;
    if (current_abort_count % GC_TRIGGER_THRESHOLD == 0) {
        // GarbageCollection();
    }
}

/**
 * @brief 为事务创建ReadView，用于MV2PL快照隔离
 * @param txn 当前事务
 * @return ReadView的共享指针
 */
std::shared_ptr<ReadView> TransactionManager::CreateReadView(Transaction* txn) {
    std::vector<txn_id_t> active_txns;
    txn_id_t min_active_txn_id = INVALID_TXN_ID;
    txn_id_t max_active_txn_id = INVALID_TXN_ID;

    // 获取当前所有活跃事务的ID
    std::unique_lock<std::mutex> lock(latch_);
    for (const auto& [txn_id, transaction] : txn_map) {
        // 排除当前事务，只考虑其他活跃事务
        if (txn_id != txn->get_transaction_id() &&
            transaction != nullptr &&
            (transaction->get_state() == TransactionState::DEFAULT ||
             transaction->get_state() == TransactionState::GROWING ||
             transaction->get_state() == TransactionState::SHRINKING)) {
            active_txns.push_back(txn_id);
        }
    }
    lock.unlock();

    // 对活跃事务ID进行排序，便于后续的二分查找
    std::sort(active_txns.begin(), active_txns.end());

    // 计算最小和最大活跃事务ID
    if (!active_txns.empty()) {
        min_active_txn_id = active_txns.front();
        max_active_txn_id = active_txns.back() + 1;  // +1确保范围正确
    } else {
        // 如果没有活跃事务，使用当前事务ID作为边界
        min_active_txn_id = txn->get_transaction_id();
        max_active_txn_id = txn->get_transaction_id();
    }

    return std::make_shared<ReadView>(txn->get_transaction_id(), active_txns,
                                      min_active_txn_id, max_active_txn_id);
}

/**
 * @brief 基于ReadView判断版本可见性
 * @param version_txn_id 版本对应的事务ID
 * @param version_commit_ts 版本的提交时间戳（保留参数以兼容现有调用）
 * @param current_txn 当前事务
 * @return true表示可见，false表示不可见
 */
bool TransactionManager::IsVisibleWithReadView(txn_id_t version_txn_id, timestamp_t version_commit_ts,
                                               Transaction* current_txn) const {
    if (current_txn == nullptr || !current_txn->HasReadView()) {
        return true;  // 如果没有ReadView，默认可见
    }

    auto read_view = current_txn->GetReadView();

    // 只使用基于事务ID的判断
    return read_view->IsVisible(version_txn_id);
}

// MVCC相关方法实现
bool TransactionManager::UpdateUndoLink(Rid rid, std::optional<UndoLink> prev_link,
                                        std::function<bool(std::optional<UndoLink>)>&& check) {
    // 获取页面版本信息
    std::shared_lock<std::shared_mutex> version_guard(version_info_mutex_);
    auto page_version_info_iter = version_info_.find(rid.page_no);
    if (page_version_info_iter == version_info_.end()) {
        version_guard.unlock();
        std::unique_lock<std::shared_mutex> version_write_guard(version_info_mutex_);
        version_info_[rid.page_no] = std::make_shared<PageVersionInfo>();
        page_version_info_iter = version_info_.find(rid.page_no);
        version_write_guard.unlock();
        version_guard.lock();
    }
    auto page_version_info = page_version_info_iter->second;
    version_guard.unlock();

    std::unique_lock<std::shared_mutex> page_guard(page_version_info->mutex_);
    auto version_iter = page_version_info->prev_version_.find(rid.slot_no);
    std::optional<UndoLink> current_link = std::nullopt;
    if (version_iter != page_version_info->prev_version_.end()) {
        current_link = version_iter->second.prev_;
    }

    if (check && !check(current_link)) {
        return false;
    }

    if (prev_link.has_value()) {
        page_version_info->prev_version_[rid.slot_no] = VersionUndoLink{*prev_link, true};
    } else {
        page_version_info->prev_version_.erase(rid.slot_no);
    }

    return true;
}

bool TransactionManager::UpdateVersionLink(Rid rid, std::optional<VersionUndoLink> prev_version,
                                           std::function<bool(std::optional<VersionUndoLink>)>&& check) {
    // 获取页面版本信息
    std::shared_lock<std::shared_mutex> version_guard(version_info_mutex_);
    auto page_version_info_iter = version_info_.find(rid.page_no);
    if (page_version_info_iter == version_info_.end()) {
        version_guard.unlock();
        std::unique_lock<std::shared_mutex> version_write_guard(version_info_mutex_);
        version_info_[rid.page_no] = std::make_shared<PageVersionInfo>();
        page_version_info_iter = version_info_.find(rid.page_no);
        version_write_guard.unlock();
        version_guard.lock();
    }
    auto page_version_info = page_version_info_iter->second;
    version_guard.unlock();

    std::unique_lock<std::shared_mutex> page_guard(page_version_info->mutex_);
    auto version_iter = page_version_info->prev_version_.find(rid.slot_no);
    std::optional<VersionUndoLink> current_version = std::nullopt;
    if (version_iter != page_version_info->prev_version_.end()) {
        current_version = version_iter->second;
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

std::optional<UndoLink> TransactionManager::GetUndoLink(Rid rid) {
    std::shared_lock<std::shared_mutex> version_guard(version_info_mutex_);
    auto page_version_info_iter = version_info_.find(rid.page_no);
    if (page_version_info_iter == version_info_.end()) {
        return std::nullopt;
    }
    auto page_version_info = page_version_info_iter->second;
    version_guard.unlock();

    std::shared_lock<std::shared_mutex> page_guard(page_version_info->mutex_);
    auto version_iter = page_version_info->prev_version_.find(rid.slot_no);
    if (version_iter == page_version_info->prev_version_.end()) {
        return std::nullopt;
    }

    return version_iter->second.prev_;
}

std::optional<VersionUndoLink> TransactionManager::GetVersionLink(Rid rid) {
    std::shared_lock<std::shared_mutex> version_guard(version_info_mutex_);
    auto page_version_info_iter = version_info_.find(rid.page_no);
    if (page_version_info_iter == version_info_.end()) {
        return std::nullopt;
    }
    auto page_version_info = page_version_info_iter->second;
    version_guard.unlock();

    std::shared_lock<std::shared_mutex> page_guard(page_version_info->mutex_);
    auto version_iter = page_version_info->prev_version_.find(rid.slot_no);
    if (version_iter == page_version_info->prev_version_.end()) {
        return std::nullopt;
    }

    return version_iter->second;
}

std::optional<UndoLog> TransactionManager::GetUndoLogOptional(UndoLink link) {
    if (!link.IsValid()) {
        return std::nullopt;
    }

    std::unique_lock<std::mutex> lock(latch_);
    auto txn_iter = txn_map.find(link.prev_txn_);
    if (txn_iter == txn_map.end()) {
        return std::nullopt;
    }
    auto txn = txn_iter->second;
    lock.unlock();

    if (link.prev_log_idx_ >= static_cast<int>(txn->GetUndoLogNum())) {
        return std::nullopt;
    }

    return txn->GetUndoLog(link.prev_log_idx_);
}

UndoLog TransactionManager::GetUndoLog(UndoLink link) {
    auto undo_log = GetUndoLogOptional(link);
    if (!undo_log.has_value()) {
        throw std::runtime_error("Invalid undo link");
    }
    return *undo_log;
}

timestamp_t TransactionManager::GetWatermark() {
    return running_txns_.GetWatermark();
}

/**
 * @description: 检查事务是否可以立即清理（纯INSERT操作）
 * @param {Transaction*} txn 事务指针
 * @return {bool} 是否可以立即清理
 */
bool TransactionManager::CanImmediateClean(Transaction* txn) {
    // 检查事务的写操作集合
    auto write_set = txn->get_write_set();

    // 检查所有写操作是否都是INSERT
    for (const auto& write_record : *write_set) {
        if (write_record->GetWriteType() != WType::INSERT_TUPLE) {
            return false;  // 包含非INSERT操作，不能立即清理
        }
    }

    return true;  // 所有操作都是INSERT，可以立即清理
}

/**
 * @description: 清理指定事务的版本链
 * @param {txn_id_t} txn_id 事务ID
 * @param {timestamp_t} watermark 水位线时间戳
 */
void TransactionManager::CleanupTransactionVersions(txn_id_t txn_id, timestamp_t watermark) {
    // 收集需要清理的页面版本信息的智能指针，避免重新获取全局锁
    std::vector<std::pair<std::shared_ptr<PageVersionInfo>, std::vector<int>>> pages_to_clean;
    
    {
        std::shared_lock<std::shared_mutex> version_guard(version_info_mutex_);
        for (auto& [page_id, page_version_info] : version_info_) {
            std::shared_lock<std::shared_mutex> page_guard(page_version_info->mutex_);
            
            std::vector<int> slots_to_clean;
            for (auto& [slot_no, version_link] : page_version_info->prev_version_) {
                if (version_link.prev_.IsValid() && version_link.prev_.prev_txn_ == txn_id) {
                    // 在持有锁的情况下直接检查undo log，避免后续重新获取锁
                    // 这里不调用GetUndoLogOptional，而是直接访问事务的undo log
                    bool should_clean = false;
                    
                    // 直接检查事务状态和时间戳
                    std::unique_lock<std::mutex> txn_lock(latch_);
                    auto txn_iter = txn_map.find(txn_id);
                    if (txn_iter != txn_map.end()) {
                        auto txn = txn_iter->second;
                        if (txn->get_state() == TransactionState::COMMITTED && 
                            txn->get_commit_ts() < watermark) {
                            should_clean = true;
                        }
                    }
                    txn_lock.unlock();
                    
                    if (should_clean) {
                        slots_to_clean.push_back(slot_no);
                    }
                }
            }
            
            if (!slots_to_clean.empty()) {
                pages_to_clean.emplace_back(page_version_info, std::move(slots_to_clean));
            }
        }
    }
    
    // 直接在页面级别进行清理，避免重新获取全局锁
    for (auto& [page_version_info, slots_to_clean] : pages_to_clean) {
        std::unique_lock<std::shared_mutex> page_guard(page_version_info->mutex_);
        
        for (int slot_no : slots_to_clean) {
            page_version_info->prev_version_.erase(slot_no);
        }
    }
}

void TransactionManager::GarbageCollection() {
    // 获取当前水位线
    timestamp_t watermark = GetWatermark();

    // 分层清理策略：立即清理纯INSERT事务，延迟清理包含UPDATE/DELETE的事务
    std::vector<txn_id_t> txns_to_clean;

    // 遍历已提交的事务，根据操作类型决定清理策略
    std::unique_lock<std::mutex> lock(latch_);
    for (auto it = txn_map.begin(); it != txn_map.end(); ++it) {
        auto txn = it->second;
        if (txn->get_state() == TransactionState::COMMITTED) {
            txn_id_t txn_id = txn->get_transaction_id();

            // 检查事务是否可以立即清理（纯INSERT操作）
            bool can_immediate_clean = CanImmediateClean(txn);

            if (can_immediate_clean) {
                // 纯INSERT事务可以立即清理
                txns_to_clean.push_back(txn_id);
            } else {
                // 包含UPDATE/DELETE的事务需要等待水位线确认
                auto txn_commit_ts = txn->get_commit_ts();
                if (txn_commit_ts < watermark) {
                    txns_to_clean.push_back(txn_id);
                }
            }
        }
    }
    lock.unlock();

    // 执行实际的版本链清理
    for (txn_id_t txn_id : txns_to_clean) {
        CleanupTransactionVersions(txn_id, watermark);
    }
}

/**
 * @brief 获取指定记录的可见版本
 * @param rid 记录标识符
 * @param txn 当前事务
 * @param file_handle 文件句柄
 * @return 可见的记录版本，如果不存在则返回nullptr
 */
std::unique_ptr<RmRecord> TransactionManager::GetVisibleVersion(const Rid& rid, Transaction* txn, const RmRecord& record) {
    if (txn == nullptr) {
        // Non-MVCC mode, return the record directly
        return std::make_unique<RmRecord>(record);
    }

    timestamp_t begin_ts = txn->get_begin_ts();
    auto version_link_opt = GetVersionLink(rid);

    // If no version history, assume the record on page is visible.
    if (!version_link_opt.has_value() || !version_link_opt->prev_.IsValid()) {
        return std::make_unique<RmRecord>(record);
    }

    // Start with the version on the page and undo invisible changes.
    std::unique_ptr<RmRecord> record_snapshot = std::make_unique<RmRecord>(record);
    UndoLink current_link = version_link_opt->prev_;

    while (current_link.IsValid()) {
        auto undo_log_opt = GetUndoLogOptional(current_link);
        if (!undo_log_opt.has_value()) {
            return nullptr;  // Should not happen
        }
        auto& undo_log = undo_log_opt.value();
        Transaction* version_txn = get_transaction(current_link.prev_txn_);

        // 使用ReadView进行可见性判断
        bool is_visible = false;
        if (version_txn != nullptr) {
            if (version_txn->get_transaction_id() == txn->get_transaction_id()) {
                // 自己的修改总是可见
                is_visible = true;
            } else if (txn->HasReadView()) {
                // 使用ReadView判断可见性
                is_visible = IsVisibleWithReadView(version_txn->get_transaction_id(),
                                                   version_txn->get_commit_ts(), txn);
            } else {
                // 回退到原有逻辑
                is_visible = (version_txn->get_state() == TransactionState::COMMITTED &&
                              version_txn->get_commit_ts() < begin_ts);
            }
        }

        if (is_visible) {
            // Found the first visible version. The snapshot we've reconstructed is the correct one.
            if (undo_log.is_deleted_) {
                return nullptr;
            }
            return record_snapshot;
        }

        // Version is not visible, so undo it.
        if (undo_log.old_record_ != nullptr) {
            record_snapshot = std::make_unique<RmRecord>(*undo_log.old_record_);
        } else {
            // This was an invisible INSERT. The state before was "doesn't exist".
            return nullptr;
        }

        current_link = undo_log.prev_version_;
    }

    // If we went through the whole chain, all versions were invisible.
    // The snapshot now holds the state from before the oldest undo log. Assume this is visible.
    return record_snapshot;
}

/**
 * @brief 判断指定记录是否对当前事务可见
 * @param rid 记录标识符
 * @param txn 当前事务
 * @return 如果记录可见返回true，否则返回false
 */
bool TransactionManager::IsRecordVisible(const Rid& rid, Transaction* txn) {
    if (txn == nullptr) {
        return true;  // Non-MVCC mode, all records are visible
    }

    timestamp_t begin_ts = txn->get_begin_ts();
    auto version_link_opt = GetVersionLink(rid);

    // If no version history, assume the record is visible.
    if (!version_link_opt.has_value() || !version_link_opt->prev_.IsValid()) {
        return true;
    }

    UndoLink current_link = version_link_opt->prev_;

    while (current_link.IsValid()) {
        auto undo_log_opt = GetUndoLogOptional(current_link);
        if (!undo_log_opt.has_value()) {
            return false;  // Should not happen
        }
        auto& undo_log = undo_log_opt.value();
        Transaction* version_txn = get_transaction(current_link.prev_txn_);

        // 使用ReadView进行可见性判断
        bool is_visible = false;
        if (version_txn != nullptr) {
            if (version_txn->get_transaction_id() == txn->get_transaction_id()) {
                // 自己的修改总是可见
                is_visible = true;
            } else if (txn->HasReadView()) {
                // 使用ReadView判断可见性
                is_visible = IsVisibleWithReadView(version_txn->get_transaction_id(),
                                                   version_txn->get_commit_ts(), txn);
            } else {
                // 回退到原有逻辑
                is_visible = (version_txn->get_state() == TransactionState::COMMITTED &&
                              version_txn->get_commit_ts() < begin_ts);
            }
        }

        if (is_visible) {
            // Found the first visible version.
            return !undo_log.is_deleted_;
        }

        current_link = undo_log.prev_version_;
    }

    // If we went through the whole chain, all versions were invisible.
    // Assume the record is visible.
    return true;
}
