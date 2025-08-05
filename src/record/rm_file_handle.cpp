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
 * @return {unique_ptr<RmRecord>} rid对应的记录对象指针
 */
std::unique_ptr<RmRecord> RmFileHandle::get_record(const Rid& rid, Context* context) const {
    // Todo:
    // 1. 获取指定记录所在的page handle
    // 2. 初始化一个指向RmRecord的指针（赋值其内部的data和size）
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);
    auto current_record = std::make_unique<RmRecord>(page_handle.file_hdr->record_size, page_handle.get_slot(rid.slot_no));

    if (context && context->txn_ && context->txn_mgr_ &&
        context->txn_mgr_->get_concurrency_mode() == ConcurrencyMode::MVCC) {
        auto visible_record = context->txn_mgr_->GetVisibleVersion(context->txn_, rid, *current_record);
        if (visible_record.has_value()) {
            return std::make_unique<RmRecord>(visible_record.value());
        } else {
            // 记录对当前事务不可见（已被删除）
            return nullptr;
        }
    }

    return current_record;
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

    Rid new_rid{page_handle.page->get_page_id().page_no, slot_no};

    if (context && context->txn_ && context->txn_mgr_ &&
        context->txn_mgr_->get_concurrency_mode() == ConcurrencyMode::MVCC) {
        if (context->txn_mgr_->CheckWriteConflict(context->txn_, new_rid)) {
            throw TransactionAbortException(context->txn_->get_transaction_id(), AbortReason::UPGRADE_CONFLICT);
        }
        RmRecord empty_record;
        empty_record.size = 0;
        empty_record.data = nullptr;
        context->txn_mgr_->CreateUndoLog(context->txn_, new_rid, empty_record, WType::INSERT_TUPLE);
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
    if (context->txn_->get_txn_mode() == false) {
        bool is_physical_delete = (context != nullptr && context->force_physical_delete_) ||
                                  (context != nullptr && context->txn_mgr_ && context->txn_mgr_->get_concurrency_mode() != ConcurrencyMode::MVCC) ||
                                  (context != nullptr && context->is_rollback_);

        if (!is_physical_delete && context && context->txn_ && !context->is_rollback_) {
            if (context->txn_mgr_->CheckWriteConflict(context->txn_, rid)) {
                throw TransactionAbortException(context->txn_->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
            }

            RmPageHandle page_handle = fetch_page_handle(rid.page_no);
            char* slot = page_handle.get_slot(rid.slot_no);
            if (slot == nullptr || !Bitmap::is_set(page_handle.bitmap, rid.slot_no)) {
                return;
            }
            RmRecord current_record(file_hdr_.record_size, slot);
            context->txn_mgr_->CreateUndoLog(context->txn_, rid, current_record, WType::DELETE_TUPLE);

            // MVCC模式下的逻辑删除：只创建undo log，不修改bitmap和记录数量
            // 记录的可见性通过GetVisibleVersion方法来判断
        }
        RmPageHandle page_handle = fetch_page_handle(rid.page_no);
        bool should_release = page_handle.page_hdr->num_records == page_handle.file_hdr->num_records_per_page;

        Bitmap::reset(page_handle.bitmap, rid.slot_no);
        page_handle.page_hdr->num_records--;

        if (should_release) release_page_handle(page_handle);
    } else {
        bool is_physical_delete = (context != nullptr && context->force_physical_delete_) ||
                                  (context != nullptr && context->txn_mgr_ && context->txn_mgr_->get_concurrency_mode() != ConcurrencyMode::MVCC) ||
                                  (context != nullptr && context->is_rollback_);

        if (!is_physical_delete && context && context->txn_ && !context->is_rollback_) {
            if (context->txn_mgr_->CheckWriteConflict(context->txn_, rid)) {
                throw TransactionAbortException(context->txn_->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
            }

            RmPageHandle page_handle = fetch_page_handle(rid.page_no);
            char* slot = page_handle.get_slot(rid.slot_no);
            if (slot == nullptr || !Bitmap::is_set(page_handle.bitmap, rid.slot_no)) {
                return;
            }
            RmRecord current_record(file_hdr_.record_size, slot);
            context->txn_mgr_->CreateUndoLog(context->txn_, rid, current_record, WType::DELETE_TUPLE);

            // MVCC模式下的逻辑删除：只创建undo log，不修改bitmap和记录数量
            // 记录的可见性通过GetVisibleVersion方法来判断

            return;
        }
        RmPageHandle page_handle = fetch_page_handle(rid.page_no);
        // 检查记录位图，如果记录不存在，直接返回
        if (!Bitmap::is_set(page_handle.bitmap, rid.slot_no)) {
            return;
        }

        bool should_release = page_handle.page_hdr->num_records == page_handle.file_hdr->num_records_per_page;

        Bitmap::reset(page_handle.bitmap, rid.slot_no);
        page_handle.page_hdr->num_records--;

        if (should_release) release_page_handle(page_handle);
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

    if (context && context->txn_ && context->txn_mgr_ && !context->is_rollback_ &&
        context->txn_mgr_->get_concurrency_mode() == ConcurrencyMode::MVCC) {
        if (context->txn_mgr_->CheckWriteConflict(context->txn_, rid)) {
            throw TransactionAbortException(context->txn_->get_transaction_id(), AbortReason::DEADLOCK_PREVENTION);
        }

        if (!context->is_rollback_) {
            auto version_link = context->txn_mgr_->GetVersionLink(rid);
            bool need_create_undo = true;

            if (version_link.has_value() && version_link->prev_.IsValid() &&
                version_link->prev_.prev_txn_ == context->txn_->get_transaction_id()) {
                need_create_undo = false;
            }

            if (need_create_undo) {
                RmPageHandle page_handle = fetch_page_handle(rid.page_no);
                char* slot = page_handle.get_slot(rid.slot_no);
                RmRecord current_record(file_hdr_.record_size, slot);
                context->txn_mgr_->CreateUndoLog(context->txn_, rid, current_record, WType::UPDATE_TUPLE);
            }
        }
    }

    RmPageHandle page_handle = fetch_page_handle(rid.page_no);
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
        throw OutOfBufferError();  // 或者其他合适的错误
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
RmPageHandle RmFileHandle::create_new_page_handle() {
    // Todo:
    // 1.使用缓冲池来创建一个新page
    // 2.更新page handle中的相关信息
    // 3.更新file_hdr_

    // return RmPageHandle(&file_hdr_, nullptr);

    PageId page_id;
    page_id.fd = fd_;
    Page* page = buffer_pool_manager_->new_page(&page_id);

    // ======================修改======================
    if (page == nullptr) {
        throw OutOfBufferError();
    }
    // 将 buffer_pool_manager_ 传递给 RmPageHandle
    RmPageHandle page_handle(&file_hdr_, page, buffer_pool_manager_);
    // ===============================================

    // RmPageHandle page_handle(&file_hdr_, page);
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

    // return RmPageHandle(&file_hdr_, nullptr);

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