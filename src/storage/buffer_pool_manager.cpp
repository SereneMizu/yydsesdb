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
 * @file buffer_pool_manager.cpp
 * @brief 缓冲池管理器实现
 * @description: 实现数据库缓冲池的核心功能，包括页面的获取、释放、刷新、创建和删除等操作
 * 缓冲池是数据库系统中的重要组件，负责在内存中缓存磁盘页面，提高数据访问效率
 */

#include "buffer_pool_manager.h"

pthread_mutex_t *log_mutex;  // 日志互斥锁，用于多线程环境下的日志同步
/**
 * @brief 查找可用于替换的帧页
 * @description: 从空闲列表或LRU替换器中获取可淘汰的帧页ID
 * 优先使用空闲列表中的帧，如果空闲列表为空则使用LRU算法选择淘汰页面
 * @param frame_id 输出参数，返回找到的可替换帧ID
 * @return true 成功找到可替换帧，false 查找失败（缓冲池已满且无法淘汰）
 * @note 这是缓冲池页面替换策略的核心函数
 */
bool BufferPoolManager::find_victim_page(frame_id_t *frame_id) {
    // 首先检查是否有空闲帧可用
    if (!free_list_.empty()) {
        // 从空闲列表中获取一个帧
        *frame_id = free_list_.front();
        free_list_.pop_front();
        return true;
    }
    // 空闲列表为空，使用LRU替换算法选择淘汰页面
    return replacer_->victim(frame_id);
}

/**
 * @brief 更新页面信息并处理脏页写回
 * @description: 将页面更新为新的页面ID，如果原页面是脏页则先写回磁盘
 * 同时更新页表映射关系，确保数据一致性
 * @param page 要更新的页面指针
 * @param new_page_id 新的页面ID
 * @param new_frame_id 新的帧ID
 * @note 这个函数是页面替换过程中的关键步骤
 */
void BufferPoolManager::update_page(Page *page, PageId new_page_id, frame_id_t new_frame_id) {
    // 如果页面被修改过（脏页），需要先写回磁盘
    if (page->is_dirty()) {
        disk_manager_->write_page(page->id_.fd, page->id_.page_no, page->get_data(), PAGE_SIZE);
        page->is_dirty_ = false;  // 写回后清除脏标记
    }

    // 从页表中移除旧的页面映射
    page_table_.erase(page->id_);

    // 在页表中建立新的页面到帧的映射关系
    page_table_[new_page_id] = new_frame_id;
    page->reset_memory();  // 重置页面内存内容
    page->id_ = new_page_id;  // 更新页面ID
    page->is_dirty_ = false;  // 清除脏标记
    page->pin_count_ = 0;  // 重置引用计数
}

/**
 * @brief 从缓冲池中获取指定页面
 * @description: 如果页面已在缓冲池中则直接返回并增加引用计数；
 * 如果页面不在缓冲池中，则从磁盘读取页面到缓冲池中的可用帧
 * @param page_id 要获取的页面ID
 * @return 成功返回页面指针，失败返回nullptr
 * @note 返回的页面会被固定（pin），使用完毕后需要调用unpin_page释放
 */
Page *BufferPoolManager::fetch_page(PageId page_id) {
    std::lock_guard<std::mutex> guard(latch_);  // 加锁保证线程安全
    frame_id_t frame_id;
    
    // 首先在页表中查找目标页面
    auto it = page_table_.find(page_id);
    if (it != page_table_.end()) {
        // 页面已在缓冲池中
        frame_id = it->second;
        Page *page = &pages_[frame_id];
        page->pin_count_++;  // 增加引用计数
        replacer_->pin(frame_id);  // 在LRU替换器中固定该帧
        return page;
    }
    
    // 页面不在缓冲池中，需要从磁盘读取
    if (!find_victim_page(&frame_id)) {
        return nullptr;  // 无法找到可用帧
    }
    
    // 获取受害页面并更新为新页面
    Page *victim_page = &pages_[frame_id];
    update_page(victim_page, page_id, frame_id);

    // 从磁盘读取页面数据到缓冲池帧中
    disk_manager_->read_page(page_id.fd, page_id.page_no, victim_page->get_data(), PAGE_SIZE);

    // 固定新读取的页面
    victim_page->pin_count_++;  // 设置引用计数为1
    replacer_->pin(frame_id);  // 在LRU替换器中固定该帧
    return victim_page;
}

/**
 * @brief 取消固定缓冲池中的页面
 * @description: 减少页面的引用计数，当引用计数降为0时允许该页面被替换
 * 同时可以标记页面为脏页
 * @param page_id 要取消固定的页面ID
 * @param is_dirty 是否将页面标记为脏页
 * @return 成功返回true，失败返回false（页面不存在或引用计数已为0）
 * @note 只有当页面的引用计数大于0时才能取消固定
 */
bool BufferPoolManager::unpin_page(PageId page_id, bool is_dirty) {
    std::lock_guard<std::mutex> guard(latch_);  // 加锁保证线程安全
    
    // 在页表中查找目标页面
    auto it = page_table_.find(page_id);
    if (it == page_table_.end()) {
        return false;  // 页面不在缓冲池中
    }
    
    frame_id_t frame_id = it->second;
    Page *page = &pages_[frame_id];
    
    // 检查引用计数是否有效
    if (page->pin_count_ == 0) {
        return false;  // 引用计数已为0，无法再减少
    }
    
    // 减少引用计数
    page->pin_count_--;
    
    // 如果引用计数降为0，则在LRU替换器中取消固定
    if (page->pin_count_ == 0) {
        replacer_->unpin(frame_id);
    }
    
    // 根据参数设置脏页标记
    if (is_dirty) {
        page->is_dirty_ = true;
    }
    
    return true;
}

/**
 * @brief 将指定页面刷新到磁盘
 * @description: 强制将页面写回磁盘，无论页面当前是否被使用
 * 主要用于确保数据持久化和一致性
 * @param page_id 要刷新的页面ID，不能为INVALID_PAGE_ID
 * @return 成功返回true，失败返回false（页面不在缓冲池中）
 * @note 此操作不考虑页面的引用计数，强制执行写回
 */
bool BufferPoolManager::flush_page(PageId page_id) {
    std::lock_guard<std::mutex> guard(latch_);  // 加锁保证线程安全
    
    // 在页表中查找目标页面
    auto it = page_table_.find(page_id);
    if (it == page_table_.end()) {
        return false;  // 页面不在缓冲池中
    }
    
    // 获取页面并强制写回磁盘
    frame_id_t frame_id = it->second;
    Page *page = &pages_[frame_id];
    disk_manager_->write_page(page_id.fd, page_id.page_no, page->get_data(), PAGE_SIZE);
    page->is_dirty_ = false;  // 清除脏页标记
    
    return true;
}

/**
 * @brief 创建一个新的页面
 * @description: 在磁盘上分配一个新页面并将其加载到缓冲池中的可用帧
 * 新页面会被自动固定，防止被立即替换
 * @param page_id 输出参数，返回新创建页面的ID
 * @return 成功返回新页面指针，失败返回nullptr
 * @note 返回的页面已被固定，使用完毕后需要调用unpin_page释放
 */
Page *BufferPoolManager::new_page(PageId *page_id) {
    std::lock_guard<std::mutex> guard(latch_);  // 加锁保证线程安全
    
    // 获取一个可用的帧
    frame_id_t frame_id;
    if (!find_victim_page(&frame_id)) {
        return nullptr;  // 无法获得可用帧
    }
    
    // 在磁盘上分配新的页面ID
    page_id->page_no = disk_manager_->allocate_page(page_id->fd);

    // 更新帧中的页面信息
    Page *page = &pages_[frame_id];
    update_page(page, *page_id, frame_id);
    page->pin_count_ = 1;  // 设置引用计数为1

    // 在LRU替换器中固定该帧
    replacer_->pin(frame_id);
    return page;
}

/**
 * @brief 从缓冲池中删除指定页面
 * @description: 删除页面前会检查页面是否仍被使用（引用计数是否为0）
 * 只有未被使用的页面才能被删除，同时会从磁盘上释放该页面
 * @param page_id 要删除的页面ID
 * @return 成功删除或页面不存在返回true，页面仍被使用返回false
 * @note 只有引用计数为0的页面才能被删除
 */
bool BufferPoolManager::delete_page(PageId page_id) {
    std::lock_guard<std::mutex> guard(latch_);  // 加锁保证线程安全
    
    // 在页表中查找目标页面
    auto it = page_table_.find(page_id);
    if (it == page_table_.end()) {
        return true;  // 页面不存在，视为删除成功
    }
    
    frame_id_t frame_id = it->second;
    Page *page = &pages_[frame_id];
    
    // 检查页面是否仍被使用
    if (page->pin_count_ != 0) {
        return false;  // 页面仍被引用，无法删除
    }
    
    // 从磁盘上释放页面空间
    disk_manager_->deallocate_page(page_id.page_no);
    
    // 从页表中移除页面映射
    page_table_.erase(it);

    // 重置页面元数据
    page->reset_memory();  // 清空页面内容
    page->id_.fd = -1;  // 重置文件描述符
    page->id_.page_no = INVALID_PAGE_ID;  // 重置页面号
    page->pin_count_ = 0;  // 重置引用计数
    page->is_dirty_ = false;  // 清除脏页标记

    // 将帧添加到空闲列表中以供重用
    free_list_.push_back(frame_id);
    return true;
}

/**
 * @brief 将指定文件的所有页面刷新到磁盘
 * @description: 遍历缓冲池中的所有页面，将属于指定文件的页面全部写回磁盘
 * 主要用于文件关闭或数据库关闭时确保数据持久化
 * @param fd 要刷新的文件描述符
 * @note 此操作会强制写回所有相关页面，无论是否为脏页
 */
void BufferPoolManager::flush_all_pages(int fd) {
    std::lock_guard<std::mutex> guard(latch_);  // 加锁保证线程安全
    
    // 遍历页表中的所有页面
    for (auto &item : page_table_) {
        PageId page_id = item.first;
        frame_id_t frame_id = item.second;
        
        // 只处理属于指定文件的页面
        if (page_id.fd == fd) {
            Page *page = &pages_[frame_id];
            // 将页面数据写回磁盘
            disk_manager_->write_page(page_id.fd, page_id.page_no, page->get_data(), PAGE_SIZE);
            page->is_dirty_ = false;  // 清除脏页标记
        }
    }
}