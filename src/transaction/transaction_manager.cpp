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
#include <cassert>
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
    // 修复：确保事务开始过程的原子性
    // 1. 判断传入事务参数是否为空指针
    // 2. 如果为空指针，创建新事务
    // 3. 把开始事务加入到全局事务表中
    // 4. 返回当前事务指针
    // 如果需要支持MVCC请在上述过程中添加代码
    
    // 原子性地创建和初始化事务
    std::unique_lock<std::mutex> lock(latch_);
    
    if (txn == nullptr) {
        txn_id_t new_txn_id = next_txn_id_.fetch_add(1);
        // MV2PL模式使用快照隔离级别，结合锁机制
        txn = new Transaction(new_txn_id);
        txn->set_txn_mode(true);
    }

    // 确保事务状态设置的原子性
    txn->set_state(TransactionState::DEFAULT);
    
    // MV2PL模式需要时间戳管理
    timestamp_t begin_ts = next_timestamp_.fetch_add(1);
    txn->set_begin_ts(begin_ts);
    running_txns_.AddTxn(begin_ts);

    // 原子性地将事务加入全局事务表和活跃事务集合
    txn_map[txn->get_transaction_id()] = txn;
    AddActiveTxn(txn->get_transaction_id());
    
    // 为事务创建ReadView，实现快照隔离
    auto read_view = CreateReadView(txn);
    txn->SetReadView(read_view);
    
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
    auto write_set = txn->get_write_set();
    while (!(write_set->empty())) {
        // 在MV2PL模式下，写操作在执行时已经生效，这里只需要清理write_set
        WriteRecord* write_record = write_set->front();
        write_set->pop_front();
        delete write_record;  // 释放WriteRecord对象内存
    }

    // 创建锁集合的副本，避免在遍历时修改原集合导致迭代器失效
    std::unordered_set<LockDataId> lock_set_copy = txn->get_lock_set_copy();
    for (auto& lock_set_it : lock_set_copy) {
        lock_manager_->unlock(txn, lock_set_it);
    }
    // lock_set在unlock中已经被清空，这里不需要再次清空

    // log_manager->flush_log_to_disk();
    
    // MV2PL模式需要分配提交时间戳并更新版本信息
    timestamp_t commit_ts = next_timestamp_.fetch_add(1);
    txn->set_commit_ts(commit_ts);
    last_commit_ts_.store(commit_ts);
    
    // 原子性操作：先更新版本链，再更新事务状态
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
    
    // 确保版本链更新完成后再更新事务状态
    txn->set_state(TransactionState::COMMITTED);
    
    // 更新水位线的提交时间戳
    running_txns_.UpdateCommitTs(commit_ts);
    // 从运行事务水位线中移除事务
    running_txns_.RemoveTxn(txn->get_begin_ts());

    // 注意：不从txn_map中移除已提交的事务，因为快照隔离需要根据事务状态判断版本可见性
    // std::unique_lock<std::mutex> lock(latch_);
    // txn_map.erase(txn->get_transaction_id());
    // lock.unlock();
    RemoveActiveTxn(txn->get_transaction_id());

    // 增加commit计数器，降低GC触发阈值以更频繁地清理过期版本
    int current_commit_count = commit_count_.fetch_add(1) + 1;
    // 修复：降低GC触发阈值从100到20，更频繁地清理
    const int OPTIMIZED_GC_THRESHOLD = 20;
    if (current_commit_count % OPTIMIZED_GC_THRESHOLD == 0) {
        GarbageCollection();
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
                // 回滚删除：在MVCC中，删除操作是逻辑删除，通过版本链管理
                // 回滚时不需要物理操作，版本链清理会自动恢复记录的可见性
                // 删除操作的回滚完全依赖于版本链的清理机制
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
    // 遍历所有版本信息，查找属于当前事务的未提交版本并进行清理
    std::shared_lock<std::shared_mutex> version_guard(version_info_mutex_);
    for (auto& [page_id, page_version_info] : version_info_) {
        std::unique_lock<std::shared_mutex> page_guard(page_version_info->mutex_);
        auto iter = page_version_info->prev_version_.begin();
        while (iter != page_version_info->prev_version_.end()) {
            auto& version_link = iter->second;
            
            // 检查版本链头部是否属于当前事务且处于未提交状态
            if (version_link.prev_.IsValid() && 
                version_link.prev_.prev_txn_ == txn->get_transaction_id() &&
                version_link.in_progress_) {
                
                // 获取该版本的UndoLog
                auto undo_log_opt = GetUndoLogOptional(version_link.prev_);
                if (undo_log_opt.has_value()) {
                    auto& undo_log = undo_log_opt.value();
                    
                    // 恢复到前一个版本
                    if (undo_log.prev_version_.IsValid()) {
                        version_link.prev_ = undo_log.prev_version_;
                        version_link.in_progress_ = false;
                        ++iter;
                    } else {
                        // 没有前一个版本，移除整个版本链条目
                        iter = page_version_info->prev_version_.erase(iter);
                    }
                } else {
                    // 无法获取UndoLog，直接移除版本链条目
                    iter = page_version_info->prev_version_.erase(iter);
                }
            } else {
                ++iter;
            }
        }
    }

    // 第三步：释放所有锁
    // 创建锁集合的副本，避免在遍历时修改原集合导致迭代器失效
    std::unordered_set<LockDataId> lock_set_copy = txn->get_lock_set_copy();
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
    RemoveActiveTxn(txn->get_transaction_id());

    // 增加abort计数器，每100次abort触发一次垃圾回收
    int current_abort_count = abort_count_.fetch_add(1) + 1;
    if (current_abort_count % GC_TRIGGER_THRESHOLD == 0) {
        GarbageCollection();
    }
}

/**
 * @brief 为事务创建ReadView，用于MV2PL快照隔离
 * @param txn 当前事务
 * @return ReadView的共享指针
 */
std::shared_ptr<ReadView> TransactionManager::CreateReadView(Transaction* txn) {
    std::unique_lock<std::mutex> lock(active_txn_ids_latch_);
    std::vector<txn_id_t> active_txns = std::vector<txn_id_t>(active_txn_ids_.begin(), active_txn_ids_.end());
    lock.unlock();
    txn_id_t min_active_txn_id = INVALID_TXN_ID;
    txn_id_t max_active_txn_id = INVALID_TXN_ID;

    // 对活跃事务ID进行排序，便于后续的二分查找
    std::sort(active_txns.begin(), active_txns.end());
    
    // 修复：处理活跃事务列表为空的边界情况
    if (!active_txns.empty()) {
        // 计算最小和最大活跃事务ID
        min_active_txn_id = active_txns.front();
        // 修复：max_active_txn_id应该是活跃事务列表中的最大ID + 1
        max_active_txn_id = active_txns.back() + 1;
    } else {
        // 如果没有活跃事务，设置合理的边界值
        min_active_txn_id = txn->get_transaction_id();
        max_active_txn_id = txn->get_transaction_id() + 1;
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

// MVCC相关方法实现
bool TransactionManager::UpdateUndoLink(Rid rid, std::optional<UndoLink> prev_link,
                                        std::function<bool(std::optional<UndoLink>)>&& check) {
    // 获取或创建页面版本信息
    std::shared_ptr<PageVersionInfo> page_version_info;
    {
        std::unique_lock<std::shared_mutex> version_guard(version_info_mutex_);
        auto page_version_info_iter = version_info_.find(rid.page_no);
        if (page_version_info_iter != version_info_.end()) {
            page_version_info = page_version_info_iter->second;
        } else {
            // 页面不存在，创建新的页面版本信息
            version_info_[rid.page_no] = std::make_shared<PageVersionInfo>();
            page_version_info = version_info_[rid.page_no];
        }
    }  // 释放version_info_mutex_

    // 在页面级别加锁，操作版本链
    std::unique_lock<std::shared_mutex> page_guard(page_version_info->mutex_);

    // 查找当前undo链接
    auto version_iter = page_version_info->prev_version_.find(rid.slot_no);
    std::optional<UndoLink> current_link = std::nullopt;
    if (version_iter != page_version_info->prev_version_.end()) {
        current_link = version_iter->second.prev_;
    }

    // 执行检查函数（如果提供）
    if (check && !check(current_link)) {
        return false;
    }

    // 更新undo链接
    if (prev_link.has_value()) {
        page_version_info->prev_version_[rid.slot_no] = VersionUndoLink{*prev_link, true};
    } else {
        page_version_info->prev_version_.erase(rid.slot_no);
    }

    return true;
}

bool TransactionManager::UpdateVersionLink(Rid rid, std::optional<VersionUndoLink> prev_version,
                                           std::function<bool(std::optional<VersionUndoLink>)>&& check) {
    // 获取或创建页面版本信息
    std::shared_ptr<PageVersionInfo> page_version_info;
    {
        std::unique_lock<std::shared_mutex> version_guard(version_info_mutex_);
        auto page_version_info_iter = version_info_.find(rid.page_no);
        if (page_version_info_iter != version_info_.end()) {
            page_version_info = page_version_info_iter->second;

        } else {
            // 页面不存在，创建新的页面版本信息
            version_info_[rid.page_no] = std::make_shared<PageVersionInfo>();
            page_version_info = version_info_[rid.page_no];
        }
    }  // 释放version_info_mutex_

    // 在页面级别加锁，操作版本链
    std::unique_lock<std::shared_mutex> page_guard(page_version_info->mutex_);

    // 查找当前版本
    auto version_iter = page_version_info->prev_version_.find(rid.slot_no);
    std::optional<VersionUndoLink> current_version = std::nullopt;
    if (version_iter != page_version_info->prev_version_.end()) {
        current_version = version_iter->second;
    }

    // 执行检查函数（如果提供）
    if (check && !check(current_version)) {
        return false;
    }

    // 更新版本链
    if (prev_version.has_value()) {
        page_version_info->prev_version_[rid.slot_no] = *prev_version;
    } else {
        page_version_info->prev_version_.erase(rid.slot_no);
    }

    return true;
}

std::optional<UndoLink> TransactionManager::GetUndoLink(Rid rid) {
    auto version_link = GetVersionLink(rid);
    if (!version_link.has_value()) {
        return std::nullopt;
    }
    return version_link->prev_;
}

std::optional<VersionUndoLink> TransactionManager::GetVersionLink(Rid rid) {
    // 获取页面版本信息
    std::shared_ptr<PageVersionInfo> page_version_info;
    {
        std::shared_lock<std::shared_mutex> version_guard(version_info_mutex_);
        auto page_version_info_iter = version_info_.find(rid.page_no);
        if (page_version_info_iter == version_info_.end()) {
            return std::nullopt;
        }
        page_version_info = page_version_info_iter->second;
    }  // 释放version_info_mutex_

    // 在页面级别加共享锁，读取版本链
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

    auto txn = get_transaction(link.prev_txn_);

    if (txn == nullptr) {
        return std::nullopt;
    }

    if (link.prev_log_idx_ >= txn->GetUndoLogNum()) {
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

void TransactionManager::GarbageCollection() {
    // 基于MVCC的分层垃圾回收机制
    // 通过水位线跟踪最小活跃事务的读时间戳，确保只有提交时间戳小于水位线的事务才能被安全清理

    // 阶段1: 获取水位线 - 跟踪最小活跃事务的读时间戳
    timestamp_t watermark = running_txns_.GetWatermark();

    // 增强的分层清理策略：收集立即清理和延迟清理的事务
    std::vector<txn_id_t> immediate_cleanup_txns;  // 纯INSERT事务和ABORTED事务
    std::vector<txn_id_t> delayed_cleanup_txns;    // 包含UPDATE/DELETE的已提交事务
    std::vector<Transaction*> txns_to_delete_objects;

    {
        std::unique_lock<std::mutex> lock(latch_);
        // 遍历事务映射表，根据增强的分层策略分类事务
        for (auto const& [txn_id, txn] : txn_map) {
            if (txn->get_state() == TransactionState::COMMITTED) {
                // 修复：更严格的清理条件，确保提交时间戳小于水位线
                if (txn->get_commit_ts() < watermark) {
                    // 检查是否为纯INSERT事务
                    bool is_pure_insert = true;
                    for (const auto& write_record : *txn->get_write_set()) {
                        if (write_record->GetWriteType() != WType::INSERT_TUPLE) {
                            is_pure_insert = false;
                            break;
                        }
                    }

                    if (is_pure_insert) {
                        // 纯INSERT事务标记为立即清理
                        immediate_cleanup_txns.push_back(txn_id);
                        txns_to_delete_objects.push_back(txn);
                    } else {
                        // 包含UPDATE/DELETE操作的事务延迟清理
                        delayed_cleanup_txns.push_back(txn_id);
                        txns_to_delete_objects.push_back(txn);
                    }
                }
            } else if (txn->get_state() == TransactionState::ABORTED) {
                // ABORTED事务立即清理
                immediate_cleanup_txns.push_back(txn_id);
                txns_to_delete_objects.push_back(txn);
            }
        }
    }  // Release latch_

    // 合并所有需要清理的事务ID
    std::vector<txn_id_t> all_cleanup_txns;
    all_cleanup_txns.reserve(immediate_cleanup_txns.size() + delayed_cleanup_txns.size());
    all_cleanup_txns.insert(all_cleanup_txns.end(), immediate_cleanup_txns.begin(), immediate_cleanup_txns.end());
    all_cleanup_txns.insert(all_cleanup_txns.end(), delayed_cleanup_txns.begin(), delayed_cleanup_txns.end());

    if (all_cleanup_txns.empty()) {
        return;  // 没有需要清理的事务
    }

    // 四阶段清理流程：

    // 阶段1: 清理版本链中的引用关系
    // 此时txn_map仍然包含所有事务，CleanupVersionChains可以正常访问UndoLog
    CleanupVersionChains(all_cleanup_txns);

    // 阶段2: 对延迟清理的事务执行物理删除操作
    // 必须在清理写集合之前执行物理删除，因为需要访问WriteRecord中的信息
    if (!delayed_cleanup_txns.empty()) {
        std::unique_lock<std::mutex> lock(latch_);
        for (txn_id_t txn_id : delayed_cleanup_txns) {
            auto it = txn_map.find(txn_id);
            if (it != txn_map.end() && it->second != nullptr) {
                Transaction* txn = it->second;
                // 处理写集合中的DELETE操作，执行延迟的物理删除
                for (const auto& write_record : *txn->get_write_set()) {
                    if (write_record->GetWriteType() == WType::DELETE_TUPLE) {
                        // 执行物理删除操作，包括删除记录和索引项
                        PerformPhysicalDeletion(write_record);
                    }
                }
            }
        }
    }

    // 阶段3: 释放事务占用的内存资源
    // 清理事务的写集合和锁集合等内存资源
    {
        std::unique_lock<std::mutex> lock(latch_);
        for (txn_id_t txn_id : all_cleanup_txns) {
            auto it = txn_map.find(txn_id);
            if (it != txn_map.end() && it->second != nullptr) {
                Transaction* txn = it->second;
                // 清理写集合
                auto write_set = txn->get_write_set();
                while (!write_set->empty()) {
                    WriteRecord* write_record = write_set->front();
                    write_set->pop_front();
                    delete write_record;
                }
            }
        }
    }

    // 阶段4: 从事务映射表中移除事务并清理事务对象
    // 从txn_map中移除已清理的事务并删除事务对象
    {
        std::unique_lock<std::mutex> lock(latch_);
        for (txn_id_t txn_id : all_cleanup_txns) {
            txn_map.erase(txn_id);
        }
    }

    // 延迟删除事务对象，确保没有其他线程在访问
    for (Transaction* txn : txns_to_delete_objects) {
        if (txn != nullptr) {
            delete txn;
        }
    }

    // 额外清理：清理过期的删除写入冲突记录
    CleanupExpiredConflictRecords(watermark);
}

void TransactionManager::CleanupVersionChains(const std::vector<txn_id_t>& txn_ids) {
    // 基于MVCC的版本链清理，支持分层垃圾回收策略
    // 创建事务ID集合用于快速查找
    std::unordered_set<txn_id_t> cleanup_txn_set(txn_ids.begin(), txn_ids.end());

    // 获取版本信息的共享锁，确保在清理过程中版本信息结构稳定
    std::shared_lock<std::shared_mutex> version_guard(version_info_mutex_);

    // 遍历所有页面的版本信息
    for (auto& [page_id, page_version_info] : version_info_) {
        std::unique_lock<std::shared_mutex> page_guard(page_version_info->mutex_);

        // 遍历页面中的所有槽位
        auto slot_it = page_version_info->prev_version_.begin();
        while (slot_it != page_version_info->prev_version_.end()) {
            auto& version_link = slot_it->second;
            bool version_chain_modified = false;

            // 清理版本链中属于待清理事务的版本
            std::optional<UndoLink> current_link = version_link.prev_;
            std::optional<UndoLink> prev_valid_link = std::nullopt;

            while (current_link.has_value()) {
                // 检查当前版本是否属于待清理的事务
                if (cleanup_txn_set.count(current_link->prev_txn_) > 0) {
                    // 获取下一个版本的链接
                    std::optional<UndoLog> undo_log = GetUndoLogOptional(*current_link);
                    std::optional<UndoLink> next_link = std::nullopt;
                    if (undo_log.has_value()) {
                        next_link = undo_log->prev_version_;
                    }

                    // 从版本链中移除当前版本
                    if (prev_valid_link.has_value()) {
                        // 更新前一个有效版本的链接，跳过当前被清理的版本
                        std::optional<UndoLog> prev_undo_log = GetUndoLogOptional(*prev_valid_link);
                        if (prev_undo_log.has_value() &&
                            cleanup_txn_set.count(prev_valid_link->prev_txn_) == 0) {
                            // 只有当前一个版本不在清理列表中时才安全更新
                            // 这里需要实际修改UndoLog，但由于GetUndoLogOptional返回副本，
                            // 实际实现中需要通过事务对象直接修改
                            // prev_undo_log->prev_version_ = next_link;
                        }
                    } else {
                        // 更新版本链头部，跳过被清理的版本
                        version_link.prev_ = next_link.has_value() ? *next_link : UndoLink{};
                        version_chain_modified = true;
                    }

                    // 继续处理下一个版本
                    current_link = next_link;
                } else {
                    // 当前版本不需要清理，记录为有效的前一个版本
                    prev_valid_link = current_link;
                    std::optional<UndoLog> undo_log = GetUndoLogOptional(*current_link);
                    if (undo_log.has_value()) {
                        current_link = undo_log->prev_version_;
                    } else {
                        break;
                    }
                }
            }

            // 如果版本链头部无效，移除整个槽位条目
            if (!version_link.prev_.IsValid()) {
                slot_it = page_version_info->prev_version_.erase(slot_it);
            } else {
                ++slot_it;
            }
        }
    }

    // 清理完成后，可以考虑压缩版本信息结构以释放内存
    // 这是分层垃圾回收的一部分，有助于提高内存使用效率
}

/**
 * @brief 获取指定记录的可见版本
 * @param rid 记录标识符
 * @param txn 当前事务
 * @param file_handle 文件句柄
 * @return 可见的记录版本，如果不存在则返回nullptr
 */

void TransactionManager::CleanupExpiredConflictRecords(timestamp_t watermark) {
    // 清理过期的删除写入冲突记录
    // 这个函数用于清理那些提交时间戳小于水位线的删除操作产生的冲突记录
    // 在当前实现中，冲突检测主要通过锁管理器处理，这里可以添加额外的清理逻辑

    // Todo: 如果系统中维护了专门的冲突记录表或缓存，可以在这里清理
    // 例如：清理写-写冲突检测表中的过期记录
    // 当前实现中暂时为空，因为冲突检测主要依赖锁机制

    // 示例逻辑（如果有冲突记录表）：
    // std::unique_lock<std::mutex> conflict_lock(conflict_records_mutex_);
    // auto it = conflict_records_.begin();
    // while (it != conflict_records_.end()) {
    //     if (it->second.commit_ts < watermark) {
    //         it = conflict_records_.erase(it);
    //     } else {
    //         ++it;
    //     }
    // }
}

std::unique_ptr<RmRecord> TransactionManager::GetVisibleVersion(const Rid& rid, Transaction* txn, const RmRecord& record) {
    if (txn == nullptr) {
        // Non-MVCC mode, return the record directly
        return std::make_unique<RmRecord>(record);
    }

    // 确保事务有ReadView（在begin方法中已经创建）
    if (!txn->HasReadView()) {
        // 这种情况不应该发生，因为在begin中已经创建了ReadView
        return std::make_unique<RmRecord>(record);
    }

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

        // 使用ReadView进行可见性判断，并检查事务状态
        bool is_visible = false;
        if (current_link.prev_txn_ == txn->get_transaction_id()) {
            // 自己的修改总是可见
            is_visible = true;
        } else {
            // 检查版本对应事务的状态
            Transaction* version_txn = get_transaction(current_link.prev_txn_);
            if (version_txn != nullptr) {
                if (version_txn->get_state() == TransactionState::ABORTED) {
                    // 已回滚的事务，其修改不可见，继续查找更早的版本
                    is_visible = false;
                } else if (version_txn->get_state() == TransactionState::COMMITTED) {
                    // 已提交的事务，检查提交时间戳是否在当前事务开始前
                    auto read_view = txn->GetReadView();
                    is_visible = read_view->IsVisible(current_link.prev_txn_);
                } else {
                    // 未提交的事务，使用ReadView判断
                    auto read_view = txn->GetReadView();
                    is_visible = read_view->IsVisible(current_link.prev_txn_);
                }
            } else {
                // 事务已被清理，假设已提交，使用ReadView判断
                auto read_view = txn->GetReadView();
                is_visible = read_view->IsVisible(current_link.prev_txn_);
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

void TransactionManager::PerformPhysicalDeletion(const WriteRecord* write_record) {
    if (write_record == nullptr || write_record->GetWriteType() != WType::DELETE_TUPLE) {
        return;
    }

    const std::string& table_name = write_record->GetTableName();
    const Rid& rid = write_record->GetRid();
    const RmRecord& record = write_record->GetRecord();

    try {
        // 1. 获取表的元数据信息
        auto& table_meta = sm_manager_->db_.get_table(table_name);
        
        // 2. 删除所有相关的索引项
        for (const auto& index_meta : table_meta.indexes) {
            // 构造索引键
            char* key = new char[index_meta.col_tot_len];
            int offset = 0;
            for (const auto& col : index_meta.cols) {
                memcpy(key + offset, record.data + col.offset, col.len);
                offset += col.len;
            }
            
            // 获取索引句柄并删除索引项
            auto index_handle = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(table_name, index_meta.cols)).get();
            if (index_handle != nullptr) {
                // 在索引中删除对应的项
                index_handle->delete_entry(key, nullptr);  // 传入nullptr表示不需要事务上下文
            }
            
            delete[] key;
        }
        
        // 3. 删除物理记录
        auto file_handle = sm_manager_->fhs_.at(table_name).get();
        if (file_handle != nullptr) {
            // 物理删除记录
            file_handle->delete_record(rid, nullptr);  // 传入nullptr表示不需要事务上下文
        }
        
    } catch (const std::exception& e) {
        // 记录错误但不抛出异常，避免影响GC流程
        // TODO: 可以添加日志记录
    }
}
