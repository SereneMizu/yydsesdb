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

#include "record/rm_file_handle.h"
#include "system/sm_manager.h"
#include "recovery/log_manager.h" 
#include "recovery/log_recovery.h" // 为了 create_log_record
#include <fstream>


// 您可能需要将这个辅助函数放到一个公共的头文件中，
// 以便 log_recovery.cpp 和 transaction_manager.cpp 都能使用
std::unique_ptr<LogRecord> create_log_record(LogType log_type);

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

    // ======================修改======================
    // --- 【新增】在事务开始前，先获取锁 ---
    // 如果检查点正在进行，这里会被阻塞
    std::unique_lock<std::mutex> lock(checkpoint_latch_);
    // ===============================================

    if (txn == nullptr) {
        txn_id_t new_txn_id = next_txn_id_.fetch_add(1);
        txn = new Transaction(new_txn_id);
        txn->set_txn_mode(true);
        txn->set_state(TransactionState::GROWING);
        txn->set_start_ts(next_timestamp_.fetch_add(1));
    }

    // ======================修改======================
    // --- 【新增】活跃事务计数器加一 ---
    active_txn_count_++; 

    // --- WAL 新增代码开始 ---
    // 1. 记录BEGIN日志
    if (log_manager != nullptr) {
        BeginLogRecord log_record(txn->get_transaction_id());
        lsn_t lsn = log_manager->add_log_to_buffer(&log_record);
        // 设置事务的第一条日志的LSN
        txn->set_prev_lsn(lsn);
    }
    // --- WAL 新增代码结束 ---
    // ===============================================

    // 使用 latch_ 保护对 txn_map 的写入
    {
        std::lock_guard<std::mutex> lock(latch_);
        txn_map[txn->get_transaction_id()] = txn;
    }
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
    std::unique_lock<std::mutex> lock(latch_); // <--- 添加此行

    // ======================修改======================
    if (txn == nullptr || txn->get_state() != TransactionState::GROWING) {
        return;
    }

    // --- WAL 新增代码开始 ---
    // 1. 记录COMMIT日志
    if (log_manager != nullptr) {
        CommitLogRecord log_record(txn->get_transaction_id());
        log_record.prev_lsn_ = txn->get_prev_lsn(); // 链接上一条日志
        lsn_t lsn = log_manager->add_log_to_buffer(&log_record);
        txn->set_prev_lsn(lsn);

        // 2. 【核心】强制将日志刷到磁盘以保证持久性
        log_manager->flush_log_to_disk();
    }
    // --- WAL 新增代码结束 ---
    // ===============================================

    // 释放写集合中的记录（这部分逻辑是清理内存，可以保留）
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

        // ======================修改======================
        // 1. 先从集合中获取指向 WriteRecord 对象的指针
        WriteRecord* write_record = write_set->front();

        // 2. 将指针从集合中移除
        write_set->pop_front();

        // 3. 释放指针所指向的 WriteRecord 对象本身占用的内存
        delete write_record;
        // ===============================================
    }

    // 释放事务持有的所有锁
    auto lock_set = txn->get_lock_set();
    for (auto lock_set_it : *lock_set) {
        lock_manager_->unlock(txn, lock_set_it);
    }
    lock_set->clear();

    // ======================修改======================
    // 检查事务自身的标志位，而不是依赖外部参数
    if (!txn->is_bulk_load()) {
        log_manager->flush_log_to_disk();
    }
    // ===============================================

    // 更新事务状态
    // log_manager->flush_log_to_disk();
    txn->set_state(TransactionState::COMMITTED);

    // ======================修改======================
    // --- 【新增】活跃事务计数器减一 ---
    // 确保在函数末尾，事务状态改变后执行
    active_txn_count_--;
    // ===============================================

    // ======================修改======================
    // --- 【新增】从事务表中移除并释放事务对象内存 ---
    txn_map.erase(txn->get_transaction_id());
    delete txn;
    // ===============================================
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
    std::unique_lock<std::mutex> lock(latch_); // <--- 添加此行

    // ======================修改======================
    if (txn == nullptr || txn->get_state() != TransactionState::GROWING) {
        return; // 防御性编程
    }

        // --- 【核心修正：替换整个回滚逻辑】---
    // 1. 基于日志执行即时回滚 (Active Rollback)
    std::ifstream log_file(LOG_FILE_NAME, std::ios::in | std::ios::binary);
    char log_buffer[PAGE_SIZE];
    lsn_t current_undo_lsn = txn->get_prev_lsn();

    while (current_undo_lsn != INVALID_LSN) {
        // a. 读取日志记录。这里需要一个方法根据LSN找到文件偏移量。
        //    我们再次简化：直接从后向前读取日志，直到找到属于本事务的日志。
        //    更高效的方法是在LogManager中维护一个LSN->Offset的Map。
        //    我们先假设这个Map存在于LogManager中。
        int offset = log_manager->GetLsnToOffsetMap().at(current_undo_lsn);
        log_file.seekg(offset);

        // b. 反序列化日志
        log_file.read(log_buffer, LOG_HEADER_SIZE);
        LogRecord header;
        header.deserialize(log_buffer);
        log_file.read(log_buffer + LOG_HEADER_SIZE, header.log_tot_len_ - LOG_HEADER_SIZE);
        
        std::unique_ptr<LogRecord> log_record = create_log_record(header.log_type_);
        log_record->deserialize(log_buffer);

        // c. 执行逆操作
        if (log_record->log_type_ == LogType::INSERT || log_record->log_type_ == LogType::DELETE || log_record->log_type_ == LogType::UPDATE) {
            std::string table_name;
            RmFileHandle* fh;

            if (log_record->log_type_ == LogType::INSERT) {
                auto* rec = dynamic_cast<InsertLogRecord*>(log_record.get());
                table_name = std::string(rec->table_name_, rec->table_name_size_);
                fh = sm_manager_->fhs_.at(table_name).get();
                fh->delete_record(rec->rid_, nullptr); // 回滚插入 -> 删除
            } else if (log_record->log_type_ == LogType::DELETE) {
                auto* rec = dynamic_cast<DeleteLogRecord*>(log_record.get());
                table_name = std::string(rec->table_name_, rec->table_name_size_);
                fh = sm_manager_->fhs_.at(table_name).get();
                fh->insert_record(rec->delete_value_.data, nullptr); // 回滚删除 -> 插入
            } else if (log_record->log_type_ == LogType::UPDATE) {
                auto* rec = dynamic_cast<UpdateLogRecord*>(log_record.get());
                table_name = std::string(rec->table_name_, rec->table_name_size_);
                fh = sm_manager_->fhs_.at(table_name).get();
                fh->update_record(rec->rid_, rec->old_value_.data, nullptr); // 回滚更新 -> 用旧值更新
            }
        }
        
        // d. 继续追溯上一条日志
        current_undo_lsn = log_record->prev_lsn_;
    }

    // --- 【修正结束】---

    // 2. 记录ABORT日志
    AbortLogRecord abort_log(txn->get_transaction_id());
    abort_log.prev_lsn_ = txn->get_prev_lsn();
    lsn_t lsn = log_manager->add_log_to_buffer(&abort_log);
    txn->set_prev_lsn(lsn);

    // // 1. 在栈上创建 Context 对象，而不是使用 new。
    // //    这可以自动管理内存，防止泄漏。
    // Context context(this, lock_manager_, log_manager, txn);
    // // ===============================================

    // auto write_set = txn->get_write_set();

    // while (!write_set->empty()) {
    //     // 回滚
    //     WriteRecord* write_record = write_set->back();
    //     char* write_record_data = write_record->GetRecord().data;
    //     // Context* context = new Context(lock_manager_, log_manager, txn);

    //     RmFileHandle* fh = sm_manager_->fhs_.at(write_record->GetTableName()).get();
    //     switch (write_record->GetWriteType()) {
    //         case WType::INSERT_TUPLE: {
    //             // 回滚插入
    //             // fh->delete_record(write_record->GetRid(), context);
    //             // ======================修改======================
    //             fh->delete_record(write_record->GetRid(), &context);
    //             // ================================================

    //             // 下面是索引
    //             TabMeta tab = sm_manager_->db_.get_table(write_record->GetTableName());
    //             for (auto index_it : tab.indexes) {
    //                 IxIndexHandle* ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab.name, index_it.cols)).get();
    //                 std::vector<char> key;
    //                 for (auto col_it : index_it.cols) {
    //                     key.insert(key.end(), write_record_data + col_it.offset, write_record_data + col_it.offset + col_it.len);
    //                 }
    //                 ih->delete_entry(key.data(), txn);
    //             }
    //             break;
    //         }
    //         case WType::DELETE_TUPLE: {
    //             // 回滚删除
    //             // Rid rid = fh->insert_record(write_record_data, context);
    //             // ======================修改======================
    //             Rid rid = fh->insert_record(write_record_data, &context);
    //             // ================================================

    //             // 下面是索引
    //             TabMeta tab = sm_manager_->db_.get_table(write_record->GetTableName());
    //             for (auto index_it : tab.indexes) {
    //                 IxIndexHandle* ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab.name, index_it.cols)).get();
    //                 std::vector<char> key;
    //                 for (auto col_it : index_it.cols) {
    //                     key.insert(key.end(), write_record_data + col_it.offset, write_record_data + col_it.offset + col_it.len);
    //                 }
    //                 ih->insert_entry(key.data(), rid, txn);
    //             }
    //             break;
    //         }
    //         case WType::UPDATE_TUPLE: {
    //             // 回滚更新
    //             // char* current_record_data = fh->get_record(write_record->GetRid(), context).get()->data;

    //             // fh->update_record(write_record->GetRid(), write_record_data, context);
    //             // ======================修改======================
    //             fh->update_record(write_record->GetRid(), write_record_data, &context);
    //             // ================================================

    //             // // 下面是索引
    //             // TabMeta tab = sm_manager_->db_.get_table(write_record->GetTableName());
    //             // for (auto index_it : tab.indexes) {
    //             //     IxIndexHandle* ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab.name, index_it.cols)).get();
    //             //     std::vector<char> new_key;

    //             //     for (auto col_it : index_it.cols) {
    //             //         new_key.insert(new_key.end(), current_record_data + col_it.offset, current_record_data + col_it.offset + col_it.len);
    //             //     }

    //             //     std::vector<char> old_key;
    //             //     for (auto col_it : index_it.cols) {
    //             //         old_key.insert(old_key.end(), write_record_data + col_it.offset, write_record_data + col_it.offset + col_it.len);
    //             //     }
    //             //     ih->delete_entry(new_key.data(), txn);
    //             //     ih->insert_entry(old_key.data(), write_record->GetRid(), txn);
    //             // }
    //             break;
    //         }
    //     }
    //     write_set->pop_back();

    //     // ======================修改======================
    //     // 同样在此处释放 WriteRecord 对象
    //     delete write_record;
    //     // ===============================================
    // }

    // // ======================修改======================
    // // --- WAL 新增代码开始 ---
    // // 1. 在回滚操作完成后，记录ABORT日志
    // if (log_manager != nullptr) {
    //     AbortLogRecord log_record(txn->get_transaction_id());
    //     log_record.prev_lsn_ = txn->get_prev_lsn(); // 链接上一条日志
    //     lsn_t lsn = log_manager->add_log_to_buffer(&log_record);
    //     txn->set_prev_lsn(lsn);
    //     // Abort日志不要求强制刷盘
    // }
    // // --- WAL 新增代码结束 ---
    // // ===============================================

    // 释放所有锁
    auto lock_set = txn->get_lock_set();
    for (auto lock_set_it : *lock_set) {
        lock_manager_->unlock(txn, lock_set_it);
    }
    lock_set->clear();

    // ABORT日志不需要强制刷盘
    // log_manager->flush_log_to_disk();

    // 更新事务状态
    txn->set_state(TransactionState::ABORTED);

    // ======================修改======================
    // --- 【新增】活跃事务计数器减一 ---
    // 确保在函数末尾，事务状态改变后执行
    active_txn_count_--;
    // ===============================================

    // ======================修改======================
    // --- 【新增】从事务表中移除并释放事务对象内存 ---
    txn_map.erase(txn->get_transaction_id());
    delete txn;
    // ===============================================
}

// --- 【新增】实现检查点方法 ---
void TransactionManager::begin_checkpoint() {
    // 1. 获取检查点锁，这将阻止任何新的事务 `begin`
    checkpoint_latch_.lock();

    // 2. 等待所有当前活跃的事务结束
    //    注意：执行检查点本身的事务也算一个活跃事务，所以我们等待计数器降到1
    while (active_txn_count_ > 1) { 
        // 短暂休眠，避免CPU空转
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void TransactionManager::end_checkpoint() {
    // 释放锁，允许新事务开始
    checkpoint_latch_.unlock();
}