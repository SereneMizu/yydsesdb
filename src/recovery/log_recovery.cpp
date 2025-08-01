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
#include <vector>
#include <algorithm>
#include "transaction/transaction_manager.h" // 确保包含了这两个头文件
#include "recovery/log_manager.h"
#include "system/sm_meta.h" // 为了获取 RmFileHandle




// 辅助函数：根据日志类型创建对应的LogRecord派生类实例
std::unique_ptr<LogRecord> create_log_record(LogType log_type) {
    switch (log_type) {
        case LogType::INSERT: return std::make_unique<InsertLogRecord>();
        case LogType::DELETE: return std::make_unique<DeleteLogRecord>();
        case LogType::UPDATE: return std::make_unique<UpdateLogRecord>();
        case LogType::BEGIN:  return std::make_unique<BeginLogRecord>();
        case LogType::COMMIT: return std::make_unique<CommitLogRecord>();
        case LogType::ABORT:  return std::make_unique<AbortLogRecord>();
        case LogType::BEGIN_CHECKPOINT: return std::make_unique<BeginCheckpointLogRecord>();
        case LogType::END_CHECKPOINT:   return std::make_unique<EndCheckpointLogRecord>();
        // 【新增】
        case LogType::COMPENSATION: return std::make_unique<CompensationLogRecord>();
        default: return nullptr;
    }
}

/**
 * @description: 数据库启动时执行的恢复总入口
 */
void RecoveryManager::Recover(LogManager* log_manager, TransactionManager* txn_manager) {
    lsn_t max_lsn = -1;
    txn_id_t max_txn_id = -1;

    std::ifstream log_file(LOG_FILE_NAME, std::ios::in | std::ios::binary);
    if (log_file.is_open()) {
        char header_buffer[LOG_HEADER_SIZE];
        int current_offset = 0;
        
        while (true) {
            current_offset = log_file.tellg();
            log_file.read(header_buffer, LOG_HEADER_SIZE);

            // **新增检查1**: 确保真的读到了一个完整的头
            if (log_file.gcount() < LOG_HEADER_SIZE) {
                std::cerr << "Recovery: Reached end of log file or log is truncated at header. Stopping scan." << std::endl;
                break; // 文件结尾或不完整的头，安全退出循环
            }

            LogRecord header_record;
            header_record.deserialize(header_buffer);
            uint32_t record_len = header_record.log_tot_len_;

            // **新增检查2**: 确保从头里读出的长度是合理的
            if (record_len <= 0 || record_len > PAGE_SIZE) {
                std::cerr << "Recovery: Detected corrupted log record with invalid length: " << record_len 
                        << ". Stopping scan." << std::endl;
                break; // 损坏的记录，安全退出循环
            }

            if (record_len <= 0 || record_len > PAGE_SIZE) break; // 记录损坏，停止

            max_lsn = std::max(max_lsn, header_record.lsn_);
            max_txn_id = std::max(max_txn_id, header_record.log_tid_);
            lsn_to_offset_[header_record.lsn_] = current_offset;

            // 只移动指针，不读取剩余内容，提高效率
            log_file.seekg(record_len - LOG_HEADER_SIZE, std::ios_base::cur);
            if (log_file.fail()) break;
        }
        log_file.close();
    }

    lsn_t next_lsn = (max_lsn == -1) ? 0 : max_lsn + 1;
    txn_id_t next_txn_id = (max_txn_id == -1) ? 0 : max_txn_id + 1;
    log_manager->SetNextLSN(next_lsn);
    txn_manager->SetNextTxnId(next_txn_id);

    std::cout << "======== [Recovery] LSN & TxnID Counters Initialized & LSN Map Built ========" << std::endl;
    std::cout << "  Next LSN will be: " << next_lsn << std::endl;
    std::cout << "  Next TxnID will be: " << next_txn_id << std::endl;
    
    lsn_t last_checkpoint_lsn = -1;
    std::ifstream checkpoint_file("checkpoint.meta");
    if (checkpoint_file.is_open()) {
        checkpoint_file >> last_checkpoint_lsn;
        checkpoint_file.close();
    }
    
    analyze(last_checkpoint_lsn);
    redo();
    // undo();
    // 【修改】调用 undo 时传入 log_manager 和 txn_manager
    undo(log_manager, txn_manager); 
}

/**
 * @description: analyze阶段，需要获得脏页表（DPT）和未完成的事务列表（ATT）
 */
void RecoveryManager::analyze(lsn_t last_checkpoint_lsn) {
    std::cout << "======== [Recovery] Starting Analysis Phase... ========" << std::endl;
    std::ifstream log_file(LOG_FILE_NAME, std::ios::in | std::ios::binary);
    char log_buffer[PAGE_SIZE];

    if (last_checkpoint_lsn != -1 && lsn_to_offset_.count(last_checkpoint_lsn)) {
        log_file.seekg(lsn_to_offset_.at(last_checkpoint_lsn));
        std::cout << "  Starting analysis from last checkpoint LSN " << last_checkpoint_lsn << std::endl;
    } else {
        std::cout << "  No valid checkpoint found. Starting analysis from beginning of log." << std::endl;
    }

    // --- 【核心修正：使用最简单、最可靠的循环】 ---
    while (true) {
        log_file.read(log_buffer, LOG_HEADER_SIZE);
        if (log_file.gcount() < LOG_HEADER_SIZE) break;

        LogRecord header;
        header.deserialize(log_buffer);
        uint32_t record_len = header.log_tot_len_;
        if (record_len <= 0 || record_len > PAGE_SIZE) break;

        log_file.read(log_buffer + LOG_HEADER_SIZE, record_len - LOG_HEADER_SIZE);
        if (log_file.gcount() < record_len - LOG_HEADER_SIZE) break;

        // 现在 log_buffer 中是完整的记录，可以安全地反序列化
        std::unique_ptr<LogRecord> log_record = create_log_record(header.log_type_);
        if(log_record == nullptr) continue;
        log_record->deserialize(log_buffer);

        txn_id_t txn_id = log_record->log_tid_;
        std::cout << "  [Analyze] Processing LSN: " << log_record->lsn_ 
                  << ", Type: " << LogTypeStr[log_record->log_type_] 
                  << ", TxnID: " << log_record->log_tid_ << std::endl;

        switch (log_record->log_type_) {
            case LogType::BEGIN:
                active_txn_table_[txn_id] = log_record->lsn_;
                std::cout << "    -> ATT: Added Txn " << txn_id << std::endl;
                break;
            case LogType::COMMIT:
            case LogType::ABORT:
                active_txn_table_.erase(txn_id);
                std::cout << "    -> ATT: Removed Txn " << txn_id << std::endl;
                break;
            case LogType::INSERT:
            case LogType::DELETE:
            case LogType::UPDATE:
            {
                active_txn_table_[txn_id] = log_record->lsn_;
                
                std::string table_name;
                Rid rid;
                
                if (log_record->log_type_ == LogType::INSERT) {
                    auto* rec = dynamic_cast<InsertLogRecord*>(log_record.get());
                    table_name = std::string(rec->table_name_, rec->table_name_size_);
                    rid = rec->rid_;
                } else if (log_record->log_type_ == LogType::DELETE) {
                    auto* rec = dynamic_cast<DeleteLogRecord*>(log_record.get());
                    table_name = std::string(rec->table_name_, rec->table_name_size_);
                    rid = rec->rid_;
                } else { // UPDATE
                    auto* rec = dynamic_cast<UpdateLogRecord*>(log_record.get());
                    table_name = std::string(rec->table_name_, rec->table_name_size_);
                    rid = rec->rid_;
                }

                if (sm_manager_->fhs_.count(table_name)) {
                    RmFileHandle* fh = sm_manager_->fhs_.at(table_name).get();
                    PageId page_id = { .fd = fh->GetFd(), .page_no = rid.page_no };

                    if (dirty_page_table_.find(page_id) == dirty_page_table_.end()) {
                        dirty_page_table_[page_id] = log_record->lsn_;
                        std::cout << "    -> DPT: Added Page " << page_id.page_no << " for the first time with recLSN " << log_record->lsn_ << std::endl;
                    }
                }
                break;
            }
            default:
                break;
        }
    }

    std::cout << "======== [Recovery] Analysis Phase Complete. ========" << std::endl;
    std::cout << "  Final Active Transaction Table (ATT) has " << active_txn_table_.size() << " transaction(s)." << std::endl;
    for(auto const& [txn, lsn] : active_txn_table_) {
        std::cout << "    - TxnID: " << txn << ", Last LSN: " << lsn << std::endl;
    }
    std::cout << "  Final Dirty Page Table (DPT) has " << dirty_page_table_.size() << " page(s)." << std::endl;
    for(auto const& [page, lsn] : dirty_page_table_) {
        std::cout << "    - PageID: {fd=" << page.fd << ", no=" << page.page_no << "}, RecLSN: " << lsn << std::endl;
    }
}

/**
 * @description: 重做所有未落盘的操作
 */
void RecoveryManager::redo() {
    std::cout << "======== [Recovery] Starting Redo Phase... ========" << std::endl;

    lsn_t start_redo_lsn = -1;
    if (!dirty_page_table_.empty()) {
        for (auto const& [page_id, lsn] : dirty_page_table_) {
            if (start_redo_lsn == -1 || lsn < start_redo_lsn) {
                start_redo_lsn = lsn;
            }
        }
    }
    if (start_redo_lsn == -1) {
        std::cout << "  No dirty pages. Redo phase skipped." << std::endl;
        std::cout << "======== [Recovery] Redo Phase Complete. ========" << std::endl;
        return;
    }

    std::cout << "  Starting Redo from LSN: " << start_redo_lsn << std::endl;

    std::ifstream log_file(LOG_FILE_NAME, std::ios::in | std::ios::binary);
    char log_buffer[PAGE_SIZE];

    // --- 【核心修正：使用最简单、最可靠的循环】 ---
    while (true) {
        log_file.read(log_buffer, LOG_HEADER_SIZE);
        if (log_file.gcount() < LOG_HEADER_SIZE) break;

        LogRecord header;
        header.deserialize(log_buffer);
        uint32_t record_len = header.log_tot_len_;
        if (record_len <= 0 || record_len > PAGE_SIZE) break;

        // 优化：如果不需要redo，只移动指针，不读取记录体
        if (header.lsn_ < start_redo_lsn) {
            log_file.seekg(record_len - LOG_HEADER_SIZE, std::ios_base::cur);
            continue;
        }

        log_file.read(log_buffer + LOG_HEADER_SIZE, record_len - LOG_HEADER_SIZE);
        if (log_file.gcount() < record_len - LOG_HEADER_SIZE) break;

        std::unique_ptr<LogRecord> log_record = create_log_record(header.log_type_);
        if(log_record == nullptr) continue;
        log_record->deserialize(log_buffer);
        
        if (log_record->log_type_ != LogType::INSERT && log_record->log_type_ != LogType::DELETE && log_record->log_type_ != LogType::UPDATE) {
            continue;
        }

        std::cout << "  [Redo] Processing LSN: " << log_record->lsn_ << std::endl;

        // --- 【核心修正：补全此部分】 ---
        std::string table_name;
        Rid rid;
        
        if (log_record->log_type_ == LogType::INSERT) {
            auto* rec = dynamic_cast<InsertLogRecord*>(log_record.get());
            table_name = std::string(rec->table_name_, rec->table_name_size_);
            rid = rec->rid_;
        } else if (log_record->log_type_ == LogType::DELETE) {
            auto* rec = dynamic_cast<DeleteLogRecord*>(log_record.get());
            table_name = std::string(rec->table_name_, rec->table_name_size_);
            rid = rec->rid_;
        } else { // UPDATE
            auto* rec = dynamic_cast<UpdateLogRecord*>(log_record.get());
            table_name = std::string(rec->table_name_, rec->table_name_size_);
            rid = rec->rid_;
        }

        if (sm_manager_->fhs_.count(table_name) == 0) {
            continue;
        }
        RmFileHandle* fh = sm_manager_->fhs_.at(table_name).get();
        PageId page_id = { .fd = fh->GetFd(), .page_no = rid.page_no };
        
        if (dirty_page_table_.find(page_id) == dirty_page_table_.end()) {
            std::cout << "    -> SKIPPING (page not in DPT)." << std::endl;
            continue;
        }

        Page* page = buffer_pool_manager_->fetch_page(page_id);
        lsn_t page_lsn = page->get_page_lsn();
        std::cout << "    Page " << page_id.page_no << " on-disk LSN is " << page_lsn << ". Log LSN is " << log_record->lsn_ << std::endl;

        if (page_lsn < log_record->lsn_) {
            std::cout << "      -> REDOING operation." << std::endl;
            if (log_record->log_type_ == LogType::INSERT) {
                auto* rec = dynamic_cast<InsertLogRecord*>(log_record.get());
                // fh->insert_record(rec->insert_value_.data, nullptr);
                fh->insert_record(rec->rid_, rec->insert_value_.data);
            } else if (log_record->log_type_ == LogType::UPDATE) {
                auto* rec = dynamic_cast<UpdateLogRecord*>(log_record.get());
                fh->update_record(rec->rid_, rec->new_value_.data, nullptr);
            } else if (log_record->log_type_ == LogType::DELETE) {
                 auto* rec = dynamic_cast<DeleteLogRecord*>(log_record.get());
                 fh->delete_record(rec->rid_, nullptr);
            }
            page->set_page_lsn(log_record->lsn_);
        } else {
            std::cout << "      -> SKIPPING operation (already applied)." << std::endl;
        }
        buffer_pool_manager_->unpin_page(page_id, true);
    }
    std::cout << "======== [Recovery] Redo Phase Complete. ========" << std::endl;
}


/**
 * @description: 回滚未完成的事务
 */
// void RecoveryManager::undo() {
//     std::cout << "======== [Recovery] Starting Undo Phase... ========" << std::endl;

//     std::ifstream log_file(LOG_FILE_NAME, std::ios::in | std::ios::binary);
//     char log_buffer[PAGE_SIZE];

//     for (auto const& [txn_id, last_lsn] : active_txn_table_) {
//         std::cout << "  --- Undoing Transaction " << txn_id << " ---" << std::endl;
//         lsn_t current_undo_lsn = last_lsn;
        
//         while (current_undo_lsn != INVALID_LSN) {
//         // 1. 读取 current_undo_lsn 对应的原始日志记录 (original_log_record)
//             int offset = lsn_to_offset_.at(current_undo_lsn);
//             log_file.seekg(offset);

//             log_file.read(log_buffer, LOG_HEADER_SIZE);
//             LogRecord header;
//             header.deserialize(log_buffer);
//             log_file.read(log_buffer + LOG_HEADER_SIZE, header.log_tot_len_ - LOG_HEADER_SIZE);
            
//             std::unique_ptr<LogRecord> log_record = create_log_record(header.log_type_);
//             if(log_record == nullptr) { // 如果是检查点等非UNDO日志，跳过
//                 // 但仍需追溯上一条
//                 current_undo_lsn = header.prev_lsn_;
//                 continue;
//             }
//             log_record->deserialize(log_buffer);
            
//             std::cout << "    [Undo] Undoing LSN: " << log_record->lsn_ << ", Type: " << LogTypeStr[log_record->log_type_];

//             std::string table_name;
//             RmFileHandle* fh;

//             // 在执行完数据页的逆操作后，执行索引的逆操作
//             if (log_record->log_type_ == LogType::INSERT) {
//                 auto* rec = dynamic_cast<InsertLogRecord*>(log_record.get());
//                 std::cout << " -> Deleting record at page " << rec->rid_.page_no << ", slot " << rec->rid_.slot_no << std::endl;
//                 table_name = std::string(rec->table_name_, rec->table_name_size_);
//                 fh = sm_manager_->fhs_.at(table_name).get();
                
//                 // 1. 数据操作
//                 fh->delete_record(rec->rid_, nullptr);

//                 // 2. 【新增】索引的逻辑 UNDO
//                 TabMeta& tab = sm_manager_->db_.get_table(table_name);
//                 for (auto& index_meta : tab.indexes) {
//                     auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(table_name, index_meta.cols)).get();
//                     // 从插入的记录数据中构造出 key
//                     char key[index_meta.col_tot_len];
//                     int offset = 0;
//                     for(const auto& col : index_meta.cols) {
//                         memcpy(key + offset, rec->insert_value_.data + col.offset, col.len);
//                         offset += col.len;
//                     }
//                     // 执行与INSERT相反的操作：DELETE
//                     ih->delete_entry(key, nullptr, INVALID_LSN); // 此处 txn 和 lsn 无需提供
//                 }
//             } else if (log_record->log_type_ == LogType::DELETE) {
//                 std::cout << " -> Inserting back deleted record." << std::endl;
//                 auto* rec = dynamic_cast<DeleteLogRecord*>(log_record.get());
//                 table_name = std::string(rec->table_name_, rec->table_name_size_);
//                 fh = sm_manager_->fhs_.at(table_name).get();
//                 // fh->insert_record(rec->delete_value_.data, nullptr);
                
//                 // 1. 数据操作 (已实现)
//                 fh->insert_record(rec->rid_, rec->delete_value_.data);

//                 // 2. 【新增】索引的逻辑 UNDO
//                 TabMeta& tab = sm_manager_->db_.get_table(table_name);
//                 for (auto& index_meta : tab.indexes) {
//                     auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(table_name, index_meta.cols)).get();
//                     // 从被删除的记录数据中构造出 key
//                     char key[index_meta.col_tot_len];
//                     int offset = 0;
//                     for(const auto& col : index_meta.cols) {
//                         memcpy(key + offset, rec->delete_value_.data + col.offset, col.len);
//                         offset += col.len;
//                     }
//                     // 执行与DELETE相反的操作：INSERT
//                     ih->insert_entry(key, rec->rid_, nullptr, INVALID_LSN); // 此处 txn 和 lsn 无需提供
//                 }
//             } else if (log_record->log_type_ == LogType::UPDATE) {
//                 auto* rec = dynamic_cast<UpdateLogRecord*>(log_record.get());
//                 std::cout << " -> Applying old value to record at page " << rec->rid_.page_no << ", slot " << rec->rid_.slot_no << std::endl;
//                 table_name = std::string(rec->table_name_, rec->table_name_size_);
//                 fh = sm_manager_->fhs_.at(table_name).get();
                
//                 // 1. 数据操作 (已实现)
//                 fh->update_record(rec->rid_, rec->old_value_.data, nullptr);

//                 // 2. 【新增】索引的逻辑 UNDO (先删除新 key，再插入旧 key)
//                 TabMeta& tab = sm_manager_->db_.get_table(table_name);
//                 for (auto& index_meta : tab.indexes) {
//                     auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(table_name, index_meta.cols)).get();
                    
//                     // 从新值构造 new_key 并删除
//                     char new_key[index_meta.col_tot_len];
//                     int offset = 0;
//                     for(const auto& col : index_meta.cols) {
//                         memcpy(new_key + offset, rec->new_value_.data + col.offset, col.len);
//                         offset += col.len;
//                     }
//                     ih->delete_entry(new_key, nullptr, INVALID_LSN);
                    
//                     // 从旧值构造 old_key 并插入
//                     char old_key[index_meta.col_tot_len];
//                     offset = 0;
//                     for(const auto& col : index_meta.cols) {
//                         memcpy(old_key + offset, rec->old_value_.data + col.offset, col.len);
//                         offset += col.len;
//                     }
//                     ih->insert_entry(old_key, rec->rid_, nullptr, INVALID_LSN);
//                 }
//             }
            
//             current_undo_lsn = log_record->prev_lsn_;
//         }
//     }
//     std::cout << "======== [Recovery] Undo Phase Complete. ========" << std::endl;
// }
// 【修改】更新函数定义以匹配头文件
void RecoveryManager::undo(LogManager* log_manager, TransactionManager* txn_manager) {
    std::cout << "======== [Recovery] Starting Undo Phase... ========" << std::endl;

    std::ifstream log_file(LOG_FILE_NAME, std::ios::in | std::ios::binary);
    char log_buffer[PAGE_SIZE];

    // 对每一个在 ATT 中的 loser 事务进行回滚
    for (auto const& [txn_id, last_lsn] : active_txn_table_) {
        std::cout << "  --- Undoing Transaction " << txn_id << " ---" << std::endl;
        lsn_t current_lsn = last_lsn;
        
        // 沿着 prev_lsn 链条回滚
        while (current_lsn != INVALID_LSN) {
            // 1. 读取当前需要处理的日志记录
            int offset = lsn_to_offset_.at(current_lsn);
            log_file.seekg(offset);

            log_file.read(log_buffer, LOG_HEADER_SIZE);
            LogRecord header;
            header.deserialize(log_buffer);
            log_file.read(log_buffer + LOG_HEADER_SIZE, header.log_tot_len_ - LOG_HEADER_SIZE);
            
            std::unique_ptr<LogRecord> log_record = create_log_record(header.log_type_);
            if(log_record == nullptr) { // 跳过不支持的日志类型
                 current_lsn = header.prev_lsn_;
                 continue;
            }
            log_record->deserialize(log_buffer);

            // 2. 判断日志类型
            if (log_record->log_type_ == LogType::COMPENSATION) {
                // 如果是CLR，说明这个操作已经被回滚过了，我们不需要做物理回滚
                // 直接跳到下一个需要回滚的操作即可
                auto* clr = dynamic_cast<CompensationLogRecord*>(log_record.get());
                std::cout << "    [Undo] Found CLR for LSN " << log_record->lsn_ << ". Skipping to next undo LSN: " << clr->undo_next_lsn_ << std::endl;
                current_lsn = clr->undo_next_lsn_;
            } else {
                // 如果是数据修改日志 (INSERT/DELETE/UPDATE)，则需要执行物理回滚并写CLR
                if (log_record->log_type_ == LogType::INSERT || log_record->log_type_ == LogType::DELETE || log_record->log_type_ == LogType::UPDATE) {
                    
                    // 3. 写一条 CLR
                    Transaction* txn = txn_manager->get_transaction(txn_id);
                    CompensationLogRecord clr(txn_id, txn->get_prev_lsn(), log_record->prev_lsn_);
                    lsn_t clr_lsn = log_manager->add_log_to_buffer(&clr);
                    txn->set_prev_lsn(clr_lsn);
                    
                    std::cout << "    [Undo] Undoing LSN: " << log_record->lsn_ << ", Type: " << LogTypeStr[log_record->log_type_] 
                              << ". Wrote CLR with LSN: " << clr_lsn << std::endl;

                    // 4. 执行物理逆操作
                    std::string table_name;
                    RmFileHandle* fh;

                    if (log_record->log_type_ == LogType::INSERT) {
                        auto* rec = dynamic_cast<InsertLogRecord*>(log_record.get());
                        table_name = std::string(rec->table_name_, rec->table_name_size_);
                        fh = sm_manager_->fhs_.at(table_name).get();
                        fh->delete_record(rec->rid_, nullptr);
                        
                        TabMeta& tab = sm_manager_->db_.get_table(table_name);
                        for (auto& index_meta : tab.indexes) {
                            auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(table_name, index_meta.cols)).get();
                            char key[index_meta.col_tot_len];
                            int key_offset = 0;
                            for(const auto& col : index_meta.cols) {
                                memcpy(key + key_offset, rec->insert_value_.data + col.offset, col.len);
                                key_offset += col.len;
                            }
                            ih->delete_entry(key, nullptr, INVALID_LSN);
                        }
                    } else if (log_record->log_type_ == LogType::DELETE) {
                        auto* rec = dynamic_cast<DeleteLogRecord*>(log_record.get());
                        table_name = std::string(rec->table_name_, rec->table_name_size_);
                        fh = sm_manager_->fhs_.at(table_name).get();
                        fh->insert_record(rec->rid_, rec->delete_value_.data);

                        TabMeta& tab = sm_manager_->db_.get_table(table_name);
                        for (auto& index_meta : tab.indexes) {
                           auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(table_name, index_meta.cols)).get();
                           char key[index_meta.col_tot_len];
                           int key_offset = 0;
                           for(const auto& col : index_meta.cols) {
                               memcpy(key + key_offset, rec->delete_value_.data + col.offset, col.len);
                               key_offset += col.len;
                           }
                           ih->insert_entry(key, rec->rid_, nullptr, INVALID_LSN);
                        }
                    } else if (log_record->log_type_ == LogType::UPDATE) {
                        auto* rec = dynamic_cast<UpdateLogRecord*>(log_record.get());
                        table_name = std::string(rec->table_name_, rec->table_name_size_);
                        fh = sm_manager_->fhs_.at(table_name).get();
                        fh->update_record(rec->rid_, rec->old_value_.data, nullptr);
                        
                        TabMeta& tab = sm_manager_->db_.get_table(table_name);
                        for (auto& index_meta : tab.indexes) {
                           auto ih = sm_manager_->ihs_.at(sm_manager_->get_ix_manager()->get_index_name(table_name, index_meta.cols)).get();
                           
                           // 【补全】删除新值的索引
                           char new_key[index_meta.col_tot_len];
                           int new_key_offset = 0;
                           for(const auto& col : index_meta.cols) {
                               memcpy(new_key + new_key_offset, rec->new_value_.data + col.offset, col.len);
                               new_key_offset += col.len;
                           }
                           ih->delete_entry(new_key, nullptr, INVALID_LSN);
                           
                           // 【补全】插入旧值的索引
                           char old_key[index_meta.col_tot_len];
                           int old_key_offset = 0;
                           for(const auto& col : index_meta.cols) {
                               memcpy(old_key + old_key_offset, rec->old_value_.data + col.offset, col.len);
                               old_key_offset += col.len;
                           }
                           ih->insert_entry(old_key, rec->rid_, nullptr, INVALID_LSN);
                        }
                    }
                }
                // 5. 不论当前日志是否需要物理回滚，都继续沿着事务的原始链条向前
                current_lsn = log_record->prev_lsn_;
            }
        }
    }
    log_manager->flush_log_to_disk(); // 回滚结束后，确保所有 CLR 都已刷盘
    std::cout << "======== [Recovery] Undo Phase Complete. ========" << std::endl;
}