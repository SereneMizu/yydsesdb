/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#pragma once

#include <map>
#include <unordered_map>
#include "log_manager.h"
#include "storage/disk_manager.h"
#include "system/sm_manager.h"
#include "storage/page.h"

class TransactionManager;
class Transaction;

// 【新增】声明一个公共的、可重用的事务回滚函数
void RollbackTransaction(TransactionManager* txn_mgr, LogManager* log_manager, SmManager* sm_manager,
                         Transaction* txn, const std::unordered_map<lsn_t, int>& lsn_to_offset);

class RedoLogsInPage {
public:
    RedoLogsInPage() { table_file_ = nullptr; }
    RmFileHandle* table_file_;
    std::vector<lsn_t> redo_logs_;   // 在该page上需要redo的操作的lsn
};

class RecoveryManager {
public:
    RecoveryManager(DiskManager* disk_manager, BufferPoolManager* buffer_pool_manager, SmManager* sm_manager) {
        disk_manager_ = disk_manager;
        buffer_pool_manager_ = buffer_pool_manager;
        sm_manager_ = sm_manager;
    }

    // ======================修改======================
    // --- 新增的恢复入口函数 ---
    void Recover(LogManager* log_manager, TransactionManager* txn_manager); 
    // ===============================================

    // void analyze();
    void redo();
    // void undo();
    // ======================修改======================
    // 【修改】修改 analyze, redo, undo 函数的声明，以便接收必要的管理器指针
    void analyze(lsn_t last_checkpoint_lsn = -1);
    void undo(LogManager* log_manager, TransactionManager* txn_manager);
    // ===============================================
private:
    LogBuffer buffer_;                                              // 读入日志
    DiskManager* disk_manager_;                                     // 用来读写文件
    BufferPoolManager* buffer_pool_manager_;                        // 对页面进行读写
    SmManager* sm_manager_;                                         // 访问数据库元数据

    // ======================修改======================
    // 为了方便，我们在类的私有成员中添加ATT和DPT
    // 请在 log_recovery.h 的 RecoveryManager 私有成员中添加：
    std::unordered_map<txn_id_t, lsn_t> active_txn_table_;
    std::unordered_map<PageId, lsn_t, PageIdHash> dirty_page_table_;
    
    // 用于UNDO阶段，可以根据LSN快速定位到日志在文件中的起始位置
    std::unordered_map<lsn_t, int> lsn_to_offset_; 
    // ===============================================
};