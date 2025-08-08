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
    // Todo:
    // 1. 获取指定记录所在的page handle
    // 2. 初始化一个指向RmRecord的指针（赋值其内部的data和size）
    
    // MV2PL模式下使用快照隔离，读操作不需要获取锁
    // 通过版本可见性判断来实现无锁读取
    
    RmPageHandle page_handle = fetch_page_handle(rid.page_no);
    
    // 使用MV2PL进行版本控制读取
    if (context && context->txn_ && context->txn_mgr_) {
        auto version_link = context->txn_mgr_->GetVersionLink(rid);
        timestamp_t start_ts = context->txn_->get_start_ts();
        
        if (version_link.has_value()) {
            // 首先检查版本链是否正在进行中（in_progress_为true）
            // 如果版本链正在进行中，说明有其他事务正在修改这个记录
            // 在快照隔离中，正在进行中的事务对其他事务不可见
            if (version_link->in_progress_) {
                // 如果版本链正在进行中，检查是否是当前事务的修改
                if (version_link->prev_.IsValid()) {
                    auto undo_log = context->txn_mgr_->GetUndoLogOptional(version_link->prev_);
                    if (undo_log.has_value() && version_link->prev_.prev_txn_ == context->txn_->get_transaction_id()) {
                        // 这是当前事务的修改，可以看到
                        if (undo_log->is_deleted_) {
                            return nullptr;  // 记录被当前事务删除
                        }
                        // 对于当前事务的修改，返回当前记录（页面上的最新版本）
                        return std::make_unique<RmRecord>(page_handle.file_hdr->record_size, page_handle.get_slot(rid.slot_no));
                    }
                }
                
                // 如果不是当前事务的修改，且版本链正在进行中，说明有其他事务正在修改
                // 在快照隔离中，未提交的事务修改对其他事务不可见
                // 需要跳过正在进行中的版本，从更早的版本开始查找
                // 直接跳过当前正在进行的版本，从版本链的前一个版本开始遍历
            }
            
            // 遍历版本链，寻找对当前事务可见的版本
            auto current_link = version_link->prev_;
            
            // 如果版本链正在进行中且不是当前事务的修改，需要跳过当前版本
            if (version_link->in_progress_ && current_link.IsValid()) {
                auto undo_log = context->txn_mgr_->GetUndoLogOptional(current_link);
                if (undo_log.has_value() && current_link.prev_txn_ != context->txn_->get_transaction_id()) {
                    // 跳过正在进行中的版本，从更早的版本开始
                    current_link = undo_log->prev_version_;
                }
            }
            
            while (current_link.IsValid()) {
                auto undo_log = context->txn_mgr_->GetUndoLogOptional(current_link);
                if (!undo_log.has_value()) {
                    break;
                }
                
                txn_id_t version_txn_id = current_link.prev_txn_;
                
                // 如果是当前事务的修改，直接可见
                if (version_txn_id == context->txn_->get_transaction_id()) {
                    if (undo_log->is_deleted_) {
                        return nullptr;  // 记录被当前事务删除
                    }
                    // 对于当前事务的修改，返回当前记录（页面上的最新版本）
                    return std::make_unique<RmRecord>(page_handle.file_hdr->record_size, page_handle.get_slot(rid.slot_no));
                }
                
                // 检查其他事务的版本可见性
                // 获取创建此版本的事务
                Transaction* version_txn = context->txn_mgr_->get_transaction(current_link.prev_txn_);
                if (version_txn != nullptr) {
                    // 快照隔离：只能看到在当前事务开始时刻已经提交的事务的修改
                    // 真正的快照隔离语义：事务只能看到在自己开始时刻已经提交的事务
                    // 修复：确保版本事务在当前事务开始前就已经开始，并且已经提交
                    // 这样可以避免看到在当前事务开始后才提交的事务的修改
                    // 明确处理未提交事务：未提交的事务（包括正在进行中的事务）对其他事务不可见
                    if (version_txn->get_state() == TransactionState::COMMITTED && 
                        undo_log->ts_ != INVALID_TS && undo_log->ts_ < start_ts &&
                        version_txn->get_start_ts() < start_ts) {
                        if (undo_log->is_deleted_) {
                            return nullptr;  // 记录被删除
                        }
                        
                        // 对于已提交的可见版本，需要根据操作类型返回相应的记录
                        // 检查是否有前一个版本
                        if (undo_log->prev_version_.IsValid()) {
                            // 这是更新或删除操作
                            // 对于已提交的update操作，返回页面上的新记录（更新后的记录）
                            // 这样其他事务可以看到已提交的update变化
                            return std::make_unique<RmRecord>(page_handle.file_hdr->record_size, page_handle.get_slot(rid.slot_no));
                        } else {
                            // 这是插入操作（没有前一个版本），tuple_test_保存的是插入的记录
                            if (undo_log->tuple_test_ != nullptr) {
                                return std::make_unique<RmRecord>(*undo_log->tuple_test_);
                            } else {
                                // 如果没有保存记录数据，返回当前记录
                                return std::make_unique<RmRecord>(page_handle.file_hdr->record_size, page_handle.get_slot(rid.slot_no));
                            }
                        }
                    } else {
                        // 对于未提交的事务或不满足可见性条件的事务，该版本不可见
                        // 在快照隔离中，只有在当前事务开始前已经提交的事务才可见
                        // 继续查找更早的版本
                    }
                    // 如果事务未提交或提交时间戳大于等于当前事务开始时间，版本不可见，继续查找
                } else {
                    // 如果找不到事务信息，可能事务已经被清理，跳过这个版本
                }
                
                // 继续查找更早的版本
                current_link = undo_log->prev_version_;
            }
            
            // 没有找到可见版本
            // 检查记录是否真的存在（slot是否被使用）
            if (!Bitmap::is_set(page_handle.bitmap, rid.slot_no)) {
                return nullptr;  // 记录不存在
            }
            
            // 如果记录存在但没有可见版本，说明这个记录是由其他未提交事务插入的
            // 在快照隔离中，未提交事务的插入对当前事务不可见
            return nullptr;
        }
        
        // 没有版本链的情况
        // 在MV2PL模式下，如果没有版本链，需要检查记录是否存在
        if (!Bitmap::is_set(page_handle.bitmap, rid.slot_no)) {
            return nullptr;  // 记录不存在
        }
        
        // 对于没有版本链但记录存在的情况，可能是：
        // 1. 系统初始化时的记录（应该对所有事务可见）
        // 2. 其他未提交事务插入的记录（应该不可见）
        // 在严格的快照隔离中，为了保证一致性，没有版本链的记录对当前事务不可见
        // 这样可以避免看到其他事务未提交的插入操作
        return nullptr;
    }
    
    // 非MVCC模式，直接返回当前版本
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
        undo_log.tuple_test_ = new RmRecord(file_hdr_.record_size, buf); // 保存插入的记录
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
        undo_log.tuple_test_ = new RmRecord(file_hdr_.record_size, slot);
        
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
        undo_log.tuple_test_ = new RmRecord(file_hdr_.record_size, slot);
        
        // 设置修改字段标记（简化实现：标记所有字段都被修改）
        undo_log.modified_fields_.resize(file_hdr_.record_size, true);
        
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