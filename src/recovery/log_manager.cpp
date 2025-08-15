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

// 添加日志到缓冲区
lsn_t LogManager::add_log_to_buffer(LogRecord* log_record) {

    std::unique_lock<std::mutex> lock(latch_);

    lsn_t current_lsn = global_lsn_++;
    log_record->lsn_ = current_lsn;

    if (current_buffer_->is_full(log_record->log_tot_len_)) {
        current_buffer_.swap(flush_buffer_);
        lsn_in_flush_buffer_ = current_lsn - 1; // 记录上一条（即刚满的buffer的最后一条）的lsn
        
        cv_.notify_one(); // 唤醒后台线程来处理满的flush_buffer_
        
        cv_.wait(lock, [this] { return flush_buffer_->offset_ == 0; });
    }

    // 将新日志写入当前缓冲区
    char temp_buf[log_record->log_tot_len_];
    log_record->serialize(temp_buf);
    current_buffer_->append(temp_buf, log_record->log_tot_len_);
    return current_lsn;
}

// 等待直到指定的lsn被刷盘
void LogManager::WaitForFlush(lsn_t lsn) {
    std::unique_lock<std::mutex> lock(latch_);
    if (lsn > persist_lsn_) {
        // 唤醒刷盘线程，以防它正在休眠
        if (current_buffer_->offset_ > 0) {
             cv_.notify_one();
        }

        auto start_time = std::chrono::high_resolution_clock::now();
        flush_cv_.wait(lock, [this, lsn] { return persist_lsn_ >= lsn || stop_flusher_; });
        auto end_time = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);
    }
}

// 后台刷盘线程主函数
void LogManager::flush_thread_main() {
    while (!stop_flusher_) {
        std::unique_lock<std::mutex> lock(latch_);
        
        cv_.wait_for(lock, log_timeout, [this] {
            return current_buffer_->offset_ > 0 || stop_flusher_;
        });
        
        if (stop_flusher_) return;

        // 如果等待超时或被唤醒，且当前缓冲区有内容，则准备刷盘
        if (current_buffer_->offset_ > 0) {
            current_buffer_.swap(flush_buffer_);
            lsn_in_flush_buffer_ = global_lsn_ - 1; // 记录当前要刷盘的buffer的最后一条日志的LSN
        }

        // 必须释放锁才能进行磁盘I/O
        lock.unlock();

        if (flush_buffer_->offset_ > 0) {
            disk_manager_->write_log(flush_buffer_->buffer_, flush_buffer_->offset_);

            // 重新加锁以安全地修改共享状态
            lock.lock();
            
            persist_lsn_ = lsn_in_flush_buffer_; // 精确更新 persist_lsn
            flush_buffer_->clear();
            lsn_in_flush_buffer_ = INVALID_LSN;

            // 唤醒所有可能在等待刷盘的线程 (commit/abort)
            flush_cv_.notify_all();
            // 唤醒可能因缓冲区满而等待的 add_log_to_buffer 线程
            cv_.notify_all(); 
        }
    }
}

/**
 * @brief 强制将所有缓冲区的日志刷到磁盘，并等待完成
 */
void LogManager::ForceFlushAll() {
    lsn_t last_generated_lsn = global_lsn_.load() - 1;

    // 如果系统从未生成过任何日志，则无需操作
    if (last_generated_lsn < 0) {
        return;
    }

    // 调用我们现有的等待函数，等待直到最后一个日志被刷盘
    WaitForFlush(last_generated_lsn);
}