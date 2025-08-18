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
 * @file ix_defs.h
 * @brief 索引模块定义头文件
 * @description: 定义了索引模块的常量、数据结构和类
 */

#pragma once

#include <vector>

#include "defs.h"
#include "storage/buffer_pool_manager.h"

// 索引相关常量定义
constexpr int IX_NO_PAGE = -1;           ///< 无效页面号
constexpr int IX_FILE_HDR_PAGE = 0;      ///< 文件头页面号
constexpr int IX_LEAF_HEADER_PAGE = 1;   ///< 叶子头页面号
constexpr int IX_INIT_ROOT_PAGE = 2;     ///< 初始根页面号
constexpr int IX_INIT_NUM_PAGES = 3;     ///< 初始页面数量
constexpr int IX_MAX_COL_LEN = 512;      ///< 最大列长度

/**
 * @class IxFileHdr
 * @brief 索引文件头
 * @description: 存储索引文件的元数据信息，包括B+树结构信息和字段信息
 */
class IxFileHdr {
public: 
    page_id_t first_free_page_no_;      ///< 文件中第一个空闲的磁盘页面的页面号
    int num_pages_;                     ///< 磁盘文件中页面的数量
    page_id_t root_page_;               ///< B+树根节点对应的页面号
    int col_num_;                       ///< 索引包含的字段数量
    std::vector<ColType> col_types_;    ///< 字段的类型
    std::vector<int> col_lens_;         ///< 字段的长度
    int col_tot_len_;                   ///< 索引包含的字段的总长度
    int btree_order_;                   ///< 每个结点最多可插入的键值对数量
    int keys_size_;                     ///< keys_size = (btree_order + 1) * col_tot_len
    page_id_t first_leaf_;              ///< 首叶节点对应的页号
    page_id_t last_leaf_;               ///< 尾叶节点对应的页号
    int tot_len_;                       ///< 记录结构体的整体长度

    /**
     * @brief 默认构造函数
     */
    IxFileHdr() {
        tot_len_ = col_num_ = 0;
    }

    /**
     * @brief 参数化构造函数
     * @param first_free_page_no 第一个空闲页面号
     * @param num_pages 页面数量
     * @param root_page 根页面号
     * @param col_num 列数量
     * @param col_tot_len 列总长度
     * @param btree_order B+树阶数
     * @param keys_size 键大小
     * @param first_leaf 第一个叶子页面号
     * @param last_leaf 最后一个叶子页面号
     */
    IxFileHdr(page_id_t first_free_page_no, int num_pages, page_id_t root_page, int col_num,
                int col_tot_len, int btree_order, int keys_size, page_id_t first_leaf, page_id_t last_leaf)
                : first_free_page_no_(first_free_page_no), num_pages_(num_pages), root_page_(root_page), col_num_(col_num),
                col_tot_len_(col_tot_len), btree_order_(btree_order), keys_size_(keys_size), first_leaf_(first_leaf), last_leaf_(last_leaf) {
                    tot_len_ = 0;
                } 

    void update_tot_len() {
        tot_len_ = 0;
        tot_len_ += sizeof(page_id_t) * 4 + sizeof(int) * 6;
        tot_len_ += sizeof(ColType) * col_num_ + sizeof(int) * col_num_;
    }

    void serialize(char* dest) {
        int offset = 0;
        memcpy(dest + offset, &tot_len_, sizeof(int));
        offset += sizeof(int);
        memcpy(dest + offset, &first_free_page_no_, sizeof(page_id_t));
        offset += sizeof(page_id_t);
        memcpy(dest + offset, &num_pages_, sizeof(int));
        offset += sizeof(int);
        memcpy(dest + offset, &root_page_, sizeof(page_id_t));
        offset += sizeof(page_id_t);
        memcpy(dest + offset, &col_num_, sizeof(int));
        offset += sizeof(int);
        for(int i = 0; i < col_num_; ++i) {
            memcpy(dest + offset, &col_types_[i], sizeof(ColType));
            offset += sizeof(ColType);
        }
        for(int i = 0; i < col_num_; ++i) {
            memcpy(dest + offset, &col_lens_[i], sizeof(int));
            offset += sizeof(int);
        }
        memcpy(dest + offset, &col_tot_len_, sizeof(int));
        offset += sizeof(int);
        memcpy(dest + offset, &btree_order_, sizeof(int));
        offset += sizeof(int);
        memcpy(dest + offset, &keys_size_, sizeof(int));
        offset += sizeof(int);
        memcpy(dest + offset, &first_leaf_, sizeof(page_id_t));
        offset += sizeof(page_id_t);
        memcpy(dest + offset, &last_leaf_, sizeof(page_id_t));
        offset += sizeof(page_id_t);
        assert(offset == tot_len_);
    }

    void deserialize(char* src) {
        int offset = 0;
        tot_len_ = *reinterpret_cast<const int*>(src + offset);
        offset += sizeof(int);
        first_free_page_no_ = *reinterpret_cast<const page_id_t*>(src + offset);
        offset += sizeof(int);
        num_pages_ = *reinterpret_cast<const int*>(src + offset);
        offset += sizeof(int);
        root_page_ = *reinterpret_cast<const page_id_t*>(src + offset);
        offset += sizeof(page_id_t);
        col_num_ = *reinterpret_cast<const int*>(src + offset);
        offset += sizeof(int);
        std::cout << col_num_ << "\n";
        for(int i = 0; i < col_num_; ++i) {
            // col_types_[i] = *reinterpret_cast<const ColType*>(src + offset);
            ColType type = *reinterpret_cast<const ColType*>(src + offset);
            offset += sizeof(ColType);
            col_types_.push_back(type);
        }
        for(int i = 0; i < col_num_; ++i) {
            // col_lens_[i] = *reinterpret_cast<const int*>(src + offset);
            int len = *reinterpret_cast<const int*>(src + offset);
            offset += sizeof(int);
            col_lens_.push_back(len);
        }
        col_tot_len_ = *reinterpret_cast<const int*>(src + offset);
        offset += sizeof(int);
        btree_order_ = *reinterpret_cast<const int*>(src + offset);
        offset += sizeof(int);
        keys_size_ = *reinterpret_cast<const int*>(src + offset);
        offset += sizeof(int);
        first_leaf_ = *reinterpret_cast<const page_id_t*>(src+ offset);
        offset += sizeof(page_id_t);
        last_leaf_ = *reinterpret_cast<const page_id_t*>(src + offset);
        offset += sizeof(page_id_t);
        assert(offset == tot_len_);
    }
};

/**
 * @class IxPageHdr
 * @brief 索引页面头
 * @description: 存储B+树节点页面的头部信息
 */
class IxPageHdr {
public:
    page_id_t next_free_page_no;    ///< 未使用
    page_id_t parent;               ///< 父亲节点所在页面的页号
    int num_key;                    ///< 已插入的keys数量，key_idx∈[0,num_key)
    bool is_leaf;                   ///< 是否为叶节点
    page_id_t prev_leaf;            ///< 前一个叶子节点的页号，仅在is_leaf为true时有效
    page_id_t next_leaf;            ///< 下一个叶子节点的页号，仅在is_leaf为true时有效
};

/**
 * @class Iid
 * @brief 索引标识符
 * @description: 用于标识索引中的特定位置
 */
class Iid {
public:
    int page_no;    ///< 页面号
    int slot_no;    ///< 槽位号

    friend bool operator==(const Iid &x, const Iid &y) { return x.page_no == y.page_no && x.slot_no == y.slot_no; }

    friend bool operator!=(const Iid &x, const Iid &y) { return !(x == y); }
};