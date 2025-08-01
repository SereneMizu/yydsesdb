/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */
#include "rm_file_handle.h"

/**
 * @description: 获取当前表中记录号为rid的记录
 * @param {Rid&} rid 记录号，指定记录的位置
 * @param {Context*} context
 * @return {unique_ptr<RmRecord>} rid对应的记录对象指针
 */
std::unique_ptr<RmRecord> RmFileHandle::get_record(const Rid& rid, Context* context) const {
    // Todo:
    // 1. 获取指定记录所在的page handle
    // 2. 初始化一个指向RmRecord的指针（赋值其内部的data和size）
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);
    return std::make_unique<RmRecord>(page_handle.file_hdr->record_size, page_handle.get_slot(rid.slot_no));
}

/**
 * @description: 在当前表中插入一条记录，不指定插入位置
 * @param {char*} buf 要插入的记录的数据
 * @param {Context*} context
 * @return {Rid} 插入的记录的记录号（位置）
 */
Rid RmFileHandle::insert_record(char* buf, Context* context) {
    // Todo:
    // 1. 获取当前未满的page handle
    // 2. 在page handle中找到空闲slot位置
    // 3. 将buf复制到空闲slot位置
    // 4. 更新page_handle.page_hdr中的数据结构
    // 注意考虑插入一条记录后页面已满的情况，需要更新file_hdr_.first_free_page_no

    // RmPageHandle page_handle = create_page_handle();
    RmPageHandle page_handle = create_page_handle(context); //【修改】传递 context
    int slot_no = Bitmap::first_bit(0, page_handle.bitmap, file_hdr_.num_records_per_page);
    
    char* slot = page_handle.get_slot(slot_no);
    memcpy(slot, buf, file_hdr_.record_size);
    Bitmap::set(page_handle.bitmap, slot_no);

    // 【核心修正】记录下是当前事务弄脏了此数据页
    if (context->txn_ != nullptr) {
        context->txn_->get_dirty_pages()->insert(page_handle.page->get_page_id());
    }

    page_handle.page_hdr->num_records++;

    // if (page_handle.page_hdr->num_records == page_handle.file_hdr->num_records_per_page) {
    //     // 满了
    //     file_hdr_.first_free_page_no = page_handle.page_hdr->next_free_page_no;
    // }

    // 【核心修正】如果页面变满了，需要持久化文件头的改动
    if (page_handle.page_hdr->num_records == file_hdr_.num_records_per_page) {
        // 更新内存中的文件头副本
        file_hdr_.first_free_page_no = page_handle.page_hdr->next_free_page_no;

        // 获取、修改并标记脏位，以持久化文件头的修改
        Page* header_page = buffer_pool_manager_->fetch_page({fd_, RM_FILE_HDR_PAGE});
        if (header_page != nullptr) {
            memcpy(header_page->get_data(), &file_hdr_, sizeof(RmFileHdr));
            
            if (context != nullptr && context->txn_ != nullptr) {
                context->txn_->get_dirty_pages()->insert({fd_, RM_FILE_HDR_PAGE});
            }
            buffer_pool_manager_->unpin_page({fd_, RM_FILE_HDR_PAGE}, true);
        }
    }

    return Rid{page_handle.page->get_page_id().page_no, slot_no};
}

/**
 * @description: 在当前表中的指定位置插入一条记录
 * @param {Rid&} rid 要插入记录的位置
 * @param {char*} buf 要插入记录的数据
 */
void RmFileHandle::insert_record(const Rid& rid, char* buf) {
    // ======================修改======================
    // -------------- 新增的保护逻辑 --------------
    // 检查并确保 file_hdr_ 知道这个页面的存在
    // rid.page_no 从 0 开始计数，而 num_pages 是总数
    while (rid.page_no >= file_hdr_.num_pages) {
        // 如果 rid.page_no 指向一个 file_hdr_ 还不知道的页面，
        // 我们必须在这里手动创建它，并更新 num_pages。
        // 这通常意味着恢复流程中存在逻辑断层，但这层保护可以防止数据丢失。
        // 一个简单的做法是调用 create_new_page_handle() 直到 num_pages 足够大。
        // 注意：这只是一个防御性措施，理想情况下恢复逻辑不应依赖它。
        // 一个更简单的保护是直接更新页数。
        file_hdr_.num_pages = rid.page_no + 1;
    }
    // ===============================================
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);
    char* slot = page_handle.get_slot(rid.slot_no);
    memcpy(slot, buf, file_hdr_.record_size);

    // ======================修改======================
    bool was_free = !Bitmap::is_set(page_handle.bitmap, rid.slot_no);
    // ===============================================

    Bitmap::set(page_handle.bitmap, rid.slot_no);
    // page_handle.page_hdr->num_records++;

    // ======================修改======================
    if (was_free) {
        page_handle.page_hdr->num_records++;
    }
    // ===============================================
    if (page_handle.page_hdr->num_records == page_handle.file_hdr->num_records_per_page) {
        // 满了
        file_hdr_.first_free_page_no = page_handle.page_hdr->next_free_page_no;
    }
}

/**
 * @description: 删除记录文件中记录号为rid的记录
 * @param {Rid&} rid 要删除的记录的记录号（位置）
 * @param {Context*} context
 */
void RmFileHandle::delete_record(const Rid& rid, Context* context) {
    // Todo:
    // 1. 获取指定记录所在的page handle
    // 2. 更新page_handle.page_hdr中的数据结构
    // 注意考虑删除一条记录后页面未满的情况，需要调用release_page_handle()
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);

    // 【核心修正】在修改页面之前，将页面ID添加到事务的脏页集合中
    if (context != nullptr && context->txn_ != nullptr) {
        context->txn_->get_dirty_pages()->insert(page_handle.page->get_page_id());
    }
    
    bool should_release = page_handle.page_hdr->num_records == page_handle.file_hdr->num_records_per_page;

    // 只有当记录确实存在时才减少计数
    if (Bitmap::is_set(page_handle.bitmap, rid.slot_no)) {
        Bitmap::reset(page_handle.bitmap, rid.slot_no);
        page_handle.page_hdr->num_records--;
    }

    // Bitmap::reset(page_handle.bitmap, rid.slot_no);
    // page_handle.page_hdr->num_records--;
    // if (should_release) release_page_handle(page_handle);

    // 如果页面从“满”变成了“有空闲”，需要更新文件头的空闲链表
    if (should_release && page_handle.page_hdr->num_records < file_hdr_.num_records_per_page) {
        release_page_handle(page_handle, context); //【修改】传递 context
    }
}

/**
 * @description: 更新记录文件中记录号为rid的记录
 * @param {Rid&} rid 要更新的记录的记录号（位置）
 * @param {char*} buf 新记录的数据
 * @param {Context*} context
 */
void RmFileHandle::update_record(const Rid& rid, char* buf, Context* context) {
    // Todo:
    // 1. 获取指定记录所在的page handle
    // 2. 更新记录
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);

    // 【核心修正】在修改页面之前，将页面ID添加到事务的脏页集合中
    if (context != nullptr && context->txn_ != nullptr) {
        context->txn_->get_dirty_pages()->insert(page_handle.page->get_page_id());
    }
    
    char* slot = page_handle.get_slot(rid.slot_no);
    memcpy(slot, buf, file_hdr_.record_size);
}

/**
 * 以下函数为辅助函数，仅提供参考，可以选择完成如下函数，也可以删除如下函数，在单元测试中不涉及如下函数接口的直接调用
 */
/**
 * @description: 获取指定页面的页面句柄
 * @param {int} page_no 页面号
 * @return {RmPageHandle} 指定页面的句柄
 */
RmPageHandle RmFileHandle::fetch_page_handle(int page_no) const {
    // Todo:
    // 使用缓冲池获取指定页面，并生成page_handle返回给上层
    // if page_no is invalid, throw PageNotExistError exception

    // return RmPageHandle(&file_hdr_, nullptr);

    if (page_no == INVALID_PAGE_ID) {
        throw PageNotExistError("table_name", page_no);
    }
    PageId page_id = {fd_, page_no};
    Page* page = buffer_pool_manager_->fetch_page(page_id);

    // ======================修改======================
    if (page == nullptr) {
        throw OutOfBufferError(); // 或者其他合适的错误
    }
    // 将 buffer_pool_manager_ 传递给 RmPageHandle
    return RmPageHandle(&file_hdr_, page, buffer_pool_manager_);
    // ===============================================

    // return RmPageHandle(&file_hdr_, page);
}

/**
 * @description: 创建一个新的page handle
 * @return {RmPageHandle} 新的PageHandle
 */
// RmPageHandle RmFileHandle::create_new_page_handle() {
//     // Todo:
//     // 1.使用缓冲池来创建一个新page
//     // 2.更新page handle中的相关信息
//     // 3.更新file_hdr_

//     // return RmPageHandle(&file_hdr_, nullptr);

//     // // 1. 使用缓冲池创建一个新的数据页
//     // PageId page_id;
//     // page_id.fd = fd_;
//     // Page* page = buffer_pool_manager_->new_page(&page_id);
//     // if (page == nullptr) {
//     //     throw OutOfBufferError();
//     // }

//     // // 2. 初始化新数据页的页头
//     // // 将 buffer_pool_manager_ 传递给 RmPageHandle
//     // RmPageHandle page_handle(&file_hdr_, page, buffer_pool_manager_);
//     // // RmPageHandle page_handle(&file_hdr_, page);
//     // page_handle.page_hdr->num_records = 0;
//     // page_handle.page_hdr->next_free_page_no = file_hdr_.first_free_page_no;
    
//     // // 【核心修正】开始：持久化文件头的修改
//     // // 3. 获取文件头页（Page 0）
//     // Page* header_page = buffer_pool_manager_->fetch_page({fd_, RM_FILE_HDR_PAGE});
//     // if (header_page == nullptr) {
//     //     throw InternalError("Failed to fetch header page in create_new_page_handle");
//     // }
    
//     // // 4. 更新内存中的文件头副本
//     // file_hdr_.num_pages++;
//     // file_hdr_.first_free_page_no = page->get_page_id().page_no;

//     // // 5. 将更新后的内存副本写回缓冲池中的头页面
//     // memcpy(header_page->get_data(), &file_hdr_, sizeof(RmFileHdr));

//     // // 6. 将头页面标记为脏页，并 unpin
//     // buffer_pool_manager_->unpin_page({fd_, RM_FILE_HDR_PAGE}, true);
//     // // 【核心修正】结束

//     // return page_handle;

//     // 1. 使用缓冲池创建一个新的数据页
//     PageId new_page_id;
//     new_page_id.fd = fd_;
//     Page* new_data_page = buffer_pool_manager_->new_page(&new_page_id);
//     if (new_data_page == nullptr) {
//         throw OutOfBufferError();
//     }
    
//     // 2. 获取并加锁文件头页（Page 0）
//     Page* header_page = buffer_pool_manager_->fetch_page({fd_, RM_FILE_HDR_PAGE});
//     if (header_page == nullptr) {
//         // 如果获取头页面失败，必须 unpin 刚才创建的新页面以避免页面泄漏
//         buffer_pool_manager_->unpin_page(new_page_id, false);
//         throw InternalError("Failed to fetch header page in create_new_page_handle");
//     }

//     // 3. 更新内存中的文件头副本
//     file_hdr_.first_free_page_no = new_data_page->get_page_id().page_no;
//     file_hdr_.num_pages++;

//     // 4. 将更新后的内存副本写回缓冲池中的头页面
//     memcpy(header_page->get_data(), &file_hdr_, sizeof(RmFileHdr));
    
//     // 5. 将头页面标记为脏页，并 unpin
//     buffer_pool_manager_->unpin_page({fd_, RM_FILE_HDR_PAGE}, true);
    
//     // 【核心修正】立即将更新后的头页面刷回磁盘
//     buffer_pool_manager_->flush_page({fd_, RM_FILE_HDR_PAGE});

//     // 6. 初始化新数据页的页头
//     RmPageHandle new_page_handle(&file_hdr_, new_data_page, buffer_pool_manager_);
//     new_page_handle.page_hdr->num_records = 0;
//     new_page_handle.page_hdr->next_free_page_no = RM_NO_PAGE; // 新页面后面没有空闲页
    
//     return new_page_handle;
// }
// 替换 create_new_page_handle
RmPageHandle RmFileHandle::create_new_page_handle(Context *context) { // 【修改】增加 context 参数
    PageId new_page_id;
    new_page_id.fd = fd_;
    Page* new_data_page = buffer_pool_manager_->new_page(&new_page_id);
    if (new_data_page == nullptr) { throw OutOfBufferError(); }
    
    // 获取文件头页
    Page* header_page = buffer_pool_manager_->fetch_page({fd_, RM_FILE_HDR_PAGE});
    if (header_page == nullptr) {
        buffer_pool_manager_->unpin_page(new_page_id, false);
        throw InternalError("Failed to fetch header page");
    }

    // 更新内存副本
    file_hdr_.first_free_page_no = new_data_page->get_page_id().page_no;
    file_hdr_.num_pages++;

    // 写回缓冲池中的头页面
    memcpy(header_page->get_data(), &file_hdr_, sizeof(RmFileHdr));
    
    // 【核心修正】记录下是当前事务弄脏了头页面
    if (context->txn_ != nullptr) {
        context->txn_->get_dirty_pages()->insert({fd_, RM_FILE_HDR_PAGE});
    }
    
    // unpin 头页面，标记为脏页
    buffer_pool_manager_->unpin_page({fd_, RM_FILE_HDR_PAGE}, true);
    
    // 【核心修正】移除导致死锁的 flush_page 调用
    // buffer_pool_manager_->flush_page({fd_, RM_FILE_HDR_PAGE});
    
    // 初始化新数据页
    RmPageHandle new_page_handle(&file_hdr_, new_data_page, buffer_pool_manager_);
    new_page_handle.page_hdr->num_records = 0;
    new_page_handle.page_hdr->next_free_page_no = RM_NO_PAGE;
    
    return new_page_handle;
}

/**
 * @brief 创建或获取一个空闲的page handle
 *
 * @return RmPageHandle 返回生成的空闲page handle
 * @note pin the page, remember to unpin it outside!
 */
// RmPageHandle RmFileHandle::create_page_handle() {
//     // Todo:
//     // 1. 判断file_hdr_中是否还有空闲页
//     //     1.1 没有空闲页：使用缓冲池来创建一个新page；可直接调用create_new_page_handle()
//     //     1.2 有空闲页：直接获取第一个空闲页
//     // 2. 生成page handle并返回给上层

//     // return RmPageHandle(&file_hdr_, nullptr);

//     if (file_hdr_.first_free_page_no != RM_NO_PAGE) {
//         return fetch_page_handle(file_hdr_.first_free_page_no);
//     } else {
//         return create_new_page_handle();
//     }
// }
// 替换 create_page_handle
RmPageHandle RmFileHandle::create_page_handle(Context *context) { //【修改】增加 context 参数
    if (file_hdr_.first_free_page_no != RM_NO_PAGE) {
        return fetch_page_handle(file_hdr_.first_free_page_no);
    } 
    return create_new_page_handle(context);
}

/**
 * @description: 当一个页面从没有空闲空间的状态变为有空闲空间状态时，更新文件头和页头中空闲页面相关的元数据
 */
// void RmFileHandle::release_page_handle(RmPageHandle& page_handle) {
void RmFileHandle::release_page_handle(RmPageHandle& page_handle, Context *context) { //【修改】增加 context 参数
    // Todo:
    // 当page从已满变成未满，考虑如何更新：
    // 1. page_handle.page_hdr->next_free_page_no
    // 2. file_hdr_.first_free_page_no
    // 【核心修正】开始：持久化文件头的修改
    // 1. 获取文件头页（Page 0）
    Page* header_page = buffer_pool_manager_->fetch_page({fd_, RM_FILE_HDR_PAGE});
     if (header_page == nullptr) {
        throw InternalError("Failed to fetch header page in release_page_handle");
    }

    // 2. 更新内存中的文件头副本
    page_handle.page_hdr->next_free_page_no = file_hdr_.first_free_page_no;
    file_hdr_.first_free_page_no = page_handle.page->get_page_id().page_no;

    // 3. 将更新后的内存副本写回缓冲池中的头页面
    memcpy(header_page->get_data(), &file_hdr_, sizeof(RmFileHdr));

    // 在 memcpy 更新完 header_page 的数据之后
    if (context != nullptr && context->txn_ != nullptr) {
        context->txn_->get_dirty_pages()->insert({fd_, RM_FILE_HDR_PAGE});
    }

    // 4. 将头页面标记为脏页，并 unpin
    buffer_pool_manager_->unpin_page({fd_, RM_FILE_HDR_PAGE}, true);

    // 立即将更新后的头页面刷回磁盘
    buffer_pool_manager_->flush_page({fd_, RM_FILE_HDR_PAGE});
    // 【核心修正】结束
}