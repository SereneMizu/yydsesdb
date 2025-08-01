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

// 【修改】将构造函数的实现移到 .cpp 文件中
LogManager::LogManager(DiskManager* disk_manager)
    : disk_manager_(disk_manager),
      log_buffer_a_(std::make_unique<LogBuffer>()),
      log_buffer_b_(std::make_unique<LogBuffer>()),
      current_writing_buffer_(&*log_buffer_a_),
      pending_flush_buffer_(nullptr) {
    // 启动后台日志线程
    logger_thread_ = std::thread(&LogManager::run_logger_thread, this);
}

// 【修改】将析构函数的实现移到 .cpp 文件中
LogManager::~LogManager() {
    stop_logger_ = true;
    cv_.notify_one(); 
    if (logger_thread_.joinable()) {
        logger_thread_.join();
    }
}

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

    // 如果当前缓冲区满了，就唤醒日志线程去处理
    if (current_writing_buffer_->is_full(log_record->log_tot_len_)) {
        cv_.notify_one();
        // 等待日志线程交换缓冲区
        cv_.wait(lock, [&]{ return !current_writing_buffer_->is_full(log_record->log_tot_len_); });
    }

    // 记录偏移量并序列化
    int record_offset = log_file_offset_ + current_writing_buffer_->offset_;
    lsn_to_offset_[assigned_lsn] = record_offset;
    log_record->serialize(current_writing_buffer_->buffer_ + current_writing_buffer_->offset_);
    current_writing_buffer_->offset_ += log_record->log_tot_len_;

    return assigned_lsn;
// ===============================================
}

void LogManager::wait_for_flush(lsn_t lsn) {
    std::unique_lock<std::mutex> lock(latch_);
    
    // 如果需要的 lsn 还没被刷盘，就唤醒日志线程并等待
    if (lsn > persist_lsn_) {
        cv_.notify_one();
        cv_.wait(lock, [&]{ return lsn <= persist_lsn_; });
    }
}

void LogManager::run_logger_thread() {
    while (!stop_logger_) {
        std::unique_lock<std::mutex> lock(latch_);
        
        cv_.wait_for(lock, std::chrono::milliseconds(10), [&] {
            return (current_writing_buffer_->offset_ > 0) || stop_logger_;
        });

        if (stop_logger_ && current_writing_buffer_->offset_ == 0) {
            break;
        }

        // 如果没有日志需要刷盘，则继续等待
        if (current_writing_buffer_->offset_ == 0) {
            continue;
        }

        // 【核心修正】在释放锁进行 I/O 之前，记录下本次要刷盘的最高 LSN
        lsn_t lsn_to_flush = global_lsn_.load() - 1;
        
        // 交换缓冲区
        assert(pending_flush_buffer_ == nullptr);
        pending_flush_buffer_ = current_writing_buffer_;
        current_writing_buffer_ = (pending_flush_buffer_ == &*log_buffer_a_) ? &*log_buffer_b_ : &*log_buffer_a_;
        current_writing_buffer_->offset_ = 0;
        
        // 唤醒可能因为缓冲区满了而等待的工作线程
        cv_.notify_all();
    
        // 释放锁，进行耗时的 I/O 操作
        lock.unlock();

        disk_manager_->write_log(pending_flush_buffer_->buffer_, pending_flush_buffer_->offset_);
        disk_manager_->sync_log();

        // I/O 结束后，重新获取锁以更新状态
        lock.lock();

        log_file_offset_ += pending_flush_buffer_->offset_;
        
        // 【核心修正】使用之前记录的 lsn_to_flush 来更新 persist_lsn_
        persist_lsn_ = lsn_to_flush;
        
        pending_flush_buffer_->offset_ = 0;
        pending_flush_buffer_ = nullptr;
        
        // 唤醒所有正在等待刷盘的事务
        cv_.notify_all();
    }
}

/**
 * @description: 把日志缓冲区的内容刷到磁盘中，由于目前只设置了一个缓冲区，因此需要阻塞其他日志操作
 */
// void LogManager::flush_log_to_disk() {
// // ======================修改======================
// // 步骤 1: 获取互斥锁，保证线程安全
//     std::unique_lock<std::mutex> lock(latch_);

//     // 步骤 2: 如果缓冲区为空，则无需任何操作
//     if (log_buffer_.offset_ == 0) {
//         return;
//     }

//     // 步骤 3: 将日志缓冲区的内容写入磁盘上的日志文件
//     disk_manager_->write_log(log_buffer_.buffer_, log_buffer_.offset_);
    
//     // ======================修改======================
//     // 更新文件总偏移量
//     log_file_offset_ += log_buffer_.offset_;
//     // ===============================================

//     // 步骤 4: 更新已持久化的LSN。此时缓冲区里最后一条日志的LSN是 global_lsn_ - 1
//     persist_lsn_ = global_lsn_.load() - 1;

//     // 步骤 5: 重置日志缓冲区，准备接收新的日志
//     log_buffer_.offset_ = 0;
// // ===============================================
// }
