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
 * @file page.h
 * @brief 页面管理相关数据结构定义
 * @description: 定义了数据库页面的基本数据结构，包括页面ID、页面类和相关的哈希函数
 * 页面是数据库存储的基本单位，用于在内存和磁盘之间传输数据
 */

#pragma once

#include "common/config.h"
#include <string>
#include <cstring>

/**
 * @brief 页面标识符结构体
 * @description: 用于唯一标识数据库中的每个页面，由文件描述符和页面号组成
 * 提供了比较操作、哈希计算和字符串转换等功能
 */
struct PageId {
    int fd;  ///< 页面所在文件的文件描述符
    page_id_t page_no = INVALID_PAGE_ID;  ///< 页面在文件中的编号

    /**
     * @brief 页面ID相等比较操作符
     * @param x 第一个页面ID
     * @param y 第二个页面ID
     * @return 如果两个页面ID相等则返回true
     */
    friend bool operator==(const PageId &x, const PageId &y) { 
        return x.fd == y.fd && x.page_no == y.page_no; 
    }
    
    /**
     * @brief 页面ID小于比较操作符
     * @param x 要比较的页面ID
     * @return 如果当前页面ID小于x则返回true
     */
    bool operator<(const PageId& x) const {
        if(fd < x.fd) return true;
        return page_no < x.page_no;
    }

    /**
     * @brief 将页面ID转换为字符串表示
     * @return 页面ID的字符串表示
     */
    std::string toString() {
        return "{fd: " + std::to_string(fd) + " page_no: " + std::to_string(page_no) + "}"; 
    }

    /**
     * @brief 获取页面ID的64位整数表示
     * @return 页面ID的64位整数值
     */
    inline int64_t Get() const {
        return (static_cast<int64_t>(fd << 16) | page_no);
    }
};

/**
 * @brief PageId的自定义哈希函数
 * @description: 用于在unordered_map等哈希容器中使用PageId作为键
 * 通过组合文件描述符和页面号生成哈希值
 */
struct PageIdHash {
    /**
     * @brief 计算PageId的哈希值
     * @param x 要计算哈希值的PageId
     * @return 哈希值
     */
    size_t operator()(const PageId &x) const { 
        return (x.fd << 16) | x.page_no; 
    }
};

/**
 * @brief std::hash的PageId特化版本
 * @description: 为PageId提供标准库哈希支持，使其可以在std::unordered_map等容器中使用
 */
template <>
struct std::hash<PageId> {
    /**
     * @brief 计算PageId的标准库哈希值
     * @param obj 要计算哈希值的PageId对象
     * @return 哈希值
     */
    size_t operator()(const PageId &obj) const { 
        return std::hash<int64_t>()(obj.Get()); 
    }
};

/**
 * @description: Page是RMDB数据存储的基本单位，负责管理固定大小的数据块
 * 页面对象可以存在于磁盘文件中，也可以加载到缓冲池的帧中
 * 提供了页面的基本属性管理，包括页面ID、数据内容、脏页标记和引用计数
 */
class Page {
    friend class BufferPoolManager;  ///< 允许缓冲池管理器访问私有成员

   public:
    
    Page() { reset_memory(); }  ///< 构造函数，初始化页面内存

    ~Page() = default;  ///< 默认析构函数

    PageId get_page_id() const { return id_; }  ///< 获取页面ID

    inline char *get_data() { return data_; }  ///< 获取页面数据指针

    bool is_dirty() const { return is_dirty_; }  ///< 检查页面是否为脏页

    static constexpr size_t OFFSET_PAGE_START = 0;  ///< 页面起始偏移量
    static constexpr size_t OFFSET_LSN = 0;  ///< LSN在页面中的偏移量
    static constexpr size_t OFFSET_PAGE_HDR = 4;  ///< 页面头部偏移量

    inline lsn_t get_page_lsn() { return *reinterpret_cast<lsn_t *>(get_data() + OFFSET_LSN) ; }  ///< 获取页面的日志序列号

    inline void set_page_lsn(lsn_t page_lsn) { memcpy(get_data() + OFFSET_LSN, &page_lsn, sizeof(lsn_t)); }  ///< 设置页面的日志序列号

   private:
    void reset_memory() { memset(data_, OFFSET_PAGE_START, PAGE_SIZE); }  ///< 重置页面内存，将data_的PAGE_SIZE个字节填充为0

    PageId id_;  ///< 页面的唯一标识符

    char data_[PAGE_SIZE] = {};  ///< 页面存储的实际数据，该页面在bufferPool中的偏移地址

    bool is_dirty_ = false;  ///< 脏页标记，表示页面是否被修改

    int pin_count_ = 0;  ///< 引用计数，表示固定此页面的线程数量
};