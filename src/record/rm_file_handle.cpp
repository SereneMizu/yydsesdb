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
#include "transaction/transaction_manager.h"

/**
 * @description: 获取当前表中记录号为rid的记录
 * @param {Rid&} rid 记录号，指定记录的位置
 * @param {Context*} context
 * @return {unique_ptr<RmRecord>} rid对应的记录对象
 */
std::unique_ptr<RmRecord> RmFileHandle::get_record(const Rid& rid, Context* context) const {
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);

    // Non-MVCC mode
    if (context == nullptr || context->txn_ == nullptr || context->txn_mgr_ == nullptr ||
        context->txn_mgr_->get_concurrency_mode() != ConcurrencyMode::MV2PL) {
        return is_record(rid) ? std::make_unique<RmRecord>(page_handle.file_hdr->record_size, page_handle.get_slot(rid.slot_no)) : nullptr;
    }

    Transaction* txn = context->txn_;
    timestamp_t start_ts = txn->get_start_ts();
    auto version_link_opt = context->txn_mgr_->GetVersionLink(rid);

    // Case 1: No version history for this record (base record).
    if (!version_link_opt.has_value() || !version_link_opt->prev_.IsValid()) {
        return is_record(rid) ? std::make_unique<RmRecord>(page_handle.file_hdr->record_size, page_handle.get_slot(rid.slot_no)) : nullptr;
    }

    // Case 2: Traverse the version chain.
    UndoLink current_link = version_link_opt->prev_;
    while (current_link.IsValid()) {
        auto undo_log_opt = context->txn_mgr_->GetUndoLogOptional(current_link);
        if (!undo_log_opt.has_value()) {
            return nullptr; // Corrupted data
        }
        auto& undo_log = undo_log_opt.value();

        Transaction* version_txn = context->txn_mgr_->get_transaction(current_link.prev_txn_);
        
        bool is_visible = false;
        if (version_txn != nullptr) {
            if (version_txn->get_transaction_id() == txn->get_transaction_id() ||
                (version_txn->get_state() == TransactionState::COMMITTED && version_txn->get_commit_ts() < start_ts)) {
                is_visible = true;
            }
        }

        if (!is_visible) {
            // Found the first invisible version. The state we need is the one *before* this change.
            if (undo_log.old_record_ != nullptr) {
                // This was an UPDATE or DELETE. The state before is the old record.
                return std::make_unique<RmRecord>(*undo_log.old_record_);
            } else {
                // This was an INSERT. The state before an invisible insert is "doesn't exist".
                return nullptr;
            }
        }
        
        // This version is visible. Continue to the next older one.
        current_link = undo_log.prev_version_;
    }

    // If we get here, all versions in the chain are visible.
    // So the state on the page is the one we should see.
    // But we must check if the latest visible version was a delete.
    auto head_undo_log_opt = context->txn_mgr_->GetUndoLogOptional(version_link_opt->prev_);
    if (head_undo_log_opt.has_value() && head_undo_log_opt.value().is_deleted_) {
        return nullptr; // The latest visible version was a delete.
    }

    // Otherwise, the latest visible version is an insert/update, data is on the page.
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
    // 注意考虑插入一条记录后页面已满的情况，需要调用release_page_handle()
    // 5. 对于MVCC模式，需要创建版本链
    
    RmPageHandle page_handle = create_page_handle();
    int slot_no = Bitmap::first_bit(0, page_handle.bitmap, file_hdr_.num_records_per_page);
    char* slot = page_handle.get_slot(slot_no);
    memcpy(slot, buf, file_hdr_.record_size);
    Bitmap::set(page_handle.bitmap, slot_no);
    page_handle.page_hdr->num_records++;
    if (page_handle.page_hdr->num_records == page_handle.file_hdr->num_records_per_page) {
        // 满了
        file_hdr_.first_free_page_no = page_handle.page_hdr->next_free_page_no;
    }
    
    Rid new_rid = {page_handle.page->get_page_id().page_no, slot_no};
    
    // MV2PL模式下需要获取排他锁
    if (context && context->txn_ && context->txn_mgr_ && 
        context->txn_mgr_->get_concurrency_mode() == ConcurrencyMode::MV2PL) {
        if (!context->lock_mgr_->lock_exclusive_on_record(context->txn_, new_rid, fd_)) {
            // 获取锁失败，需要回滚插入操作
            // Bitmap::reset(page_handle.bitmap, slot_no);
            // page_handle.page_hdr->num_records--;
            throw TransactionAbortException(context->txn_->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
        }
    }
    
    // 为新插入的记录创建版本链
    if (context && context->txn_ && context->txn_mgr_) {
        // 创建插入记录的撤销日志
        UndoLog undo_log;
        undo_log.is_deleted_ = false;
        undo_log.ts_ = INVALID_TS; // 插入操作的时间戳在提交时设置
        undo_log.old_record_ = new RmRecord(file_hdr_.record_size, buf); // 保存插入的记录
        undo_log.prev_version_ = UndoLink{}; // 新插入的记录没有前一个版本
        
        // 添加撤销日志到事务中
        UndoLink new_undo_link = context->txn_->AppendUndoLog(std::move(undo_log));
        
        // 创建版本链
        VersionUndoLink new_version_link;
        new_version_link.prev_ = new_undo_link;
        new_version_link.in_progress_ = true;
        
        context->txn_mgr_->UpdateVersionLink(new_rid, new_version_link);
    }
    
    return new_rid;
}

/**
 * @description: 在当前表中的指定位置插入一条记录
 * @param {Rid&} rid 要插入记录的位置
 * @param {char*} buf 要插入记录的数据
 */
void RmFileHandle::insert_record(const Rid& rid, char* buf) {
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);
    char* slot = page_handle.get_slot(rid.slot_no);
    memcpy(slot, buf, file_hdr_.record_size);
    Bitmap::set(page_handle.bitmap, rid.slot_no);
    page_handle.page_hdr->num_records++;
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
    // 3. 对于MVCC模式，需要创建删除标记的撤销日志
    
    // MV2PL模式下需要获取排他锁
    if (context && context->txn_ && context->txn_mgr_ && 
        context->txn_mgr_->get_concurrency_mode() == ConcurrencyMode::MV2PL) {
        if (!context->lock_mgr_->lock_exclusive_on_record(context->txn_, rid, fd_)) {
            throw TransactionAbortException(context->txn_->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
        }
    }
    
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);
    
    // 创建删除标记的撤销日志
    if (context && context->txn_ && context->txn_mgr_) {
        // 创建删除标记的撤销日志
        UndoLog undo_log;
        undo_log.is_deleted_ = true;
        undo_log.ts_ = INVALID_TS; // 删除操作的时间戳在提交时设置
        
        // 保存被删除的记录
        char* slot = page_handle.get_slot(rid.slot_no);
        undo_log.old_record_ = new RmRecord(file_hdr_.record_size, slot);
        
        // 获取当前版本链
        auto current_version_link = context->txn_mgr_->GetVersionLink(rid);
        if (current_version_link.has_value()) {
            undo_log.prev_version_ = current_version_link->prev_;
        }
        
        // 添加撤销日志到事务中
        UndoLink new_undo_link = context->txn_->AppendUndoLog(std::move(undo_log));
        
        // 更新版本链
        VersionUndoLink new_version_link;
        new_version_link.prev_ = new_undo_link;
        new_version_link.in_progress_ = true;
        
        context->txn_mgr_->UpdateVersionLink(rid, new_version_link);
        
        // 对于MV2PL，不立即删除记录，只是标记为删除
        // 其他事务仍能通过版本链看到删除前的快照
        return;
    }
    
    bool should_release = page_handle.page_hdr->num_records == page_handle.file_hdr->num_records_per_page;
    Bitmap::reset(page_handle.bitmap, rid.slot_no);
    page_handle.page_hdr->num_records--;
    if (should_release) {
        release_page_handle(page_handle);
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
    // 3. 对于MVCC模式，需要创建撤销日志和版本链
    
    // MV2PL模式下需要获取排他锁
    if (context && context->txn_ && context->txn_mgr_ && 
        context->txn_mgr_->get_concurrency_mode() == ConcurrencyMode::MV2PL) {
        if (!context->lock_mgr_->lock_exclusive_on_record(context->txn_, rid, fd_)) {
            throw TransactionAbortException(context->txn_->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
        }
    }
    
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);
    char* slot = page_handle.get_slot(rid.slot_no);
    
    // 创建撤销日志和版本链
    if (context && context->txn_ && context->txn_mgr_) {
        // 创建撤销日志
        UndoLog undo_log;
        undo_log.is_deleted_ = false;
        undo_log.ts_ = INVALID_TS; // 更新操作的时间戳在提交时设置
        
        // 保存旧记录
        undo_log.old_record_ = new RmRecord(file_hdr_.record_size, slot);
        
        // 设置修改字段标记（简化实现：标记所有字段都被修改）
        // undo_log.modified_fields_.resize(file_hdr_.record_size, true);
        
        // 获取当前版本链
        auto current_version_link = context->txn_mgr_->GetVersionLink(rid);
        if (current_version_link.has_value()) {
            undo_log.prev_version_ = current_version_link->prev_;
        }
        
        // 添加撤销日志到事务中
        UndoLink new_undo_link = context->txn_->AppendUndoLog(std::move(undo_log));
        
        // 更新版本链
        VersionUndoLink new_version_link;
        new_version_link.prev_ = new_undo_link;
        new_version_link.in_progress_ = true;
        
        context->txn_mgr_->UpdateVersionLink(rid, new_version_link);
    }
    
    // 执行实际的更新操作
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

    if (page_no == INVALID_PAGE_ID) {
        throw PageNotExistError("table_name", page_no);
    }
    PageId page_id = {fd_, page_no};
    Page* page = buffer_pool_manager_->fetch_page(page_id);

    if (page == nullptr) {
        throw OutOfBufferError();
    }
    // 将 buffer_pool_manager_ 传递给 RmPageHandle
    return RmPageHandle(&file_hdr_, page, buffer_pool_manager_);
}

/**
 * @description: 创建一个新的page handle
 * @return {RmPageHandle} 新的PageHandle
 */
RmPageHandle RmFileHandle::create_new_page_handle() {
    // Todo:
    // 1.使用缓冲池来创建一个新page
    // 2.更新page handle中的相关信息
    // 3.更新file_hdr_

    PageId page_id;
    page_id.fd = fd_;
    Page* page = buffer_pool_manager_->new_page(&page_id);

    if (page == nullptr) {
        throw OutOfBufferError();
    }
    // 将 buffer_pool_manager_ 传递给 RmPageHandle
    RmPageHandle page_handle(&file_hdr_, page, buffer_pool_manager_);

    page_handle.page_hdr->num_records = 0;
    page_handle.page_hdr->next_free_page_no = file_hdr_.first_free_page_no;
    file_hdr_.num_pages++;
    file_hdr_.first_free_page_no = page->get_page_id().page_no;
    return page_handle;
}

/**
 * @brief 创建或获取一个空闲的page handle
 *
 * @return RmPageHandle 返回生成的空闲page handle
 * @note pin the page, remember to unpin it outside!
 */
RmPageHandle RmFileHandle::create_page_handle() {
    // Todo:
    // 1. 判断file_hdr_中是否还有空闲页
    //     1.1 没有空闲页：使用缓冲池来创建一个新page；可直接调用create_new_page_handle()
    //     1.2 有空闲页：直接获取第一个空闲页
    // 2. 生成page handle并返回给上层

    if (file_hdr_.first_free_page_no != RM_NO_PAGE) {
        return fetch_page_handle(file_hdr_.first_free_page_no);
    } else {
        return create_new_page_handle();
    }
}

/**
 * @description: 当一个页面从没有空闲空间的状态变为有空闲空间状态时，更新文件头和页头中空闲页面相关的元数据
 */
void RmFileHandle::release_page_handle(RmPageHandle& page_handle) {
    // Todo:
    // 当page从已满变成未满，考虑如何更新：
    // 1. page_handle.page_hdr->next_free_page_no
    // 2. file_hdr_.first_free_page_no
    page_handle.page_hdr->next_free_page_no = file_hdr_.first_free_page_no;
    file_hdr_.first_free_page_no = page_handle.page->get_page_id().page_no;
}