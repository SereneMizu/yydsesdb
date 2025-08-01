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
#include <mutex>
#include <vector>
#include <iostream>
#include <thread> // 【新增】
#include <condition_variable> // 【新增】
#include "log_defs.h"
#include "common/config.h"
#include "record/rm_defs.h"

/* 日志记录对应操作的类型 */
enum LogType: int {
    UPDATE = 0,
    INSERT,
    DELETE,
    BEGIN,
    COMMIT,
    ABORT,
    CHECKPOINT,
    BEGIN_CHECKPOINT,
    END_CHECKPOINT,
    // 【新增】补偿日志类型
    COMPENSATION
};
static std::string LogTypeStr[] = {
    "UPDATE",
    "INSERT",
    "DELETE",
    "BEGIN",
    "COMMIT",
    "ABORT",
    "CHECKPOINT",
    "BEGIN_CHECKPOINT",
    "END_CHECKPOINT",
    // 【新增】
    "COMPENSATION"
};

class LogRecord {
public:
    LogType log_type_;         /* 日志对应操作的类型 */
    lsn_t lsn_;                /* 当前日志的lsn */
    uint32_t log_tot_len_;     /* 整个日志记录的长度 */
    txn_id_t log_tid_;         /* 创建当前日志的事务ID */
    lsn_t prev_lsn_;           /* 事务创建的前一条日志记录的lsn，用于undo */

    // ======================修改======================
    // 添加虚析构函数，以保证派生类对象能被正确析构
    virtual ~LogRecord() = default;
    // ===============================================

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
        printf("log_tid: %ld\n", log_tid_);
        printf("prev_lsn: %d\n", prev_lsn_);
    }
};
// ====================== 【新增】补偿日志记录 (CLR) ======================
class CompensationLogRecord : public LogRecord {
public:
    // 该字段指向被补偿日志的 prev_lsn，用于在 Undo 时继续向前追溯
    lsn_t undo_next_lsn_; 

    CompensationLogRecord() {
        log_type_ = LogType::COMPENSATION;
        log_tot_len_ = LOG_HEADER_SIZE + sizeof(lsn_t);
        undo_next_lsn_ = INVALID_LSN;
    }

    CompensationLogRecord(txn_id_t txn_id, lsn_t prev_lsn, lsn_t undo_next_lsn) {
        log_type_ = LogType::COMPENSATION;
        log_tid_ = txn_id;
        // CLR 自身的 prev_lsn 指向本事务的上一条日志（可能是另一条CLR，或原始日志）
        // 这维持了事务的日志链
        prev_lsn_ = prev_lsn;
        // undo_next_lsn 指向被它补偿的那条日志的 prev_lsn
        // 这维持了“需要被回滚的操作”的链条
        undo_next_lsn_ = undo_next_lsn;
        log_tot_len_ = LOG_HEADER_SIZE + sizeof(lsn_t);
    }
    
    ~CompensationLogRecord() override = default;

    void serialize(char* dest) const override {
        LogRecord::serialize(dest);
        memcpy(dest + OFFSET_LOG_DATA, &undo_next_lsn_, sizeof(lsn_t));
    }

    void deserialize(const char* src) override {
        LogRecord::deserialize(src);
        undo_next_lsn_ = *reinterpret_cast<const lsn_t*>(src + OFFSET_LOG_DATA);
    }
};
// ====================================================================

// --- 【新增】 ---
// 定义检查点开始的日志记录
class BeginCheckpointLogRecord : public LogRecord {
public:
    BeginCheckpointLogRecord() {
        log_type_ = LogType::BEGIN_CHECKPOINT;
        log_tot_len_ = LOG_HEADER_SIZE; // 只包含头部信息
        // lsn_, log_tid_, prev_lsn_ 会由LogManager设置
    }
    explicit BeginCheckpointLogRecord(txn_id_t txn_id) {
        log_type_ = LogType::BEGIN_CHECKPOINT;
        log_tot_len_ = LOG_HEADER_SIZE;
        log_tid_ = txn_id; // 设置正确的事务ID
    }
};

// 定义检查点结束的日志记录
class EndCheckpointLogRecord : public LogRecord {
public:
    EndCheckpointLogRecord() {
        log_type_ = LogType::END_CHECKPOINT;
        log_tot_len_ = LOG_HEADER_SIZE; // 只包含头部信息
    }
    explicit EndCheckpointLogRecord(txn_id_t txn_id) {
        log_type_ = LogType::END_CHECKPOINT;
        log_tot_len_ = LOG_HEADER_SIZE;
        log_tid_ = txn_id; // 设置正确的事务ID
    }
};
// --- 【新增结束】---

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
// ======================修改======================
public:
    CommitLogRecord() {
        log_type_ = LogType::COMMIT;
        lsn_ = INVALID_LSN;
        log_tot_len_ = LOG_HEADER_SIZE;
        log_tid_ = INVALID_TXN_ID;
        prev_lsn_ = INVALID_LSN;
    }
    CommitLogRecord(txn_id_t txn_id) : CommitLogRecord() {
        log_tid_ = txn_id;
    }
    void serialize(char* dest) const override {
        LogRecord::serialize(dest);
    }
    void deserialize(const char* src) override {
        LogRecord::deserialize(src);
    }
// ===============================================
};

/**
 * TODO: abort操作的日志记录
*/
class AbortLogRecord: public LogRecord {
// ======================修改======================
public:
    AbortLogRecord() {
        log_type_ = LogType::ABORT;
        lsn_ = INVALID_LSN;
        log_tot_len_ = LOG_HEADER_SIZE;
        log_tid_ = INVALID_TXN_ID;
        prev_lsn_ = INVALID_LSN;
    }
    AbortLogRecord(txn_id_t txn_id) : AbortLogRecord() {
        log_tid_ = txn_id;
    }
    void serialize(char* dest) const override {
        LogRecord::serialize(dest);
    }
    void deserialize(const char* src) override {
        LogRecord::deserialize(src);
    }
// ===============================================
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
        // ======================修改======================
        insert_value_.data = nullptr; // 【新增】初始化指针为空
        // ===============================================
    }
    InsertLogRecord(txn_id_t txn_id, RmRecord& insert_value, Rid& rid, std::string table_name) 
        : InsertLogRecord() {
        log_tid_ = txn_id;
        // insert_value_ = insert_value;
        // rid_ = rid;
        // log_tot_len_ += sizeof(int);
        // log_tot_len_ += insert_value_.size;
        // log_tot_len_ += sizeof(Rid);
        
        // ====================== 【核心修正：执行深拷贝】 ======================
        // 1. 拷贝大小和 Rid
        this->rid_ = rid;
        this->insert_value_.size = insert_value.size;
        // 2. 为数据分配新内存
        this->insert_value_.data = new char[insert_value.size];
        // 3. 拷贝数据内容
        memcpy(this->insert_value_.data, insert_value.data, insert_value.size);
        // =================================================================

        table_name_size_ = table_name.length();
        table_name_ = new char[table_name_size_];
        memcpy(table_name_, table_name.c_str(), table_name_size_);
        
        // 重新计算总长度，避免+=的错误累积
        log_tot_len_ += sizeof(size_t) + table_name_size_;
    }

    // ======================修改======================
    // 【修改】析构函数，释放所有动态分配的内存
    ~InsertLogRecord() override { 
        delete[] table_name_;
        delete[] insert_value_.data;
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
        int offset = OFFSET_LOG_DATA;
        // 原始代码中调用了insert_value_.Deserialize，暗示RmRecord对象自己管理序列化
        // 这里为了与serialize对应，我们手动反序列化
        insert_value_.size = *reinterpret_cast<const int*>(src + offset);
        offset += sizeof(int);
        // 注意：这里data直接指向了日志缓冲区，这是一个简化实现。
        // 稳健的实现会分配新内存并拷贝数据。
        // ======================修改======================
        // 1. 分配新内存
        insert_value_.data = new char[insert_value_.size];
        // 2. 从日志缓冲区拷贝数据到新内存
        memcpy(insert_value_.data, src + offset, insert_value_.size);
        offset += insert_value_.size;
        // --- 修改结束 ---
        // ===============================================
        // insert_value_.data = const_cast<char*>(src + offset);
        // offset += insert_value_.size;

        rid_ = *reinterpret_cast<const Rid*>(src + offset);
        offset += sizeof(Rid);
        
        table_name_size_ = *reinterpret_cast<const size_t*>(src + offset);
        offset += sizeof(size_t);
        table_name_ = new char[table_name_size_];
        memcpy(table_name_, src + offset, table_name_size_);
    }
    // ===============================================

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
// ======================修改======================
public:
    DeleteLogRecord() {
        log_type_ = LogType::DELETE;
        lsn_ = INVALID_LSN;
        log_tot_len_ = LOG_HEADER_SIZE;
        log_tid_ = INVALID_TXN_ID;
        prev_lsn_ = INVALID_LSN;
        table_name_ = nullptr;
        // ======================修改======================
        delete_value_.data = nullptr; // 【新增】初始化指针为空
        // ===============================================
    }
    DeleteLogRecord(txn_id_t txn_id, RmRecord& delete_value, Rid& rid, std::string table_name)
        : DeleteLogRecord() {
        log_tid_ = txn_id;
        //  delete_value_ = delete_value;
        // rid_ = rid;

        // ====================== 【核心修正：执行深拷贝】 ======================
        this->rid_ = rid;
        this->delete_value_.size = delete_value.size;
        this->delete_value_.data = new char[delete_value.size];
        memcpy(this->delete_value_.data, delete_value.data, delete_value.size);
        // =================================================================
        
        table_name_size_ = table_name.length();
        table_name_ = new char[table_name_size_];
        memcpy(table_name_, table_name.c_str(), table_name_size_);
        log_tot_len_ = LOG_HEADER_SIZE + sizeof(int) + delete_value_.size + sizeof(Rid) + sizeof(size_t) + table_name_size_;
    }

    // 【修改】析构函数，释放所有动态分配的内存
    ~DeleteLogRecord() override { 
        delete[] table_name_;
        delete[] delete_value_.data;
    }
    
    void serialize(char* dest) const override {
        LogRecord::serialize(dest);
        int offset = OFFSET_LOG_DATA;
        memcpy(dest + offset, &delete_value_.size, sizeof(int));
        offset += sizeof(int);
        memcpy(dest + offset, delete_value_.data, delete_value_.size);
        offset += delete_value_.size;
        memcpy(dest + offset, &rid_, sizeof(Rid));
        offset += sizeof(Rid);
        memcpy(dest + offset, &table_name_size_, sizeof(size_t));
        offset += sizeof(size_t);
        memcpy(dest + offset, table_name_, table_name_size_);
    }

    void deserialize(const char* src) override {
        LogRecord::deserialize(src);
        int offset = OFFSET_LOG_DATA;
        delete_value_.size = *reinterpret_cast<const int*>(src + offset);
        offset += sizeof(int);

        // ======================修改======================
        // 1. 为数据分配新内存
        delete_value_.data = new char[delete_value_.size];
        // 2. 从日志缓冲区拷贝数据到新内存
        memcpy(delete_value_.data, src + offset, delete_value_.size);
        offset += delete_value_.size;
        // ===============================================

        // delete_value_.data = const_cast<char*>(src + offset);
        // offset += delete_value_.size;

        rid_ = *reinterpret_cast<const Rid*>(src + offset);
        offset += sizeof(Rid);

        table_name_size_ = *reinterpret_cast<const size_t*>(src + offset);
        offset += sizeof(size_t);
        table_name_ = new char[table_name_size_];
        memcpy(table_name_, src + offset, table_name_size_);
    }

    RmRecord delete_value_;
    Rid rid_;
    char* table_name_;
    size_t table_name_size_;
// ===============================================
};

/**
 * TODO: update操作的日志记录
*/
class UpdateLogRecord: public LogRecord {
// ======================修改======================
public:
    UpdateLogRecord() {
        log_type_ = LogType::UPDATE;
        lsn_ = INVALID_LSN;
        log_tot_len_ = LOG_HEADER_SIZE;
        log_tid_ = INVALID_TXN_ID;
        prev_lsn_ = INVALID_LSN;
        table_name_ = nullptr;
        // ======================修改======================
        old_value_.data = nullptr; // 【新增】初始化指针为空
        new_value_.data = nullptr; // 【新增】初始化指针为空
        // ===============================================
    }

    UpdateLogRecord(txn_id_t txn_id, RmRecord& old_value, RmRecord& new_value, Rid& rid, std::string table_name)
        : UpdateLogRecord() {
        log_tid_ = txn_id;
        // old_value_ = old_value;
        // new_value_ = new_value;
        // rid_ = rid;
        // 【核心修正】在这里加上对 rid_ 的赋值
        this->rid_ = rid;
        
        // ====================== 【核心修正：执行深拷贝】 ======================
        this->old_value_.size = old_value.size;
        this->old_value_.data = new char[old_value.size];
        memcpy(this->old_value_.data, old_value.data, old_value.size);
        
        this->new_value_.size = new_value.size;
        this->new_value_.data = new char[new_value.size];
        memcpy(this->new_value_.data, new_value.data, new_value.size);
        // =================================================================

        table_name_size_ = table_name.length();
        table_name_ = new char[table_name_size_];
        memcpy(table_name_, table_name.c_str(), table_name_size_);

        log_tot_len_ = LOG_HEADER_SIZE + sizeof(Rid) + sizeof(size_t) + table_name_size_ +
                       sizeof(int) + old_value_.size +
                       sizeof(int) + new_value_.size;
    }

    // ======================修改======================
    // 【修改】析构函数，释放所有动态分配的内存
    ~UpdateLogRecord() override {
        delete[] table_name_;
        delete[] old_value_.data;
        delete[] new_value_.data;
    }
    // ===============================================

    // ~UpdateLogRecord() { delete[] table_name_; }

    void serialize(char* dest) const override {
        LogRecord::serialize(dest);
        int offset = OFFSET_LOG_DATA;
        memcpy(dest + offset, &rid_, sizeof(Rid));
        offset += sizeof(Rid);
        memcpy(dest + offset, &table_name_size_, sizeof(size_t));
        offset += sizeof(size_t);
        memcpy(dest + offset, table_name_, table_name_size_);
        offset += table_name_size_;
        
        memcpy(dest + offset, &old_value_.size, sizeof(int));
        offset += sizeof(int);
        memcpy(dest + offset, old_value_.data, old_value_.size);
        offset += old_value_.size;

        memcpy(dest + offset, &new_value_.size, sizeof(int));
        offset += sizeof(int);
        memcpy(dest + offset, new_value_.data, new_value_.size);
    }
    
    void deserialize(const char* src) override {
        LogRecord::deserialize(src);
        int offset = OFFSET_LOG_DATA;
        rid_ = *reinterpret_cast<const Rid*>(src + offset);
        offset += sizeof(Rid);
        table_name_size_ = *reinterpret_cast<const size_t*>(src + offset);
        offset += sizeof(size_t);
        table_name_ = new char[table_name_size_];
        memcpy(table_name_, src + offset, table_name_size_);
        offset += table_name_size_;

        old_value_.size = *reinterpret_cast<const int*>(src + offset);
        offset += sizeof(int);
        
        // ======================修改======================
        old_value_.data = new char[old_value_.size];
        memcpy(old_value_.data, src + offset, old_value_.size);
        offset += old_value_.size;
        
        new_value_.size = *reinterpret_cast<const int*>(src + offset);
        offset += sizeof(int);
        // 2. 为新值分配新内存并拷贝
        new_value_.data = new char[new_value_.size];
        memcpy(new_value_.data, src + offset, new_value_.size);
        // ===============================================
        // old_value_.data = const_cast<char*>(src + offset);
        // offset += old_value_.size;
        
        // new_value_.size = *reinterpret_cast<const int*>(src + offset);
        // offset += sizeof(int);
        // new_value_.data = const_cast<char*>(src + offset);
    }
    
    RmRecord old_value_;
    RmRecord new_value_;
    Rid rid_;
    char* table_name_;
    size_t table_name_size_;
// ===============================================
};

/* 日志缓冲区，只有一个buffer，因此需要阻塞地去把日志写入缓冲区中 */

class LogBuffer {
public:
    LogBuffer() { 
        offset_ = 0; 
        memset(buffer_, 0, sizeof(buffer_));
    }

    bool is_full(int append_size) {
        if(offset_ + append_size > LOG_BUFFER_SIZE)
            return true;
        return false;
    }

    char buffer_[LOG_BUFFER_SIZE+1];
    int offset_;    // 写入log的offset
};

/* 日志管理器，负责把日志写入日志缓冲区，以及把日志缓冲区中的内容写入磁盘中 */
class LogManager {
public:
    // LogManager(DiskManager* disk_manager) { disk_manager_ = disk_manager; }    
    // 【修改】构造函数声明
    LogManager(DiskManager* disk_manager);
    // 【新增】析构函数
    ~LogManager();

    lsn_t add_log_to_buffer(LogRecord* log_record);

    // 【修改】这个函数现在由日志线程在内部调用，可以设为 private
    // void flush_log_to_disk();

    // 【新增】供事务调用的、等待日志刷盘的函数
    void wait_for_flush(lsn_t lsn);

    // LogBuffer* get_log_buffer() { return &log_buffer_; }

    // ======================修改======================
    // --- 新增方法 ---
    void SetNextLSN(lsn_t next_lsn) { global_lsn_.store(next_lsn); }

    lsn_t get_persist_lsn() { return persist_lsn_; }

     // 获取LSN到文件偏移量的映射
    const std::unordered_map<lsn_t, int>& GetLsnToOffsetMap() const { return lsn_to_offset_; }
    // 在写入日志时填充映射
    void AddLsnToOffset(lsn_t lsn, int offset) { lsn_to_offset_[lsn] = offset; }
    // ===============================================

    // 【新增】添加这个 getter 函数
    lsn_t get_global_lsn() const { return global_lsn_.load(); }
private:
    // 【新增】日志线程的主循环函数
    void run_logger_thread();

private:    
    std::atomic<lsn_t> global_lsn_{0};  // 全局lsn，递增，用于为每条记录分发lsn
    std::mutex latch_;                  // 用于对log_buffer_的互斥访问
    // LogBuffer log_buffer_;              // 日志缓冲区
    lsn_t persist_lsn_{INVALID_LSN};      // 记录已经持久化到磁盘中的最后一条日志的日志号
    // std::atomic<lsn_t> persist_lsn_{INVALID_LSN};   // 记录已经持久化到磁盘中的最后一条日志的日志号
    DiskManager* disk_manager_;

    // ======================修改======================
    // 用于UNDO/abort，可以根据LSN快速定位到日志在文件中的起始位置
    std::unordered_map<lsn_t, int> lsn_to_offset_; 
    // 用于追踪日志文件的当前总大小，以便计算新日志的绝对偏移量
    int log_file_offset_{0}; 

    // 两个日志缓冲区，用于双缓冲技术，减少锁争用
    std::unique_ptr<LogBuffer> log_buffer_a_;
    std::unique_ptr<LogBuffer> log_buffer_b_;
    LogBuffer* current_writing_buffer_; // 指向当前工作线程正在写入的缓冲区
    LogBuffer* pending_flush_buffer_;   // 指向等待被日志线程刷盘的缓冲区

    // 日志线程
    std::thread logger_thread_;
    std::atomic<bool> stop_logger_{false}; // 用于通知日志线程停止

    // 用于日志线程和工作线程之间同步的条件变量
    std::condition_variable cv_;
    // ===============================================
}; 
