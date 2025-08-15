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

#include <mutex>
#include <vector>
#include <iostream>
#include <thread>               // 用于 std::thread
#include <condition_variable>   // 用于 std::condition_variable
#include <atomic>
#include "log_defs.h"
#include "common/config.h"
#include "record/rm_defs.h"
#include "storage/disk_manager.h" // 假设包含了DiskManager

/* 日志记录对应操作的类型 */
enum LogType: int {
    UPDATE = 0,
    INSERT,
    DELETE,
    BEGIN,
    COMMIT,
    ABORT
};
static std::string LogTypeStr[] = {
    "UPDATE",
    "INSERT",
    "DELETE",
    "BEGIN",
    "COMMIT",
    "ABORT"
};

class LogRecord {
public:
    LogType log_type_;         /* 日志对应操作的类型 */
    lsn_t lsn_;                /* 当前日志的lsn */
    uint32_t log_tot_len_;     /* 整个日志记录的长度 */
    txn_id_t log_tid_;         /* 创建当前日志的事务ID */
    lsn_t prev_lsn_;           /* 事务创建的前一条日志记录的lsn，用于undo */

    // 把日志记录序列化到dest中
    virtual void serialize (char* dest) const {
        memcpy(dest + OFFSET_LOG_TYPE, &log_type_, sizeof(LogType));
        memcpy(dest + OFFSET_LSN, &lsn_, sizeof(lsn_t));
        memcpy(dest + OFFSET_LOG_TOT_LEN, &log_tot_len_, sizeof(uint32_t));
        memcpy(dest + OFFSET_LOG_TID, &log_tid_, sizeof(txn_id_t));
        memcpy(dest + OFFSET_PREV_LSN, &prev_lsn_, sizeof(lsn_t));
    }
    // 从src中反序列化出一条日志记录
    virtual void deserialize(const char* src) {
        log_type_ = *reinterpret_cast<const LogType*>(src);
        lsn_ = *reinterpret_cast<const lsn_t*>(src + OFFSET_LSN);
        log_tot_len_ = *reinterpret_cast<const uint32_t*>(src + OFFSET_LOG_TOT_LEN);
        log_tid_ = *reinterpret_cast<const txn_id_t*>(src + OFFSET_LOG_TID);
        prev_lsn_ = *reinterpret_cast<const lsn_t*>(src + OFFSET_PREV_LSN);
    }
    // used for debug
    virtual void format_print() {
        std::cout << "log type in father_function: " << LogTypeStr[log_type_] << "\n";
        printf("Print Log Record:\n");
        printf("log_type_: %s\n", LogTypeStr[log_type_].c_str());
        printf("lsn: %d\n", lsn_);
        printf("log_tot_len: %d\n", log_tot_len_);
        printf("log_tid: %d\n", log_tid_);
        printf("prev_lsn: %d\n", prev_lsn_);
    }
};

class BeginLogRecord: public LogRecord {
public:
    BeginLogRecord() {
        log_type_ = LogType::BEGIN;
        lsn_ = INVALID_LSN;
        log_tot_len_ = LOG_HEADER_SIZE;
        log_tid_ = INVALID_TXN_ID;
        prev_lsn_ = INVALID_LSN;
    }
    BeginLogRecord(txn_id_t txn_id) : BeginLogRecord() {
        log_tid_ = txn_id;
    }
    // 序列化Begin日志记录到dest中
    void serialize(char* dest) const override {
        LogRecord::serialize(dest);
    }
    // 从src中反序列化出一条Begin日志记录
    void deserialize(const char* src) override {
        LogRecord::deserialize(src);   
    }
    virtual void format_print() override {
        std::cout << "log type in son_function: " << LogTypeStr[log_type_] << "\n";
        LogRecord::format_print();
    }
};

/**
 * TODO: commit操作的日志记录
*/
class CommitLogRecord: public LogRecord {
public:
    CommitLogRecord() {
        log_type_ = LogType::COMMIT;
        log_tot_len_ = LOG_HEADER_SIZE;
    }
    CommitLogRecord(txn_id_t txn_id, lsn_t prev_lsn) : CommitLogRecord() {
        log_tid_ = txn_id;
        prev_lsn_ = prev_lsn;
    }
};

/**
 * TODO: abort操作的日志记录
*/
class AbortLogRecord: public LogRecord {
public:
    AbortLogRecord() {
        log_type_ = LogType::ABORT;
        log_tot_len_ = LOG_HEADER_SIZE;
    }
    AbortLogRecord(txn_id_t txn_id, lsn_t prev_lsn) : AbortLogRecord() {
        log_tid_ = txn_id;
        prev_lsn_ = prev_lsn;
    }
};

class InsertLogRecord: public LogRecord {
public:
    InsertLogRecord() {
        log_type_ = LogType::INSERT;
        lsn_ = INVALID_LSN;
        log_tot_len_ = LOG_HEADER_SIZE;
        log_tid_ = INVALID_TXN_ID;
        prev_lsn_ = INVALID_LSN;
        table_name_ = nullptr;
    }
    // InsertLogRecord(txn_id_t txn_id, RmRecord& insert_value, Rid& rid, std::string table_name) 
    //     : InsertLogRecord() {
    //     log_tid_ = txn_id;
    //     insert_value_ = insert_value;
    //     rid_ = rid;
    //     log_tot_len_ += sizeof(int);
    //     log_tot_len_ += insert_value_.size;
    //     log_tot_len_ += sizeof(Rid);
    //     table_name_size_ = table_name.length();
    //     table_name_ = new char[table_name_size_];
    //     memcpy(table_name_, table_name.c_str(), table_name_size_);
    //     log_tot_len_ += sizeof(size_t) + table_name_size_;
    // }
    InsertLogRecord(txn_id_t txn_id, lsn_t prev_lsn, RmRecord& insert_value, Rid& rid, std::string table_name) 
        : InsertLogRecord() {
        this->log_tid_ = txn_id;
        this->prev_lsn_ = prev_lsn;
        this->insert_value_ = insert_value;
        this->rid_ = rid;
        log_tot_len_ += sizeof(int);
        log_tot_len_ += insert_value_.size;
        log_tot_len_ += sizeof(Rid);
        table_name_size_ = table_name.length();
        table_name_ = new char[table_name_size_];
        memcpy(table_name_, table_name.c_str(), table_name_size_);
        log_tot_len_ += sizeof(size_t) + table_name_size_;
    }
    
    // 析构函数释放动态分配的内存
    ~InsertLogRecord() {
        delete[] table_name_;
    }

    // 把insert日志记录序列化到dest中
    void serialize(char* dest) const override {
        LogRecord::serialize(dest);
        int offset = OFFSET_LOG_DATA;
        memcpy(dest + offset, &insert_value_.size, sizeof(int));
        offset += sizeof(int);
        memcpy(dest + offset, insert_value_.data, insert_value_.size);
        offset += insert_value_.size;
        memcpy(dest + offset, &rid_, sizeof(Rid));
        offset += sizeof(Rid);
        memcpy(dest + offset, &table_name_size_, sizeof(size_t));
        offset += sizeof(size_t);
        memcpy(dest + offset, table_name_, table_name_size_);
    }
    // 从src中反序列化出一条Insert日志记录
    void deserialize(const char* src) override {
        LogRecord::deserialize(src);  
        insert_value_.Deserialize(src + OFFSET_LOG_DATA);
        int offset = OFFSET_LOG_DATA + insert_value_.size + sizeof(int);
        rid_ = *reinterpret_cast<const Rid*>(src + offset);
        offset += sizeof(Rid);
        table_name_size_ = *reinterpret_cast<const size_t*>(src + offset);
        offset += sizeof(size_t);
        table_name_ = new char[table_name_size_];
        memcpy(table_name_, src + offset, table_name_size_);
    }
    void format_print() override {
        printf("insert record\n");
        LogRecord::format_print();
        printf("insert_value: %s\n", insert_value_.data);
        printf("insert rid: %d, %d\n", rid_.page_no, rid_.slot_no);
        printf("table name: %s\n", table_name_);
    }

    RmRecord insert_value_;     // 插入的记录
    Rid rid_;                   // 记录插入的位置
    char* table_name_;          // 插入记录的表名称
    size_t table_name_size_;    // 表名称的大小
};

/**
 * TODO: delete操作的日志记录
*/
class DeleteLogRecord: public LogRecord {
public:
    RmRecord delete_value_;
    Rid rid_;

    DeleteLogRecord(txn_id_t txn_id, lsn_t prev_lsn, RmRecord& delete_value, Rid& rid) {
        log_type_ = LogType::DELETE;
        log_tid_ = txn_id;
        prev_lsn_ = prev_lsn;
        delete_value_ = delete_value;
        rid_ = rid;
        log_tot_len_ = LOG_HEADER_SIZE + sizeof(Rid) + sizeof(int) + delete_value.size;
    }

    void serialize(char* dest) const override {
        LogRecord::serialize(dest);
        char* p = dest + LOG_HEADER_SIZE;
        memcpy(p, &rid_, sizeof(Rid));
        p += sizeof(Rid);
        memcpy(p, &delete_value_.size, sizeof(int));
        p += sizeof(int);
        memcpy(p, delete_value_.data, delete_value_.size);
    }
};

/**
 * TODO: update操作的日志记录
*/
class UpdateLogRecord: public LogRecord {
public:
    RmRecord old_value_;
    RmRecord new_value_;
    Rid rid_;

    UpdateLogRecord(txn_id_t txn_id, lsn_t prev_lsn, RmRecord& old_value, RmRecord& new_value, Rid& rid) {
        log_type_ = LogType::UPDATE;
        log_tid_ = txn_id;
        prev_lsn_ = prev_lsn;
        old_value_ = old_value;
        new_value_ = new_value;
        rid_ = rid;
        log_tot_len_ = LOG_HEADER_SIZE + sizeof(Rid) + (sizeof(int) + old_value.size) * 2;
    }

    void serialize(char* dest) const override {
        LogRecord::serialize(dest);
        char* p = dest + LOG_HEADER_SIZE;
        memcpy(p, &rid_, sizeof(Rid));
        p += sizeof(Rid);
        memcpy(p, &old_value_.size, sizeof(int));
        p += sizeof(int);
        memcpy(p, old_value_.data, old_value_.size);
        p += old_value_.size;
        memcpy(p, &new_value_.size, sizeof(int));
        p += sizeof(int);
        memcpy(p, new_value_.data, new_value_.size);
    }
};

/* 日志缓冲区，只有一个buffer，因此需要阻塞地去把日志写入缓冲区中 */

class LogBuffer {
public:
    char buffer_[LOG_BUFFER_SIZE];
    int offset_{0};

    LogBuffer() {
        clear();
    }
    bool is_full(int append_size) const {
        return offset_ + append_size > LOG_BUFFER_SIZE;
    }
    void append(const char* data, int size) {
        memcpy(buffer_ + offset_, data, size);
        offset_ += size;
    }
    void clear() {
        memset(buffer_, 0, sizeof(buffer_));
        offset_ = 0;
    }
};

/* 日志管理器，负责把日志写入日志缓冲区，以及把日志缓冲区中的内容写入磁盘中 */
class LogManager {
public:
    LogManager(DiskManager* disk_manager);
    ~LogManager();

    lsn_t add_log_to_buffer(LogRecord* log_record);
    
    void WaitForFlush(lsn_t lsn);

    void ForceFlushAll();

    void flush_thread_main();

    lsn_t get_persist_lsn() const { return persist_lsn_; }

private:    
    std::atomic<lsn_t> global_lsn_{0};      // 全局lsn，递增
    std::atomic<lsn_t> persist_lsn_{INVALID_LSN}; // 已持久化的lsn

    DiskManager* disk_manager_;

    // --- 并发控制成员 ---
    std::thread* flush_thread_{nullptr};        // 后台刷盘线程
    std::atomic<bool> stop_flusher_{false};     // 停止标志

    std::mutex latch_;                          // 全局互斥锁
    std::condition_variable cv_;                // 用于唤醒刷盘线程去工作
    std::condition_variable flush_cv_;          // 用于让其他线程等待刷盘完成

    // --- 双缓冲机制 ---
    std::unique_ptr<LogBuffer> current_buffer_; // 当前写入缓冲区
    std::unique_ptr<LogBuffer> flush_buffer_;   // 待刷盘缓冲区
    lsn_t lsn_in_flush_buffer_{INVALID_LSN};    // flush_buffer_中最后一条日志的LSN
};