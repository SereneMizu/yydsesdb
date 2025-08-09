/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "ix_scan.h"

/**
 * @brief 遍历到下一个索引项，支持MVCC并发控制
 * 如果有事务，使用支持MVCC的页面获取方法
 */
void IxScan::next() {
    assert(!is_end());
    
    IxNodeHandle *node = nullptr;
    if (transaction_ != nullptr) {
        // 使用支持MVCC的方法获取页面，加读锁
        node = ih_->fetch_node_with_latch(iid_.page_no, LatchMode::SHARED, transaction_);
    } else {
        // 向后兼容，使用原有方法
        node = ih_->fetch_node(iid_.page_no);
    }
    
    assert(node->is_leaf_page());
    assert(iid_.slot_no < node->get_size());
    
    // increment slot no
    iid_.slot_no++;
    if (iid_.page_no != ih_->file_hdr_->last_leaf_ && iid_.slot_no == node->get_size()) {
        // go to next leaf
        iid_.slot_no = 0;
        iid_.page_no = node->get_next_leaf();
    }
    
    if (transaction_ != nullptr) {
        // 使用安全的释放方法
        ih_->safe_release_node_handle(*node, transaction_);
    } else {
        // 向后兼容，使用原有方法
        ih_->buffer_pool_manager_->unpin_page(node->get_page_id(), false);
        delete node;  // 释放IxNodeHandle对象
    }
}

Rid IxScan::rid() const {
    return ih_->get_rid(iid_);
}