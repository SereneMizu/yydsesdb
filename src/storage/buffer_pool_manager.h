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
 * @file buffer_pool_manager.h
 * @brief 缓冲池管理器头文件
 * @description: 定义了缓冲池管理器类，负责管理内存中的页面缓存，
 * 包括页面的获取、释放、刷新、分配和删除等操作
 */

#pragma once
#include <fcntl.h>
#include <unistd.h>

#include <cassert>
#include <list>
#include <unordered_map>
#include <vector>
#include <pthread.h>

#include "disk_manager.h"
#include "errors.h"
#include "page.h"
#include "replacer/lru_replacer.h"
#include "replacer/replacer.h"

extern pthread_mutex_t *log_mutex;  ///< 日志互斥锁

/**
 * @brief 缓冲池管理器类
 * @description: 负责管理内存中的页面缓存，提供页面的获取、释放、刷新等功能。
 * 使用LRU替换策略管理有限的内存页面，并与磁盘管理器协作进行页面的持久化。
 */
class BufferPoolManager {
   private:
    size_t pool_size_;      ///< 缓冲池中可容纳页面的个数，即帧的个数
    Page *pages_;           ///< 缓冲池中的Page对象数组，在构造函数中申请内存空间，在析构函数中释放
    std::unordered_map<PageId, frame_id_t, PageIdHash> page_table_; ///< 页面ID到帧号的映射哈希表，用于快速定位页面
    std::list<frame_id_t> free_list_;   ///< 空闲帧编号的链表，用于快速分配空闲帧
    DiskManager *disk_manager_;  ///< 磁盘管理器指针，用于页面的磁盘I/O操作
    Replacer *replacer_;    ///< 页面替换策略，当前使用LRU替换策略
    std::mutex latch_;      ///< 互斥锁，用于共享数据结构的并发控制

   public:
    /**
     * @brief 缓冲池管理器构造函数
     * @param pool_size 缓冲池大小（页面数量）
     * @param disk_manager 磁盘管理器指针
     * @description: 初始化缓冲池，分配页面数组，创建替换器，初始化空闲列表
     */
    BufferPoolManager(size_t pool_size, DiskManager *disk_manager)
        : pool_size_(pool_size), disk_manager_(disk_manager) {
        // 为buffer pool分配一块连续的内存空间
        pages_ = new Page[pool_size_];
        // 根据配置创建替换器（当前统一使用LRU策略）
        if (REPLACER_TYPE.compare("LRU"))
            replacer_ = new LRUReplacer(pool_size_);
        else if (REPLACER_TYPE.compare("CLOCK"))
            replacer_ = new LRUReplacer(pool_size_);
        else {
            replacer_ = new LRUReplacer(pool_size_);
        }
        // 初始化时，所有的page都在free_list_中
        for (size_t i = 0; i < pool_size_; ++i) {
            free_list_.emplace_back(static_cast<frame_id_t>(i));  // 将帧号添加到空闲列表
        }
    }

    /**
     * @brief 缓冲池管理器析构函数
     * @description: 释放页面数组和替换器的内存
     */
    ~BufferPoolManager() {
        delete[] pages_;
        delete replacer_;
    }

    /**
     * @brief 将目标页面标记为脏页
     * @param page 要标记的页面指针
     * @description: 静态方法，用于将页面标记为已修改状态
     */
    static void mark_dirty(Page* page) { page->is_dirty_ = true; }

   public: 
    /**
     * @brief 获取指定页面
     * @param page_id 要获取的页面ID
     * @return 页面指针，如果获取失败返回nullptr
     * @description: 从缓冲池中获取页面，如果页面不在内存中则从磁盘加载
     */
    Page* fetch_page(PageId page_id);

    /**
     * @brief 取消固定页面
     * @param page_id 要取消固定的页面ID
     * @param is_dirty 页面是否为脏页
     * @return 操作是否成功
     * @description: 减少页面的引用计数，允许页面被替换
     */
    bool unpin_page(PageId page_id, bool is_dirty);

    /**
     * @brief 刷新指定页面到磁盘
     * @param page_id 要刷新的页面ID
     * @return 操作是否成功
     * @description: 将指定页面的数据写回磁盘
     */
    bool flush_page(PageId page_id);

    /**
     * @brief 创建新页面
     * @param page_id 输出参数，返回新创建页面的ID
     * @return 新页面的指针，如果创建失败返回nullptr
     * @description: 在缓冲池中分配一个新页面
     */
    Page* new_page(PageId* page_id);

    /**
     * @brief 删除指定页面
     * @param page_id 要删除的页面ID
     * @return 操作是否成功
     * @description: 从缓冲池和磁盘中删除指定页面
     */
    bool delete_page(PageId page_id);

    /**
     * @brief 刷新指定文件的所有页面
     * @param fd 文件描述符
     * @description: 将指定文件的所有脏页写回磁盘
     */
    void flush_all_pages(int fd);

   private:
    /**
     * @brief 查找可替换的页面
     * @param frame_id 输出参数，返回可替换页面的帧号
     * @return 是否找到可替换页面
     * @description: 使用替换策略查找可以被替换的页面帧
     */
    bool find_victim_page(frame_id_t* frame_id);

    /**
     * @brief 更新页面信息
     * @param page 要更新的页面指针
     * @param new_page_id 新的页面ID
     * @param new_frame_id 新的帧号
     * @description: 更新页面的ID和帧号信息，用于页面替换
     */
    void update_page(Page* page, PageId new_page_id, frame_id_t new_frame_id);
};