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
        txn->set_start_ts(next_timestamp_.fetch_add(1));
    }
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
    auto newLog = new CommitLogRecord(txn->get_transaction_id());
    newLog->prev_lsn_ = txn->get_prev_lsn();
    txn->set_prev_lsn(log_manager->add_log_to_buffer(newLog));
    log_manager->flush_log_to_disk();
    txn->set_state(TransactionState::COMMITTED);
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
        Context* context = new Context(lock_manager_, log_manager, txn);
        
        // 获取表名
        std::string table_name = write_record->GetTableName();

        RmFileHandle* fh = sm_manager_->fhs_.at(write_record->GetTableName()).get();
        switch (write_record->GetWriteType()) {
            case WType::INSERT_TUPLE: {
                // 回滚插入
                fh->delete_record(write_record->GetRid(), context);
                // 下面是索引
                TabMeta& tab = sm_manager_->db_.get_table(write_record->GetTableName());
                // for (auto& index : tab.indexes) {
                //     auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(write_record->GetTableName(), index.cols)).get();
                //     char* key = new char[index.col_tot_len];
                //     size_t offset = 0;
                //     for (size_t i = 0; i < index.col_num; ++i) {
                //         memcpy(key + offset, write_record_data + index.cols[i].offset, index.cols[i].len);
                //         offset += index.cols[i].len;
                //     }
                //     ih->delete_entry(key, nullptr);
                //     delete[] key;
                // }
                 for (auto& index : tab.indexes) {
                    // 【修改】为调用新版 delete_entry 准备参数
                    std::string index_name = sm_manager_->get_ix_manager()->get_index_name(table_name, index.cols);
                    auto ih = sm_manager_->ihs_.at(index_name).get();
                    
                    char* key = new char[index.col_tot_len];
                    size_t offset = 0;
                    for (size_t i = 0; i < index.col_num; ++i) {
                        memcpy(key + offset, write_record_data + index.cols[i].offset, index.cols[i].len);
                        offset += index.cols[i].len;
                    }
                    // 【修改】调用新的4参数 delete_entry 函数
                    ih->delete_entry(key, txn, table_name, index_name);
                    delete[] key;
                }
                break;
            }
            case WType::DELETE_TUPLE: {
                // 回滚删除
                Rid rid = fh->insert_record(write_record_data, context);
                // 下面是索引
                TabMeta& tab = sm_manager_->db_.get_table(write_record->GetTableName());
                // for (auto index_it : tab.indexes) {
                //     IxIndexHandle* ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tab.name, index_it.cols)).get();
                //     std::vector<char> key;
                //     for (auto col_it : index_it.cols) {
                //         key.insert(key.end(), write_record_data + col_it.offset, write_record_data + col_it.offset + col_it.len);
                //     }
                //     ih->insert_entry(key.data(), rid, txn);
                // }
                for (auto& index_it : tab.indexes) {
                    // 【修改】为调用新版 insert_entry 准备参数
                    std::string index_name = sm_manager_->get_ix_manager()->get_index_name(table_name, index_it.cols);
                    IxIndexHandle* ih = sm_manager_->ihs_.at(index_name).get();
                    
                    std::vector<char> key;
                    for (auto& col_it : index_it.cols) {
                        key.insert(key.end(), write_record_data + col_it.offset, write_record_data + col_it.offset + col_it.len);
                    }
                    // 【修改】调用新的5参数 insert_entry 函数
                    ih->insert_entry(key.data(), rid, txn, table_name, index_name);
                }
                break;
            }
            case WType::UPDATE_TUPLE: {
                // 回滚更新
                char* current_record_data = fh->get_record(write_record->GetRid(), context).get()->data;
                fh->update_record(write_record->GetRid(), write_record_data, context);

                // // 下面是索引
                TabMeta& tab = sm_manager_->db_.get_table(write_record->GetTableName());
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
                for (auto& index_it : tab.indexes) {
                    // 【修改】为调用新版函数准备参数
                    std::string index_name = sm_manager_->get_ix_manager()->get_index_name(table_name, index_it.cols);
                    IxIndexHandle* ih = sm_manager_->ihs_.at(index_name).get();
                    
                    // 构造 new_key (更新后的key，需要被删除)
                    std::vector<char> new_key;
                    for (auto& col_it : index_it.cols) {
                        new_key.insert(new_key.end(), current_record_data + col_it.offset, current_record_data + col_it.offset + col_it.len);
                    }
                    // 【修改】调用新的4参数 delete_entry 函数
                    ih->delete_entry(new_key.data(), txn, table_name, index_name);

                    // 构造 old_key (更新前的key，需要被重新插入)
                    std::vector<char> old_key;
                    for (auto& col_it : index_it.cols) {
                        old_key.insert(old_key.end(), write_record_data + col_it.offset, write_record_data + col_it.offset + col_it.len);
                    }
                    // 【修改】调用新的5参数 insert_entry 函数
                    ih->insert_entry(old_key.data(), write_record->GetRid(), txn, table_name, index_name);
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
    auto newLog = new AbortLogRecord(txn->get_transaction_id());
    newLog->prev_lsn_ = txn->get_prev_lsn();
    txn->set_prev_lsn(log_manager->add_log_to_buffer(newLog));
    log_manager->flush_log_to_disk();
    txn->set_state(TransactionState::ABORTED);
}