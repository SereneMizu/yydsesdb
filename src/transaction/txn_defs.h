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

#include <algorithm>
#include <atomic>
#include <vector>

#include "common/config.h"
#include "defs.h"
#include "record/rm_defs.h"

/* 标识事务状态 */
enum class TransactionState { DEFAULT,
                              GROWING,
                              SHRINKING,
                              COMMITTED,
                              ABORTED };

/* 系统的隔离级别，当前赛题中为可串行化隔离级别 */
enum class IsolationLevel { READ_UNCOMMITTED,
                            REPEATABLE_READ,
                            READ_COMMITTED,
                            SERIALIZABLE,
                            SNAPSHOT_ISOLATION };

/* 事务写操作类型，包括插入、删除、更新三种操作 */
enum class WType { INSERT_TUPLE = 0,
                   DELETE_TUPLE,
                   UPDATE_TUPLE };

/**
 * @brief 事务的写操作记录，用于事务的回滚
 * INSERT
 * --------------------------------
 * | wtype | tab_name | tuple_rid |
 * --------------------------------
 * DELETE / UPDATE
 * ----------------------------------------------
 * | wtype | tab_name | tuple_rid | tuple_value |
 * ----------------------------------------------
 */
class WriteRecord {
   public:
    WriteRecord() = default;

    // constructor for insert operation
    WriteRecord(WType wtype, const std::string &tab_name, const Rid &rid)
        : wtype_(wtype), tab_name_(tab_name), rid_(rid) {
    }

    // constructor for delete & update operation
    WriteRecord(WType wtype, const std::string &tab_name, const Rid &rid, const RmRecord &record)
        : wtype_(wtype), tab_name_(tab_name), rid_(rid), record_(record) {
    }

    ~WriteRecord() = default;

    inline RmRecord &GetRecord() {
        return record_;
    }

    inline Rid &GetRid() {
        return rid_;
    }

    inline WType &GetWriteType() {
        return wtype_;
    }

    inline std::string &GetTableName() {
        return tab_name_;
    }

   private:
    WType wtype_;
    std::string tab_name_;
    Rid rid_;
    RmRecord record_;
};

class IndexWriteRecord {
   public:
    IndexWriteRecord() = default;

    // constructor for insert operation
    IndexWriteRecord(WType wtype, const std::string &tab_name, const Rid &rid, char *key, int key_size)
        : wtype_(wtype), tab_name_(tab_name), rid_(rid) {
        key_ = new char[key_size];
        memcpy(key_, key, key_size);
        key_size_ = key_size;
    }

    // constructor for delete & update operation
    IndexWriteRecord(WType wtype, const std::string &tab_name, const Rid &rid, const RmRecord &record, char *key, int key_size)
        : wtype_(wtype), tab_name_(tab_name), rid_(rid), record_(record) {
        key_ = new char[key_size];
        memcpy(key_, key, key_size);
        key_size_ = key_size;
    }

    ~IndexWriteRecord() {
        delete[] key_;
    };

    inline RmRecord &GetRecord() {
        return record_;
    }
    inline char *GetKey() {
        return key_;
    }

    inline Rid &GetRid() {
        return rid_;
    }

    inline WType &GetWriteType() {
        return wtype_;
    }

    inline std::string &GetTableName() {
        return tab_name_;
    }

    inline int GetKeySize() const {
        return key_size_;
    }

   private:
    WType wtype_;
    char *key_;
    std::string tab_name_;
    Rid rid_;
    RmRecord record_;
    int key_size_;
};

/* 多粒度锁，加锁对象的类型，包括记录和表 */
enum class LockDataType { TABLE = 0,
                          RECORD = 1 };

/**
 * @description: 加锁对象的唯一标识
 */
class LockDataId {
   public:
    /* 表级锁 */
    LockDataId(int fd, LockDataType type) {
        assert(type == LockDataType::TABLE);
        fd_ = fd;
        type_ = type;
        rid_.page_no = -1;
        rid_.slot_no = -1;
    }

    /* 行级锁 */
    LockDataId(int fd, const Rid &rid, LockDataType type) {
        assert(type == LockDataType::RECORD);
        fd_ = fd;
        rid_ = rid;
        type_ = type;
    }

    inline int64_t Get() const {
        if (type_ == LockDataType::TABLE) {
            // fd_
            return static_cast<int64_t>(fd_);
        } else {
            // fd_, rid_.page_no, rid.slot_no
            return ((static_cast<int64_t>(type_)) << 63) | ((static_cast<int64_t>(fd_)) << 31) |
                   ((static_cast<int64_t>(rid_.page_no)) << 16) | rid_.slot_no;
        }
    }

    bool operator==(const LockDataId &other) const {
        if (type_ != other.type_) return false;
        if (fd_ != other.fd_) return false;
        return rid_ == other.rid_;
    }
    int fd_;
    Rid rid_;
    LockDataType type_;
};

template <>
struct std::hash<LockDataId> {
    size_t operator()(const LockDataId &obj) const {
        return std::hash<int64_t>()(obj.Get());
    }
};

/* 事务回滚原因 */
enum class AbortReason { LOCK_ON_SHIRINKING = 0,
                         UPGRADE_CONFLICT,
                         DEADLOCK_PREVENTION };

/* 事务回滚异常，在rmdb.cpp中进行处理 */
class TransactionAbortException : public std::exception {
    txn_id_t txn_id_;
    AbortReason abort_reason_;

   public:
    explicit TransactionAbortException(txn_id_t txn_id, AbortReason abort_reason)
        : txn_id_(txn_id), abort_reason_(abort_reason) {
    }

    txn_id_t get_transaction_id() {
        return txn_id_;
    }
    AbortReason GetAbortReason() {
        return abort_reason_;
    }
    std::string GetInfo() {
        switch (abort_reason_) {
            case AbortReason::LOCK_ON_SHIRINKING: {
                return "Transaction " + std::to_string(txn_id_) +
                       " aborted because it cannot request locks on SHRINKING phase\n";
            } break;

            case AbortReason::UPGRADE_CONFLICT: {
                return "Transaction " + std::to_string(txn_id_) +
                       " aborted because another transaction is waiting for upgrading\n";
            } break;

            case AbortReason::DEADLOCK_PREVENTION: {
                return "Transaction " + std::to_string(txn_id_) + " aborted for deadlock prevention\n";
            } break;

            default: {
                return "Transaction aborted\n";
            } break;
        }
    }
};

/**
 * @brief ReadView类，用于MVCC中判断版本可见性
 * ReadView记录了事务开始时的活跃事务信息，用于判断某个版本是否对当前事务可见
 */
class ReadView {
public:
    /**
     * @brief 构造函数
     * @param txn_id 当前事务ID
     * @param active_txns 活跃事务ID列表（已排序）
     * @param min_active_txn_id 最小活跃事务ID
     * @param max_active_txn_id 最大活跃事务ID
     */
    ReadView(txn_id_t txn_id, const std::vector<txn_id_t>& active_txns, 
             txn_id_t min_active_txn_id, txn_id_t max_active_txn_id)
        : txn_id_(txn_id), active_txns_(active_txns), 
          min_active_txn_id_(min_active_txn_id), max_active_txn_id_(max_active_txn_id) {
    }

    /**
     * @brief 判断指定事务ID的版本是否对当前事务可见
     * @param version_txn_id 版本对应的事务ID
     * @return true表示可见，false表示不可见
     */
    bool IsVisible(txn_id_t version_txn_id) const {
        // 如果是当前事务创建的版本，直接可见
        if (version_txn_id == txn_id_) {
            return true;
        }
        
        // 如果版本事务ID小于最小活跃事务ID，说明该事务在当前事务开始前已提交，可见
        if (version_txn_id < min_active_txn_id_) {
            return true;
        }
        
        // 如果版本事务ID大于等于最大活跃事务ID，说明该事务在当前事务开始后才开始，不可见
        if (version_txn_id >= max_active_txn_id_) {
            return false;
        }
        
        // 如果版本事务ID在活跃事务列表中，说明该事务在当前事务开始时还未提交，不可见
        if (std::binary_search(active_txns_.begin(), active_txns_.end(), version_txn_id)) {
            return false;
        }
        
        // 其他情况下，该事务在当前事务开始前已提交，可见
        return true;
    }
    
    // Getter方法
    txn_id_t GetTxnId() const { return txn_id_; }
    const std::vector<txn_id_t>& GetActiveTxns() const { return active_txns_; }
    txn_id_t GetMinActiveTxnId() const { return min_active_txn_id_; }
    txn_id_t GetMaxActiveTxnId() const { return max_active_txn_id_; }
    
private:
    txn_id_t txn_id_;                    // 当前事务ID
    std::vector<txn_id_t> active_txns_;  // 活跃事务ID列表（已排序）
    txn_id_t min_active_txn_id_;         // 最小活跃事务ID
    txn_id_t max_active_txn_id_;         // 最大活跃事务ID
};