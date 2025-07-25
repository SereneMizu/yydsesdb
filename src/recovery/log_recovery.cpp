/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "log_recovery.h"

/**
 * @description: analyze阶段，需要获得脏页表（DPT）和未完成的事务列表（ATT）
 */
int RecoveryManager::analyze() {
    dirtyPage.clear();
    activeTXN.clear();
    lsnOffest.clear();
    lsnLen.clear();
    char initBuffer[LOG_BUFFER_SIZE];
    size_t dOffest = 0;
    int lsn = 0;
    while (1) {
        int bytesRead = disk_manager_->read_log(initBuffer, LOG_BUFFER_SIZE, dOffest);
        if (bytesRead <= 0) {
            break;
        }
        size_t bOffest = 0;
        auto processLogRecord = [&](LogRecord *newLog, LogType logType) {
            newLog->deserialize(initBuffer + bOffest);
            lsnLen[newLog->lsn_] = newLog->log_tot_len_;
            lsnOffest[newLog->lsn_] = dOffest;
            bOffest += newLog->log_tot_len_;
            dOffest += newLog->log_tot_len_;
            lsn = newLog->lsn_;
        };
        while (bOffest + OFFSET_LOG_TOT_LEN + sizeof(int) < bytesRead) {
            size_t logSize = *reinterpret_cast<uint32_t *>(initBuffer + bOffest + OFFSET_LOG_TOT_LEN);
            if (bOffest + logSize > bytesRead) break;
            LogType logType = *reinterpret_cast<LogType *>(initBuffer + bOffest + OFFSET_LOG_TYPE);
            LogRecord *newLog = nullptr;
            switch (logType) {
                case LogType::begin: {
                    newLog = new BeginLogRecord();
                    processLogRecord(newLog, logType);
                    activeTXN[newLog->log_tid_] = newLog->lsn_;
                    break;
                }
                case LogType::commit: {
                    newLog = new CommitLogRecord();
                    processLogRecord(newLog, logType);
                    activeTXN.erase(newLog->log_tid_);
                    break;
                }
                case LogType::ABORT: {
                    newLog = new AbortLogRecord();
                    processLogRecord(newLog, logType);
                    activeTXN.erase(newLog->log_tid_);
                    undoList.insert(newLog->log_tid_);
                    break;
                }
                case LogType::INSERT: {
                    newLog = new InsertLogRecord();
                    processLogRecord(newLog, logType);
                    activeTXN[newLog->log_tid_] = newLog->lsn_;
                    dirtyPage.emplace_back(newLog->lsn_);
                    break;
                }
                case LogType::DELETE: {
                    newLog = new DeleteLogRecord();
                    processLogRecord(newLog, logType);
                    activeTXN[newLog->log_tid_] = newLog->lsn_;
                    dirtyPage.emplace_back(newLog->lsn_);
                    break;
                }
                case LogType::UPDATE: {
                    newLog = new UpdateLogRecord();
                    processLogRecord(newLog, logType);
                    activeTXN[newLog->log_tid_] = newLog->lsn_;
                    dirtyPage.emplace_back(newLog->lsn_);
                    break;
                }
                default:
                    break;
            }
        }
        if (bytesRead < LOG_BUFFER_SIZE) break;
    }
    return ++lsn;
}

/**
 * @description: 重做所有未落盘的操作
 */
void RecoveryManager::redo() {
    for (auto it : dirtyPage) {
        auto len = lsnLen[it];
        auto initbuffer = new char[len];
        memset(initbuffer, 0, len);
        disk_manager_->read_log(initbuffer, len, lsnOffest[it]);
        auto type = *(LogType *)initbuffer;
        switch (type) {
            case LogType::INSERT: {
                auto newLog = new InsertLogRecord();
                
                newLog->deserialize(initbuffer);
                if (undoList.find(newLog->log_tid_) == undoList.end()) {
                    std::string tabName(newLog->table_name_, newLog->table_name_size_);
                    auto handler = sm_manager_->fhs_[tabName].get();
                    auto &table = sm_manager_->db_.get_table(tabName);
                    Rid rid = handler->insert_record(newLog->insert_value_.data, nullptr);
                    for (size_t i = 0; i < table.indexes.size(); ++i) {
                        auto &index = table.indexes[i];
                        auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tabName, index.cols)).get();
                        char *key = new char[index.col_tot_len];
                        size_t offset = 0;
                        for (size_t i = 0; i < index.col_num; ++i) {
                            memcpy(key + offset, newLog->insert_value_.data + index.cols[i].offset, index.cols[i].len);
                            offset += index.cols[i].len;
                        }
                        ih->insert_entry(key, rid, nullptr);
                        delete[] key;
                    }
                }

                clean(initbuffer, newLog);
                break;
            }
            case LogType::DELETE: {
                auto newLog = new DeleteLogRecord();
                newLog->deserialize(initbuffer);
                std::cout <<"delete" <<std::endl;
                if (undoList.find(newLog->log_tid_) == undoList.end()) {
                    std::string tabName(newLog->table_name_, newLog->table_name_size_);
                    auto handler = sm_manager_->fhs_[tabName].get();
                    auto &table = sm_manager_->db_.get_table(tabName);
                    auto pageHandler = handler->fetch_page_handle(newLog->rid_.page_no);
                    if (pageHandler.page->get_page_lsn() < newLog->lsn_) {
                        auto record = handler->get_record(newLog->rid_, nullptr);
                        for (size_t i = 0; i < table.indexes.size(); ++i) {
                            auto &index = table.indexes[i];
                            auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tabName, index.cols)).get();
                            char *key = new char[index.col_tot_len];
                            size_t offset = 0;
                            for (size_t i = 0; i < index.col_num; ++i) {
                                memcpy(key + offset, record->data + index.cols[i].offset, index.cols[i].len);
                                offset += index.cols[i].len;
                            }
                            ih->delete_entry(key, nullptr);
                            delete[] key;
                        }
                        handler->delete_record(newLog->rid_, nullptr);
                    }
                    buffer_pool_manager_->unpin_page(pageHandler.page->get_page_id(), true);
                }
                clean(initbuffer, newLog);
                break;
            }
            case LogType::UPDATE: {
                auto newLog = new UpdateLogRecord();
                newLog->deserialize(initbuffer);
                if (undoList.find(newLog->log_tid_) == undoList.end()) {
                    std::string tabName(newLog->table_name_, newLog->table_name_size_);
                    auto handler = sm_manager_->fhs_[tabName].get();
                    auto &table = sm_manager_->db_.get_table(tabName);
                    auto pageHandler = handler->fetch_page_handle(newLog->rid_.page_no);
                    if (pageHandler.page->get_page_lsn() < newLog->lsn_) {
                        auto oldRecord = handler->get_record(newLog->rid_, nullptr);
                        for (auto &indexItem : table.indexes) {
                            auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tabName, indexItem.cols));
                            int length = indexItem.col_tot_len;
                            char *key = new char[length];
                            char *p = key;
                            for (int i = 0; i < indexItem.col_num; i++) {
                                const char *move = oldRecord->data + indexItem.cols[i].offset;
                                memcpy(p, move, indexItem.cols[i].len);
                                p += indexItem.cols[i].len;
                            }
                            indexHandler->delete_entry(key, nullptr);
                            delete[] key;
                        }
                        for (auto &indexItem : table.indexes) {
                            auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tabName, indexItem.cols));
                            int length = indexItem.col_tot_len;
                            char *key = new char[length];
                            char *p = key;
                            for (int i = 0; i < indexItem.col_num; i++) {
                                const char *move = newLog->new_value_.data + indexItem.cols[i].offset;
                                memcpy(p, move, indexItem.cols[i].len);
                                p += indexItem.cols[i].len;
                            }
                            indexHandler->insert_entry(key, newLog->rid_, nullptr);
                            delete[] key;
                        }
                        handler->update_record(newLog->rid_, newLog->new_value_.data, nullptr);
                    }
                    buffer_pool_manager_->unpin_page(pageHandler.page->get_page_id(), true);
                }
                clean(initbuffer, newLog);
                break;
            }
            default:
                break;
        }
    }
}

/**
 * @description: 回滚未完成的事务
 */
void RecoveryManager::undo() {
    for (auto txnItem : activeTXN) {
        auto it = txnItem.second;
        while (it != -1) {
            size_t len = lsnLen[it];
            auto initbuffer = new char[len];
            memset(initbuffer, 0, len);
            disk_manager_->read_log(initbuffer, len, lsnOffest[it]);
            auto type = *(LogType *)initbuffer;
            switch (type) {
                case LogType::begin: {
                    auto newLog = new BeginLogRecord();
                    newLog->deserialize(initbuffer);
                    it = -1;
                    clean(initbuffer, newLog);
                    break;
                }
                case LogType::INSERT: {
                    auto newLog = new InsertLogRecord();
                    newLog->deserialize(initbuffer);
                    std::string tabName(newLog->table_name_, newLog->table_name_size_);
                    auto handler = sm_manager_->fhs_[tabName].get();
                    auto &table = sm_manager_->db_.get_table(tabName);
                    auto rec = handler->get_record(newLog->rid_, nullptr);
                    for (auto &indexItem : table.indexes) {
                        auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tabName, indexItem.cols));
                        int length = indexItem.col_tot_len;
                        char *key = new char[length];
                        char *p = key;
                        for (int i = 0; i < indexItem.col_num; i++) {
                            const char *move = rec->data + indexItem.cols[i].offset;
                            memcpy(p, move, indexItem.cols[i].len);
                            p += indexItem.cols[i].len;
                        }
                        indexHandler->delete_entry(key, nullptr);
                        delete[] key;
                    }
                    handler->delete_record(newLog->rid_, nullptr);
                    it = newLog->prev_lsn_;
                    clean(initbuffer, newLog);
                    break;
                }
                case LogType::DELETE: {
                    auto newLog = new DeleteLogRecord();
                    newLog->deserialize(initbuffer);
                    std::string tabName(newLog->table_name_, newLog->table_name_size_);
                    auto handler = sm_manager_->fhs_[tabName].get();
                    auto &table = sm_manager_->db_.get_table(tabName);
                    // 先插入记录，获取新的Rid
                    Rid new_rid = handler->insert_record(newLog->delete_value_.data, nullptr);
                    // 然后使用新的Rid插入索引
                    for (size_t i = 0; i < table.indexes.size(); ++i) {
                        auto &index = table.indexes[i];
                        auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tabName, index.cols)).get();
                        char *key = new char[index.col_tot_len];
                        size_t offset = 0;
                        for (size_t i = 0; i < index.col_num; ++i) {
                            memcpy(key + offset, newLog->delete_value_.data + index.cols[i].offset, index.cols[i].len);
                            offset += index.cols[i].len;
                        }
                        ih->insert_entry(key, new_rid, nullptr);
                        delete[] key;
                    }
                    it = newLog->prev_lsn_;
                    clean(initbuffer, newLog);
                    break;
                }
                case LogType::UPDATE: {
                    auto newLog = new UpdateLogRecord();
                    newLog->deserialize(initbuffer);
                    std::string tabName(newLog->table_name_, newLog->table_name_size_);
                    auto handler = sm_manager_->fhs_[tabName].get();
                    auto &table = sm_manager_->db_.get_table(tabName);
                    auto oldRecord = handler->get_record(newLog->rid_, nullptr);
                    for (auto &indexItem : table.indexes) {
                        auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tabName, indexItem.cols));
                        int length = indexItem.col_tot_len;
                        char *key = new char[length];
                        char *p = key;
                        for (int i = 0; i < indexItem.col_num; i++) {
                            const char *move = newLog->new_value_.data + indexItem.cols[i].offset;
                            memcpy(p, move, indexItem.cols[i].len);
                            p += indexItem.cols[i].len;
                        }
                        indexHandler->delete_entry(key, nullptr);
                        delete[] key;
                    }
                    for (auto &indexItem : table.indexes) {
                        auto &indexHandler = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(tabName, indexItem.cols));
                        int length = indexItem.col_tot_len;
                        char *key = new char[length];
                        char *p = key;
                        for (int i = 0; i < indexItem.col_num; i++) {
                            const char *move = newLog->old_value_.data + indexItem.cols[i].offset;
                            memcpy(p, move, indexItem.cols[i].len);
                            p += indexItem.cols[i].len;
                        }
                        indexHandler->insert_entry(key, newLog->rid_, nullptr);
                        delete[] key;
                    }
                    handler->update_record(newLog->rid_, newLog->old_value_.data, nullptr);
                    it = newLog->prev_lsn_;
                    clean(initbuffer, newLog);
                    break;
                }
            }
        }
    }
}
void RecoveryManager::clean(char *buffer, LogRecord *log_record) {
    delete[] buffer;
    delete log_record;
}
template <typename LogRecordType>
std::unique_ptr<LogRecordType> deserialize_log(const char *log_data) {
    auto log_record = std::make_unique<LogRecordType>();
    log_record->deserialize(log_data);
    return log_record;
}
