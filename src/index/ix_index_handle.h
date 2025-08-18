/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

/**
 * @file ix_index_handle.h
 * @brief B+树索引句柄头文件
 * @description: 定义了B+树索引的节点句柄和索引句柄类，实现B+树的基本操作
 */

#pragma once

#include "ix_defs.h"
#include "transaction/transaction.h"

/**
 * @enum Operation
 * @brief 索引操作类型
 */
enum class Operation {
    FIND = 0,   ///< 查找操作
    INSERT,     ///< 插入操作
    DELETE      ///< 删除操作
};

static const bool binary_search = false;  ///< 是否使用二分查找

/**
 * @brief 比较两个键值
 * @param a 第一个键值
 * @param b 第二个键值
 * @param type 列类型
 * @param col_len 列长度
 * @return 比较结果：-1表示a<b，0表示a=b，1表示a>b
 */
inline int ix_compare(const char *a, const char *b, ColType type, int col_len) {
    if (a == nullptr || b == nullptr) {
        if (a == nullptr && b == nullptr) return 0;
        return (a == nullptr) ? -1 : 1;
    }
    switch (type) {
        case TYPE_INT: {
            int ia = *(int *)a;
            int ib = *(int *)b;
            return (ia < ib) ? -1 : ((ia > ib) ? 1 : 0);
        }
        case TYPE_FLOAT: {
            float fa = *(float *)a;
            float fb = *(float *)b;
            return (fa < fb) ? -1 : ((fa > fb) ? 1 : 0);
        }
        case TYPE_STRING: {
            if (memcmp(a, b, col_len) < 0) {
                return -1;
            } else if (memcmp(a, b, col_len) > 0) {
                return 1;
            }
            return 0;
        }

        default:
            throw InternalError("Unexpected data type");
    }
}

/**
 * @brief 比较两个复合键值
 * @param a 第一个键值
 * @param b 第二个键值
 * @param col_types 列类型列表
 * @param col_lens 列长度列表
 * @return 比较结果：-1表示a<b，0表示a=b，1表示a>b
 */
inline int ix_compare(const char *a, const char *b, const std::vector<ColType> &col_types, const std::vector<int> &col_lens) {
    if (a == nullptr || b == nullptr) {
        if (a == nullptr && b == nullptr) return 0;
        return (a == nullptr) ? -1 : 1;
    }
    int offset = 0;
    for (size_t i = 0; i < col_types.size(); ++i) {
        int res = ix_compare(a + offset, b + offset, col_types[i], col_lens[i]);
        if (res != 0)
            return res;
        offset += col_lens[i];
    }
    return 0;
}

/* 管理B+树中的每个节点 */
/**
 * @class IxNodeHandle
 * @brief B+树节点句柄
 * @description: 封装B+树节点的操作，包括键值的插入、删除、查找等
 */
class IxNodeHandle {
    friend class IxIndexHandle;
    friend class IxScan;

   private:
    const IxFileHdr *file_hdr;  ///< 节点所在文件的头部信息
    Page *page;                 ///< 存储节点的页面
    IxPageHdr *page_hdr;        ///< page->data的第一部分，指针指向首地址，长度为sizeof(IxPageHdr)
    char *keys;                 ///< page->data的第二部分，指针指向首地址，长度为file_hdr->keys_size，每个key的长度为file_hdr->col_len
    Rid *rids;                  ///< page->data的第三部分，指针指向首地址

   public:
    /**
     * @brief 默认构造函数
     */
    IxNodeHandle() = default;

    /**
     * @brief 构造函数
     * @param file_hdr_ 文件头信息
     * @param page_ 页面指针
     */
    IxNodeHandle(const IxFileHdr *file_hdr_, Page *page_)
        : file_hdr(file_hdr_), page(page_) {
        page_hdr = reinterpret_cast<IxPageHdr *>(page->get_data());
        keys = page->get_data() + sizeof(IxPageHdr);
        rids = reinterpret_cast<Rid *>(keys + file_hdr->keys_size_);
    }
    // 当前键值对数量
    int get_size() {
        return page_hdr->num_key;
    }
    // 设置键值对数量
    void set_size(int size) {
        page_hdr->num_key = size;
    }
    // 节点最大容量 b+树的阶数+1
    int get_max_size() {
        return file_hdr->btree_order_ + 1;
    }
    // 节点最小容量，在合并/重分布
    int get_min_size() {
        return get_max_size() / 2;
    }
    //
    int key_at(int i) {
        return *(int *)get_key(i);
    }

    // 获取子节点id
    page_id_t value_at(int i) {
        return get_rid(i)->page_no;
    }

    page_id_t get_page_no() {
        return page->get_page_id().page_no;
    }

    PageId get_page_id() {
        return page->get_page_id();
    }

    page_id_t get_next_leaf() {
        return page_hdr->next_leaf;
    }

    page_id_t get_prev_leaf() {
        return page_hdr->prev_leaf;
    }
    // 获取父节点id
    page_id_t get_parent_page_no() {
        return page_hdr->parent;
    }
    // 是否为叶子节点
    bool is_leaf_page() {
        return page_hdr->is_leaf;
    }
    // 是否为根节点
    bool is_root_page() {
        return get_parent_page_no() == INVALID_PAGE_ID;
    }

    void set_next_leaf(page_id_t page_no) {
        page_hdr->next_leaf = page_no;
    }

    void set_prev_leaf(page_id_t page_no) {
        page_hdr->prev_leaf = page_no;
    }

    void set_parent_page_no(page_id_t parent) {
        page_hdr->parent = parent;
    }
    // 获取第i个键的指针
    char *get_key(int key_idx) const {
        return keys + key_idx * file_hdr->col_tot_len_;
    }
    // 获取第i个rid
    Rid *get_rid(int rid_idx) const {
        return &rids[rid_idx];
    }

    void set_key(int key_idx, const char *key) {
        memcpy(keys + key_idx * file_hdr->col_tot_len_, key, file_hdr->col_tot_len_);
    }

    void set_rid(int rid_idx, const Rid &rid) {
        rids[rid_idx] = rid;
    }
    // 二分查找第一个>=key的位置
    int lower_bound(const char *target) const;

    int upper_bound(const char *target) const;
    // 在pos位置插入n个键值对
    void insert_pairs(int pos, const char *key, const Rid *rid, int n);

    page_id_t internal_lookup(const char *key);

    bool leaf_lookup(const char *key, Rid **value);
    // 插入键值对
    int insert(const char *key, const Rid &value);

    // 用于在结点中的指定位置插入单个键值对
    void insert_pair(int pos, const char *key, const Rid &rid) {
        insert_pairs(pos, key, &rid, 1);
    }
    // 删除指定位置键值对
    void erase_pair(int pos);
    // 删除指定键
    int remove(const char *key);

    /**
     * @brief used in internal node to remove the last key in root node, and return the last child
     *
     * @return the last child
     */
    page_id_t remove_and_return_only_child() {
        assert(get_size() == 1);
        page_id_t child_page_no = value_at(0);
        erase_pair(0);
        assert(get_size() == 0);
        return child_page_no;
    }

    /**
     * @brief 由parent调用，寻找child，返回child在parent中的rid_idx∈[0,page_hdr->num_key)
     * @param child
     * @return int
     */
    int find_child(IxNodeHandle *child) {
        int rid_idx;
        for (rid_idx = 0; rid_idx < page_hdr->num_key; rid_idx++) {
            if (get_rid(rid_idx)->page_no == child->get_page_no()) {
                break;
            }
        }
        assert(rid_idx < page_hdr->num_key);
        return rid_idx;
    }
};

/**
 * @class IxIndexHandle
 * @brief B+树索引句柄
 * @description: 管理B+树索引的核心类，提供插入、删除、查找等操作
 */
class IxIndexHandle {
    friend class IxScan;
    friend class IxManager;

   private:
    DiskManager *disk_manager_;             ///< 磁盘管理器
    BufferPoolManager *buffer_pool_manager_; ///< 缓冲池管理器
    int fd_;                                ///< 存储B+树的文件描述符

    std::mutex root_latch_;  ///< 根节点操作锁
    IxFileHdr *file_hdr_;    ///< 文件头，存储root_page等信息

   public:
    /**
     * @brief 构造函数
     * @param disk_manager 磁盘管理器
     * @param buffer_pool_manager 缓冲池管理器
     * @param fd 文件描述符
     */
    IxIndexHandle(DiskManager *disk_manager, BufferPoolManager *buffer_pool_manager, int fd);

    /**
     * @brief 析构函数
     */
    ~IxIndexHandle() {
        delete file_hdr_;  // 释放动态分配的IxFileHdr对象
    }

    // 查找操作
    /**
     * @brief 根据键值查找对应的记录ID
     * @param key 查找的键值
     * @param result 存储查找结果的向量
     * @param transaction 事务指针
     * @return 是否找到
     */
    bool get_value(const char *key, std::vector<Rid> *result, Transaction *transaction);

    /**
     * @brief 查找叶子页面
     * @param key 查找的键值
     * @param operation 操作类型
     * @param transaction 事务指针
     * @param find_first 是否查找第一个
     * @return 叶子页面句柄和是否找到的标志
     */
    std::pair<IxNodeHandle *, bool> find_leaf_page(const char *key, Operation operation, Transaction *transaction,
                                                   bool find_first = false);

    // 插入操作
    /**
     * @brief 插入键值对
     * @param key 插入的键值
     * @param value 插入的记录ID
     * @param transaction 事务指针
     * @return 插入的页面ID
     */
    page_id_t insert_entry(const char *key, const Rid &value, Transaction *transaction);

    IxNodeHandle *split(IxNodeHandle *node);

    void insert_into_parent(IxNodeHandle *old_node, const char *key, IxNodeHandle *new_node, Transaction *transaction);

    // for delete
    bool delete_entry(const char *key, Transaction *transaction);

    bool coalesce_or_redistribute(IxNodeHandle *node, Transaction *transaction = nullptr,
                                  bool *root_is_latched = nullptr);
    bool adjust_root(IxNodeHandle *old_root_node);

    void redistribute(IxNodeHandle *neighbor_node, IxNodeHandle *node, IxNodeHandle *parent, int index);

    bool coalesce(IxNodeHandle **neighbor_node, IxNodeHandle **node, IxNodeHandle **parent, int index,
                  Transaction *transaction, bool *root_is_latched);

    Iid lower_bound(const char *key);

    Iid upper_bound(const char *key);

    Iid leaf_end() const;

    Iid leaf_begin() const;

   private:
    // 辅助函数
    void update_root_page_no(page_id_t root) {
        file_hdr_->root_page_ = root;
    }

    bool is_empty() const {
        return file_hdr_->root_page_ == IX_NO_PAGE;
    }

    // for get/create node
    IxNodeHandle *fetch_node(int page_no) const;

    IxNodeHandle *create_node();

    // for maintain data structure
    void maintain_parent(IxNodeHandle *node);

    void erase_leaf(IxNodeHandle *leaf);

    void release_node_handle(IxNodeHandle &node);

    void maintain_child(IxNodeHandle *node, int child_idx);

    // for index test
    Rid get_rid(const Iid &iid) const;
    int count_leaf_pages() const;
};