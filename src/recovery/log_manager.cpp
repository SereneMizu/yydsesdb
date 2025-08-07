/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "log_manager.h"

#include <cstring>

/**
 * @description: 添加日志记录到日志缓冲区中，并返回日志记录号
 * @param {LogRecord*} log_record 要写入缓冲区的日志记录
 * @return {lsn_t} 返回该日志的日志记录号
 */
lsn_t LogManager::add_log_to_buffer(LogRecord* log_record) {
//     std::unique_lock<std::mutex> lock(latch_);  // 使用unique_lock以便手动解锁

//     // 检查日志记录是否超过缓冲区容量
//     if (log_record->log_tot_len_ > LOG_BUFFER_SIZE) {
//         // 处理超大日志：直接写入磁盘
//         lock.unlock();
//         lsn_t lsn = global_lsn_++;
//         log_record->lsn_ = lsn;
//         disk_manager_->write_log(reinterpret_cast<char*>(log_record), log_record->log_tot_len_);
//         persist_lsn_ = lsn;
//         return lsn;
//     }

//     // 缓冲区空间不足时刷盘
//     while (log_buffer_.is_full(log_record->log_tot_len_)) {
//         lock.unlock();  // 释放锁避免I/O阻塞
//         flush_log_to_disk();
//         lock.lock();  // 重新获取锁
//     }

//     // 分配LSN并添加到缓冲区
//     log_record->lsn_ = global_lsn_++;
//     log_record->serialize(log_buffer_.buffer_+)
//     log_buffer_.append(log_record);
//     is_dirty_ = true;

//     return log_record->lsn_;
}

/**
 * @description: 把日志缓冲区的内容刷到磁盘中，由于目前只设置了一个缓冲区，因此需要阻塞其他日志操作
 */
void LogManager::flush_log_to_disk() {
//     std::scoped_lock lock(latch_);  // 加锁保证原子操作

//     if (log_buffer_.offset_ == 0) {
//         return;  // 缓冲区为空时无需刷盘
//     }

//     // 写入磁盘并更新持久化LSN
//     disk_manager_->write_log(log_buffer_.buffer_, log_buffer_.offset_);
//     persist_lsn_ = global_lsn_ - 1;  // 最后一条日志的LSN

//     // 重置缓冲区
//     log_buffer_.offset_ = 0;
//     memset(log_buffer_.buffer_, 0, LOG_BUFFER_SIZE);  // 清空缓冲区内容
}
