/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include <cstring>
#include "log_manager.h"

/**
 * @description: 添加日志记录到日志缓冲区中，并返回日志记录号
 * @param {LogRecord*} log_record 要写入缓冲区的日志记录
 * @return {lsn_t} 返回该日志的日志记录号
 */
lsn_t LogManager::add_log_to_buffer(LogRecord* log_record) {
// ======================修改======================
    // 步骤 1: 获取互斥锁，保证线程安全
    std::unique_lock<std::mutex> lock(latch_);

    // 步骤 1: 分配LSN
    lsn_t assigned_lsn = global_lsn_.fetch_add(1);
    log_record->lsn_ = assigned_lsn;

    // 步骤 2: 【新增】处理超大日志记录的情况
    if (log_record->log_tot_len_ > LOG_BUFFER_SIZE) {
        // a. 如果缓冲区有内容，先将其刷盘，确保日志顺序
        if (log_buffer_.offset_ > 0) {
            disk_manager_->write_log(log_buffer_.buffer_, log_buffer_.offset_);
            log_file_offset_ += log_buffer_.offset_;
            log_buffer_.offset_ = 0;
        }

        // b. 直接将超大日志写入磁盘
        char* temp_buffer = new char[log_record->log_tot_len_];
        log_record->serialize(temp_buffer);
        disk_manager_->write_log(temp_buffer, log_record->log_tot_len_);
        delete[] temp_buffer;

        // c. 更新lsn_to_offset映射和文件总大小
        lsn_to_offset_[assigned_lsn] = log_file_offset_;
        log_file_offset_ += log_record->log_tot_len_;
        
        // d. 更新持久化LSN
        persist_lsn_ = assigned_lsn;

        return assigned_lsn;
    }

    // 步骤 3: 处理普通日志记录
    // a. 如果缓冲区空间不足，则刷盘
    if (log_buffer_.is_full(log_record->log_tot_len_)) {
        disk_manager_->write_log(log_buffer_.buffer_, log_buffer_.offset_);
        log_file_offset_ += log_buffer_.offset_;
        log_buffer_.offset_ = 0;
        persist_lsn_ = assigned_lsn - 1;
    }
    
    // b. 【新增】计算并记录当前日志的绝对文件偏移量
    int record_offset = log_file_offset_ + log_buffer_.offset_;
    lsn_to_offset_[assigned_lsn] = record_offset;

    // c. 将日志序列化到缓冲区
    log_record->serialize(log_buffer_.buffer_ + log_buffer_.offset_);
    log_buffer_.offset_ += log_record->log_tot_len_;

    return assigned_lsn;
// ===============================================
}

/**
 * @description: 把日志缓冲区的内容刷到磁盘中，由于目前只设置了一个缓冲区，因此需要阻塞其他日志操作
 */
void LogManager::flush_log_to_disk() {
// ======================修改======================
// 步骤 1: 获取互斥锁，保证线程安全
    std::unique_lock<std::mutex> lock(latch_);

    // 步骤 2: 如果缓冲区为空，则无需任何操作
    if (log_buffer_.offset_ == 0) {
        return;
    }

    // 步骤 3: 将日志缓冲区的内容写入磁盘上的日志文件
    disk_manager_->write_log(log_buffer_.buffer_, log_buffer_.offset_);
    
    // ======================修改======================
    // 更新文件总偏移量
    log_file_offset_ += log_buffer_.offset_;
    // ===============================================

    // 步骤 4: 更新已持久化的LSN。此时缓冲区里最后一条日志的LSN是 global_lsn_ - 1
    persist_lsn_ = global_lsn_.load() - 1;

    // 步骤 5: 重置日志缓冲区，准备接收新的日志
    log_buffer_.offset_ = 0;
// ===============================================
}
