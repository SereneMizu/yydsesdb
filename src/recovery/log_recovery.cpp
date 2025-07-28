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


// ======================修改======================
// --- 【新增】 ---
// 1. 将 create_log_record 辅助函数定义在此处
std::unique_ptr<LogRecord> create_log_record(LogType log_type) {
    switch (log_type) {
        case LogType::INSERT: return std::make_unique<InsertLogRecord>();
        case LogType::DELETE: return std::make_unique<DeleteLogRecord>();
        case LogType::UPDATE: return std::make_unique<UpdateLogRecord>();
        case LogType::BEGIN:  return std::make_unique<BeginLogRecord>();
        case LogType::COMMIT: return std::make_unique<CommitLogRecord>();
        case LogType::ABORT:  return std::make_unique<AbortLogRecord>();
        // --- 【新增】 ---
        case LogType::BEGIN_CHECKPOINT: return std::make_unique<BeginCheckpointLogRecord>();
        case LogType::END_CHECKPOINT:   return std::make_unique<EndCheckpointLogRecord>();
        // --- 【新增结束】 ---
        default: return nullptr;
    }
}
// ===============================================

// ======================修改======================
/**
 * @description: 数据库启动时执行的恢复总入口
 */
void RecoveryManager::Recover(LogManager* log_manager, TransactionManager* txn_manager) {
    lsn_t max_lsn = -1;
    txn_id_t max_txn_id = -1;

    // 1. 打开日志文件并扫描，以恢复LSN和Txn ID计数器
    std::ifstream log_file(LOG_FILE_NAME, std::ios::in | std::ios::binary);

    if (log_file.is_open()) {
        char log_buffer[PAGE_SIZE];
        while (true) {
            log_file.read(log_buffer, LOG_HEADER_SIZE);
            if (log_file.gcount() < LOG_HEADER_SIZE) break;

            LogRecord header_record;
            header_record.deserialize(log_buffer); // 只反序列化头部来获取长度和基本信息

            uint32_t record_len = header_record.log_tot_len_;
            if (record_len == 0) break; // 防止死循环

            // 更新最大值
            max_lsn = std::max(max_lsn, header_record.lsn_);
            max_txn_id = std::max(max_txn_id, header_record.log_tid_);

            // 将文件指针移动到下一条记录的开头
            // 注意：这里我们已经读了头部，所以只需要再移动剩余长度
            log_file.seekg(record_len - LOG_HEADER_SIZE, std::ios_base::cur);
            if (log_file.fail()) break; // 如果移动失败（比如到了文件末尾），则退出
        }
        log_file.close();
    }

    // 2. 根据扫描结果，设置下一个将要分配的LSN和Txn ID
    lsn_t next_lsn = (max_lsn == -1) ? 0 : max_lsn + 1;
    txn_id_t next_txn_id = (max_txn_id == -1) ? 0 : max_txn_id + 1;

    // sm_manager_应该持有log_manager和txn_manager的指针
    log_manager->SetNextLSN(next_lsn);
    txn_manager->SetNextTxnId(next_txn_id);

    // --- 调试打印 ---
    std::cout << "======== [Recovery] LSN & TxnID Counters Initialized ========" << std::endl;
    std::cout << "  Next LSN will be: " << next_lsn << std::endl;
    std::cout << "  Next TxnID will be: " << next_txn_id << std::endl;

}
// ===============================================

/**
 * @description: analyze阶段，需要获得脏页表（DPT）和未完成的事务列表（ATT）
 */
void RecoveryManager::analyze() {
// ======================修改======================
// --- 调试打印 ---
std::cout << "======== [Recovery] Starting Analysis Phase... ========" << std::endl;

// 1. 从头开始，逐条读取日志文件中的记录
    std::ifstream log_file(LOG_FILE_NAME, std::ios::in | std::ios::binary);
    char log_buffer[PAGE_SIZE];

    int current_offset = 0; // 记录当前文件偏移量

    while (true) {
        // --- 【新增】在读取前记录当前文件位置 ---
        current_offset = log_file.tellg();

        log_file.read(log_buffer, LOG_HEADER_SIZE);
        if (log_file.gcount() < LOG_HEADER_SIZE) break;

        // 反序列化出头部，以获取类型和长度
        LogRecord header_record;
        header_record.deserialize(log_buffer);
        uint32_t record_len = header_record.log_tot_len_;
        if (record_len == 0) continue;
        
        // --- 【新增】填充LSN到offset的映射 ---
        lsn_to_offset_[header_record.lsn_] = current_offset;

        // 读取记录的剩余部分
        log_file.read(log_buffer + LOG_HEADER_SIZE, record_len - LOG_HEADER_SIZE);

        // 创建一个临时的、具体的日志对象来获取完整信息
        std::unique_ptr<LogRecord> log_record = create_log_record(header_record.log_type_);
        if(log_record == nullptr) continue; // 跳过未知类型
        log_record->deserialize(log_buffer);

        // 2. 根据日志类型，更新ATT和DPT
        txn_id_t txn_id = log_record->log_tid_;

        std::cout << "  [Analyze] Processing LSN: " << log_record->lsn_ 
                  << ", Type: " << LogTypeStr[log_record->log_type_] 
                  << ", TxnID: " << log_record->log_tid_ << std::endl;

        switch (log_record->log_type_) {
            case LogType::BEGIN:
                // 新事务开始，加入ATT
                active_txn_table_[txn_id] = log_record->lsn_;
                std::cout << "    -> ATT: Added Txn " << txn_id << std::endl;
                break;
            case LogType::COMMIT:
            case LogType::ABORT:
                // 事务结束，从ATT中移除
                active_txn_table_.erase(txn_id);
                std::cout << "    -> ATT: Removed Txn " << txn_id << std::endl;
                break;
            case LogType::INSERT:
            case LogType::DELETE:
            case LogType::UPDATE:
            {
                // 数据修改日志
                // a. 更新事务在ATT中的最后一条日志LSN
                active_txn_table_[txn_id] = log_record->lsn_;
                
                // --- 【核心修正】 ---
                // 2. 动态获取表名和文件句柄，以构造正确的 PageId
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

                // 检查sm_manager_中是否存在该表的文件句柄
                if (sm_manager_->fhs_.count(table_name)) {
                    RmFileHandle* fh = sm_manager_->fhs_.at(table_name).get();
                    PageId page_id = { .fd = fh->GetFd(), .page_no = rid.page_no };

                    // 3. 使用正确的PageId结构体作为键
                    if (dirty_page_table_.find(page_id) == dirty_page_table_.end()) {
                        dirty_page_table_[page_id] = log_record->lsn_;
                        // --- 调试打印 ---
                        std::cout << "    -> DPT: Added Page " << page_id.page_no << " for the first time with recLSN " << log_record->lsn_ << std::endl;
                    }
                }
                break;
            }
            default:
                break;
        }
    }
    // --- 调试打印 ---
    std::cout << "======== [Recovery] Analysis Phase Complete. ========" << std::endl;
    std::cout << "  Final Active Transaction Table (ATT) has " << active_txn_table_.size() << " transaction(s)." << std::endl;
    for(auto const& [txn, lsn] : active_txn_table_) {
        std::cout << "    - TxnID: " << txn << ", Last LSN: " << lsn << std::endl;
    }
    std::cout << "  Final Dirty Page Table (DPT) has " << dirty_page_table_.size() << " page(s)." << std::endl;
    for(auto const& [page, lsn] : dirty_page_table_) {
        std::cout << "    - PageID: {fd=" << page.fd << ", no=" << page.page_no << "}, RecLSN: " << lsn << std::endl;
    }
// ===============================================
}

/**
 * @description: 重做所有未落盘的操作
 */
void RecoveryManager::redo() {
// ======================修改======================
// --- 调试打印 ---
std::cout << "======== [Recovery] Starting Redo Phase... ========" << std::endl;

// 1. 确定从哪里开始REDO：从DPT中记录的最早的修改（最小的LSN）开始
    lsn_t start_redo_lsn = -1;
    if (!dirty_page_table_.empty()) {
        for (auto const& [page_id, lsn] : dirty_page_table_) {
            if (start_redo_lsn == -1 || lsn < start_redo_lsn) {
                start_redo_lsn = lsn;
            }
        }
    }
    if (start_redo_lsn == -1) {
        // --- 调试打印 ---
        std::cout << "  No dirty pages. Redo phase skipped." << std::endl;
        std::cout << "======== [Recovery] Redo Phase Complete. ========" << std::endl;
        return; // 没有脏页，无需REDO
    }

    // --- 调试打印 ---
    std::cout << "  Starting Redo from LSN: " << start_redo_lsn << std::endl;

    // 2. 从start_redo_lsn开始，正向扫描日志，执行REDO
    std::ifstream log_file(LOG_FILE_NAME, std::ios::in | std::ios::binary);
    // ... 定位到start_redo_lsn对应的文件偏移量 ...
    // (为简化，这里从头扫描，但可以通过一个LSN到offset的映射来优化)

    char log_buffer[PAGE_SIZE];
    while (true) {
        log_file.read(log_buffer, LOG_HEADER_SIZE);
        if (log_file.gcount() < LOG_HEADER_SIZE) break;

        LogRecord header_record;
        header_record.deserialize(log_buffer);
        uint32_t record_len = header_record.log_tot_len_;
        if (record_len == 0) continue;

        log_file.read(log_buffer + LOG_HEADER_SIZE, record_len - LOG_HEADER_SIZE);

        // 如果当前日志的LSN小于我们需要开始REDO的LSN，直接跳过
        if (header_record.lsn_ < start_redo_lsn) {
            continue;
        }

        // 只处理数据修改日志
        if (header_record.log_type_ != LogType::INSERT && header_record.log_type_ != LogType::DELETE && header_record.log_type_ != LogType::UPDATE) {
            continue;
        }

        std::unique_ptr<LogRecord> log_record = create_log_record(header_record.log_type_);
        log_record->deserialize(log_buffer);
        // --- 【补全结束】 ---

        // --- 调试打印 ---
        std::cout << "  [Redo] Processing LSN: " << log_record->lsn_ << std::endl;

        
        // 3. 检查这条日志是否需要被REDO
        // a. 获取该日志修改的页面ID (这部分逻辑和analyze中完全一样)
        std::string table_name;
        Rid rid;
        // ... (此处省略从不同log_record类型中获取table_name和rid的代码) ...
        RmFileHandle* fh = sm_manager_->fhs_.at(table_name).get();
        PageId page_id = { .fd = fh->GetFd(), .page_no = rid.page_no };

        // b. 如果这个页面不在DPT中，说明它在崩溃前肯定已经写盘了，跳过
        if (dirty_page_table_.find(page_id) == dirty_page_table_.end()) {
             // --- 调试打印 ---
            std::cout << "    -> SKIPPING (page not in DPT)." << std::endl;
            continue;
        }

        // c. 获取磁盘上该页面的PageLSN
        Page* page = buffer_pool_manager_->fetch_page(page_id);
        lsn_t page_lsn = page->get_page_lsn();
        // --- 调试打印 ---
        std::cout << "    Page " << page_id.page_no << " on-disk LSN is " << page_lsn << ". Log LSN is " << log_record->lsn_ << std::endl;

        // d. 核心判断：如果页面的LSN小于日志的LSN，说明这个修改没在盘上，需要重做
        if (page_lsn < log_record->lsn_) {
            // --- 调试打印 ---
            std::cout << "      -> REDOING operation." << std::endl;
            // e. 执行REDO操作（应用after-image）
            if (log_record->log_type_ == LogType::INSERT) {
                auto* rec = dynamic_cast<InsertLogRecord*>(log_record.get());
                fh->insert_record(rec->insert_value_.data, nullptr); // 恢复时不需要事务上下文
            } else if (log_record->log_type_ == LogType::UPDATE) {
                auto* rec = dynamic_cast<UpdateLogRecord*>(log_record.get());
                fh->update_record(rec->rid_, rec->new_value_.data, nullptr);
            }
            // 注意：ARIES中，DELETE的REDO也是确切地执行删除标记。
            // 如果您的delete_record是逻辑删除，则REDO就是执行逻辑删除。
            else if (log_record->log_type_ == LogType::DELETE) {
                 auto* rec = dynamic_cast<DeleteLogRecord*>(log_record.get());
                 fh->delete_record(rec->rid_, nullptr);
            }

            // f. 更新内存中页面的LSN
            page->set_page_lsn(log_record->lsn_);
        } else {
            // --- 调试打印 ---
            std::cout << "      -> SKIPPING operation (already applied)." << std::endl;
        }
        buffer_pool_manager_->unpin_page(page_id, true);
    }
    // --- 调试打印 ---
    std::cout << "======== [Recovery] Redo Phase Complete. ========" << std::endl;
// ===============================================
}

/**
 * @description: 回滚未完成的事务
 */
void RecoveryManager::undo() {
// ======================修改======================
// --- 调试打印 ---
std::cout << "======== [Recovery] Starting Undo Phase... ========" << std::endl;

std::ifstream log_file(LOG_FILE_NAME, std::ios::in | std::ios::binary);
    char log_buffer[PAGE_SIZE];

    // 1. 遍历所有“失败者”事务
    for (auto const& [txn_id, last_lsn] : active_txn_table_) {
        // --- 调试打印 ---
        std::cout << "  --- Undoing Transaction " << txn_id << " ---" << std::endl;
        lsn_t current_undo_lsn = last_lsn;
        
        // 2. 对每个失败者事务，沿着prev_lsn链反向追溯并执行UNDO
        while (current_undo_lsn != INVALID_LSN) {
            // --- 【补全日志读取逻辑】 ---
            // a. 使用映射表快速定位
            int offset = lsn_to_offset_.at(current_undo_lsn);
            log_file.seekg(offset);

            // b. 读取并反序列化出完整的日志记录
            log_file.read(log_buffer, LOG_HEADER_SIZE);
            LogRecord header;
            header.deserialize(log_buffer);
            log_file.read(log_buffer + LOG_HEADER_SIZE, header.log_tot_len_ - LOG_HEADER_SIZE);
            
            std::unique_ptr<LogRecord> log_record = create_log_record(header.log_type_);
            log_record->deserialize(log_buffer);
            // --- 【补全结束】 ---

            // --- 调试打印 ---
            std::cout << "    [Undo] Undoing LSN: " << log_record->lsn_ << ", Type: " << LogTypeStr[log_record->log_type_];

            // 3. 执行与日志操作相反的动作
            std::string table_name;
            RmFileHandle* fh;

            if (log_record->log_type_ == LogType::INSERT) {
                auto* rec = dynamic_cast<InsertLogRecord*>(log_record.get());
                // --- 调试打印 ---
                std::cout << " -> Deleting record at page " << rec->rid_.page_no << ", slot " << rec->rid_.slot_no << std::endl;
                table_name = std::string(rec->table_name_, rec->table_name_size_);
                fh = sm_manager_->fhs_.at(table_name).get();
                // UNDO an INSERT is to DELETE it
                fh->delete_record(rec->rid_, nullptr);

            } else if (log_record->log_type_ == LogType::DELETE) {
                 // --- 调试打印 ---
                std::cout << " -> Inserting back deleted record." << std::endl;
                auto* rec = dynamic_cast<DeleteLogRecord*>(log_record.get());
                table_name = std::string(rec->table_name_, rec->table_name_size_);
                fh = sm_manager_->fhs_.at(table_name).get();
                // UNDO a DELETE is to INSERT it back
                fh->insert_record(rec->delete_value_.data, nullptr);

            } else if (log_record->log_type_ == LogType::UPDATE) {
                auto* rec = dynamic_cast<UpdateLogRecord*>(log_record.get());
                // --- 调试打印 ---
                std::cout << " -> Applying old value to record at page " << rec->rid_.page_no << ", slot " << rec->rid_.slot_no << std::endl;
                table_name = std::string(rec->table_name_, rec->table_name_size_);
                fh = sm_manager_->fhs_.at(table_name).get();
                // UNDO an UPDATE is to apply the old_value
                fh->update_record(rec->rid_, rec->old_value_.data, nullptr);
            }
            
            // 4. 更新下一次要UNDO的日志LSN
            current_undo_lsn = log_record->prev_lsn_;
        }
    }
    // --- 调试打印 ---
    std::cout << "======== [Recovery] Undo Phase Complete. ========" << std::endl;
// ===============================================
}