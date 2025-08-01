/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "buffer_pool_manager.h"
#include <iostream>
#include <vector>
#include "storage/page.h"
#include "recovery/log_manager.h"

// ======================修改======================
// 添加全局锁
pthread_mutex_t *log_mutex;
// 【辅助函数】用于将脏页刷盘，包含关键的WAL检查
void FlushPageInternal(Page* page, DiskManager* disk_manager, LogManager* log_manager) {
    if (!page->is_dirty()) {
        return;
    }
    
    // 【核心】WAL协议：在刷写脏页前，必须确保相关日志已落盘
    if (log_manager != nullptr && page->get_page_lsn() > log_manager->get_persist_lsn()) {
        // log_manager->flush_log_to_disk(); // <-- 删除旧的调用
        log_manager->wait_for_flush(page->get_page_lsn()); // <-- 使用新的等待函数
    }
    
    disk_manager->write_page(page->get_page_id().fd, page->get_page_id().page_no, page->get_data(), PAGE_SIZE);
    page->dirty(false);
}
// ===============================================

/**
 * @description: 从free_list或replacer中得到可淘汰帧页的 *frame_id
 * @return {bool} true: 可替换帧查找成功 , false: 可替换帧查找失败
 * @param {frame_id_t*} frame_id 帧页id指针,返回成功找到的可替换帧id
 */
bool BufferPoolManager::find_victim_page(frame_id_t *frame_id) {
    // Todo:
    // 1 使用BufferPoolManager::free_list_判断缓冲池是否已满需要淘汰页面
    // 1.1 未满获得frame
    // 1.2 已满使用lru_replacer中的方法选择淘汰页面
    if (!free_list_.empty()) {
        *frame_id = free_list_.front();
        free_list_.pop_front();
        return true;
    }
    return replacer_->victim(frame_id);
}

/**
 * @description: 更新页面数据, 如果为脏页则需写入磁盘，再更新为新页面，更新page元数据(data, is_dirty, page_id)和page table
 * @param {Page*} page 写回页指针
 * @param {PageId} new_page_id 新的page_id
 * @param {frame_id_t} new_frame_id 新的帧frame_id
 */
void BufferPoolManager::update_page(Page *page, PageId new_page_id, frame_id_t new_frame_id) {
    // Todo:
    // 1 如果是脏页，写回磁盘，并且把dirty置为false
    // 2 更新page table
    // 3 重置page的data，更新page id

    // ======================修改======================
    bool is_dirty = page->is_dirty();
    PageId old_page_id = page->get_page_id();
    char data_copy[PAGE_SIZE];
    
    // 1. 如果是脏页，将需要写回的数据复制到临时缓冲区
    if (is_dirty) {
        memcpy(data_copy, page->get_data(), PAGE_SIZE);
    }
    // ===============================================

    page_table_.erase(page->id_);

    // 2. 更新页表和页的元数据，这部分操作很快，可以在锁内完成
    page_table_[new_page_id] = new_frame_id;
    page->reset_memory();
    page->id_ = new_page_id;
    page->is_dirty_ = false;
    page->pin_count_ = 0;
}

/**
 * @description: 从buffer pool获取需要的页。
 *              如果页表中存在page_id（说明该page在缓冲池中），并且pin_count++。
 *              如果页表不存在page_id（说明该page在磁盘中），则找缓冲池victim page，将其替换为磁盘中读取的page，pin_count置1。
 * @return {Page*} 若获得了需要的页则将其返回，否则返回nullptr
 * @param {PageId} page_id 需要获取的页的PageId
 */
Page *BufferPoolManager::fetch_page(PageId page_id) {
    // Todo:
    //  1.     从page_table_中搜寻目标页
    //  1.1    若目标页有被page_table_记录，则将其所在frame固定(pin)，并返回目标页。
    //  1.2    否则，尝试调用find_victim_page获得一个可用的frame，若失败则返回nullptr
    //  2.     若获得的可用frame存储的为dirty page，则须调用update_page将page写回到磁盘
    //  3.     调用disk_manager_的read_page读取目标页到frame
    //  4.     固定目标页，更新pin_count_
    //  5.     返回目标页

    // --- 【添加内部调试打印】 ---
    std::cout << "  [BPM::fetch_page] Entered for page " << page_id.page_no << std::endl;
    if (disk_manager_ == nullptr) {
        std::cout << "  [BPM::fetch_page] FATAL: disk_manager_ is NULL!" << std::endl;
    }
    if (replacer_ == nullptr) {
        std::cout << "  [BPM::fetch_page] FATAL: replacer_ is NULL!" << std::endl;
    }
    if (pages_ == nullptr) {
        std::cout << "  [BPM::fetch_page] FATAL: pages_ array is NULL!" << std::endl;
    }

    // ======================修改======================
    std::lock_guard<std::mutex> guard(latch_);

    // 1. 如果页在缓冲池中
    if (page_table_.count(page_id)) {
        frame_id_t frame_id = page_table_[page_id];
        Page *page = &pages_[frame_id];
        page->pin_count_++;
        replacer_->pin(frame_id);
        return page;
    }

    // 2. 如果页不在缓冲池中，需要找一个空闲帧
    frame_id_t frame_id;
    if (!find_victim_page(&frame_id)) {
        return nullptr; // 缓冲池已满且所有页都被pin住
    }

    // 3. 如果找到的帧是脏的，写回磁盘（包含WAL检查）
    Page *victim_page = &pages_[frame_id];
    if (victim_page->is_dirty()) {
        FlushPageInternal(victim_page, disk_manager_, log_manager_);
    }

    // 4. 更新元数据
    page_table_.erase(victim_page->get_page_id());
    page_table_[page_id] = frame_id;

    // 5. 从磁盘读取新页内容并更新页状态
    disk_manager_->read_page(page_id.fd, page_id.page_no, victim_page->get_data(), PAGE_SIZE);
    victim_page->id_ = page_id;
    victim_page->pin_count_ = 1;
    victim_page->is_dirty_ = false;
    victim_page->reset_page_lsn(); // 【重要】新读入的页，其LSN应重置
    replacer_->pin(frame_id);

    return victim_page;
}

/**
 * @description: 取消固定pin_count>0的在缓冲池中的page
 * @return {bool} 如果目标页的pin_count<=0则返回false，否则返回true
 * @param {PageId} page_id 目标page的page_id
 * @param {bool} is_dirty 若目标page应该被标记为dirty则为true，否则为false
 */
bool BufferPoolManager::unpin_page(PageId page_id, bool is_dirty) {
    // Todo:
    // 0. lock latch
    // 1. 尝试在page_table_中搜寻page_id对应的页P
    // 1.1 P在页表中不存在 return false
    // 1.2 P在页表中存在，获取其pin_count_
    // 2.1 若pin_count_已经等于0，则返回false
    // 2.2 若pin_count_大于0，则pin_count_自减一
    // 2.2.1 若自减后等于0，则调用replacer_的Unpin
    // 3 根据参数is_dirty，更改P的is_dirty_
    std::lock_guard<std::mutex> guard(latch_);

    auto it = page_table_.find(page_id);
    if (it == page_table_.end()) {
        // 找不到
        return false;
    }
    frame_id_t frame_id = it->second;

    Page *page = &pages_[frame_id];
    if (page->pin_count_ == 0) {
        return false;
    }
    page->pin_count_--;

    // ======================修改======================
    // 调试日志 (UNPIN) 
    // pthread_mutex_lock(log_mutex);
    std::cout << "[UNPIN] fd: " << page_id.fd << ", PageID: " << page_id.page_no
              << ", FrameID: " << frame_id << ", New PinCount: " << page->pin_count_ << std::endl;
    // pthread_mutex_unlock(log_mutex);
    // ===============================================

    if (page->pin_count_ == 0) {
        replacer_->unpin(frame_id);
    }
    if (is_dirty) {
        page->is_dirty_ = true;
    }
    return true;
}

/**
 * @description: 将目标页写回磁盘，不考虑当前页面是否正在被使用
 * @return {bool} 成功则返回true，否则返回false(只有page_table_中没有目标页时)
 * @param {PageId} page_id 目标页的page_id，不能为INVALID_PAGE_ID
 */
// bool BufferPoolManager::flush_page(PageId page_id) {
//     // Todo:
//     // 0. lock latch
//     // 1. 查找页表,尝试获取目标页P
//     // 1.1 目标页P没有被page_table_记录 ，返回false
//     // 2. 无论P是否为脏都将其写回磁盘。
//     // 3. 更新P的is_dirty_

//     // ======================修改======================
//     std::lock_guard<std::mutex> guard(latch_);
//     // ===============================================

//     // std::lock_guard<std::mutex> guard(latch_);
//     auto it = page_table_.find(page_id);
//     if (it == page_table_.end()) {
//         // 找不到

//         return false;
//     }
//     frame_id_t frame_id = it->second;
//     Page *page = &pages_[frame_id];

//     // 调用包含WAL检查的内部函数
//     FlushPageInternal(page, disk_manager_, log_manager_);

//     return true;
// }
bool BufferPoolManager::flush_page(PageId page_id) {
    lsn_t page_lsn = INVALID_LSN;
    Page* page_to_flush = nullptr;
    frame_id_t frame_id_to_flush;
    bool is_dirty = false;

    // 步骤 1: 在一个临时的作用域内获取锁，只为了安全地读取页面的状态信息
    {
        std::lock_guard<std::mutex> guard(latch_);
        auto it = page_table_.find(page_id);
        if (it == page_table_.end()) {
            return false; // 页面不在缓冲池中
        }
        frame_id_to_flush = it->second;
        page_to_flush = &pages_[frame_id_to_flush];
        
        // 记录下需要的信息
        is_dirty = page_to_flush->is_dirty();
        page_lsn = page_to_flush->get_page_lsn();
    } // BPM latch_ 在这里被自动释放

    // 如果页面本身不是脏的，就没必要继续了
    if (!is_dirty) {
        return true;
    }

    // 步骤 2: 在不持有任何锁的情况下，等待日志刷盘。这是打破死锁的关键。
    if (log_manager_ != nullptr && page_lsn != INVALID_LSN) {
        log_manager_->wait_for_flush(page_lsn);
    }
    
    // 步骤 3: 重新获取锁，以安全地进行磁盘写入操作
    {
        std::lock_guard<std::mutex> guard(latch_);
        // 重新验证页面状态，因为在等待时可能已经有其他线程修改过它
        auto it = page_table_.find(page_id);
        if (it == page_table_.end() || !pages_[it->second].is_dirty()) {
            // 页面可能已经被其他线程删掉或刷盘了，我们的工作已完成
            return true;
        }
        page_to_flush = &pages_[it->second];

        // 执行磁盘写入，并更新页面的脏位
        disk_manager_->write_page(page_to_flush->get_page_id().fd, page_to_flush->get_page_id().page_no, page_to_flush->get_data(), PAGE_SIZE);
        page_to_flush->dirty(false);
    }
    
    return true;
}

/**
 * @description: 创建一个新的page，即从磁盘中移动一个新建的空page到缓冲池某个位置。
 * @return {Page*} 返回新创建的page，若创建失败则返回nullptr
 * @param {PageId*} page_id 当成功创建一个新的page时存储其page_id
 */
Page *BufferPoolManager::new_page(PageId *page_id) {
    // 1.   获得一个可用的frame，若无法获得则返回nullptr
    // 2.   在fd对应的文件分配一个新的page_id
    // 3.   将frame的数据写回磁盘
    // 4.   固定frame，更新pin_count_
    // 5.   返回获得的page
    
    // ======================修改======================
    std::lock_guard<std::mutex> guard(latch_);
    // ===============================================

    // std::lock_guard<std::mutex> guard(latch_);
    frame_id_t frame_id;
    if (!find_victim_page(&frame_id)) {
        
        return nullptr;
    }

    // ======================修改======================
    Page *victim_page = &pages_[frame_id];

    if (victim_page->is_dirty()) {
        FlushPageInternal(victim_page, disk_manager_, log_manager_);
    }

    page_table_.erase(victim_page->get_page_id());


    // 分配新的page_no
    page_id->page_no = disk_manager_->allocate_page(page_id->fd);
    
    page_table_[*page_id] = frame_id;
    
    victim_page->id_ = *page_id;
    victim_page->pin_count_ = 1;
    victim_page->is_dirty_ = false;
    victim_page->reset_memory();
    victim_page->reset_page_lsn();
    replacer_->pin(frame_id);

    return victim_page;
}

/**
 * @description: 从buffer_pool删除目标页
 * @return {bool} 如果目标页不存在于buffer_pool或者成功被删除则返回true，若其存在于buffer_pool但无法删除则返回false
 * @param {PageId} page_id 目标页
 */
bool BufferPoolManager::delete_page(PageId page_id) {
    // 1.   在page_table_中查找目标页，若不存在返回true
    // 2.   若目标页的pin_count不为0，则返回false
    // 3.   将目标页数据写回磁盘，从页表中删除目标页，重置其元数据，将其加入free_list_，返回true

    // ======================修改======================
    std::lock_guard<std::mutex> guard(latch_);
    // ===============================================

    // std::lock_guard<std::mutex> guard(latch_);
    auto it = page_table_.find(page_id);
    if (it == page_table_.end()) {
        // 找不到

        return true;
    }
    frame_id_t frame_id = it->second;

    Page *page = &pages_[frame_id];
    if (page->pin_count_ != 0) {

        return false;
    }


    // 从页表中移除
    page_table_.erase(page_id);
    // 加入空闲列表
    free_list_.push_back(frame_id);

    // 重置元数据
    page->id_ = {.fd = -1, .page_no = INVALID_PAGE_ID};
    page->pin_count_ = 0;
    page->is_dirty_ = false;
    page->reset_memory();
    page->reset_page_lsn();

    // 在锁外执行磁盘操作
    disk_manager_->deallocate_page(page_id.page_no);
    // ===============================================

    return true;
}

/**
 * @description: 将buffer_pool中的所有页写回到磁盘
 * @param {int} fd 文件句柄
 */
void BufferPoolManager::flush_all_pages(int fd) {
    std::vector<PageId> pages_to_flush;
    {
        std::lock_guard<std::mutex> guard(latch_);
        for (auto const& [page_id, frame_id] : page_table_) {
            if (page_id.fd == fd) {
                pages_to_flush.push_back(page_id);
            }
        }
    }
    
    for (const auto& page_id : pages_to_flush) {
        flush_page(page_id);
    }

}

// --- 【新增函数的实现】 ---
/**
 * @description: 将缓冲池中的所有文件的所有脏页写回到磁盘，专门用于检查点
 */
// 内存安全且并发安全的推荐版本
void BufferPoolManager::flush_all_dirty_pages_global() {
    // 步骤 1: 在锁内，安全地获取所有脏页的 PageId 列表。
    // 这个操作很快，且 vector<PageId> 占用的内存很小。
    std::vector<PageId> dirty_page_ids;
    {
        std::lock_guard<std::mutex> guard(latch_);
        for (auto const& [page_id, frame_id] : page_table_) {
            if (pages_[frame_id].is_dirty()) {
                dirty_page_ids.push_back(page_id);
            }
        }
    } // 锁在这里被自动释放

    // 步骤 2: 在锁外，遍历 ID 列表，逐个刷写页面。
    for (const auto& page_id : dirty_page_ids) {
        // 调用我们刚才修正过的、并发安全的 flush_page 函数
        flush_page(page_id);
    }
}