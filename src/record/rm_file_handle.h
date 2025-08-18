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
 * @file rm_file_handle.h
 * @brief 记录文件句柄头文件
 * @description: 定义了记录文件句柄和页面句柄类
 */

#pragma once

#include <assert.h>

#include <memory>

#include "bitmap.h"
#include "common/context.h"
#include "rm_defs.h"
#include "storage/buffer_pool_manager.h"

class RmManager;

/**
 * @class RmPageHandle
 * @brief 记录页面句柄
 * @description: 对表数据文件中的页面进行封装
 */
class RmPageHandle {
   public:
    const RmFileHdr *file_hdr;          ///< 文件头指针
    Page *page;                         ///< 页面指针
    RmPageHdr *page_hdr;               ///< 页面头指针
    char *bitmap;                       ///< 位图指针
    char *slots;                        ///< 槽位指针
    BufferPoolManager *buffer_pool_manager_;  ///< 缓冲池管理器

   public:
    /**
     * @brief 构造函数
     * @param fhdr 文件头指针
     * @param page 页面指针
     * @param bpm 缓冲池管理器指针
     */
    RmPageHandle(const RmFileHdr *fhdr, Page *page, BufferPoolManager *bpm)
        : file_hdr(fhdr), page(page), buffer_pool_manager_(bpm) {
        if (page != nullptr) {
            page_hdr = reinterpret_cast<RmPageHdr *>(page->get_data() + page->OFFSET_PAGE_HDR);
            bitmap = page->get_data() + sizeof(RmPageHdr) + page->OFFSET_PAGE_HDR;
            slots = bitmap + file_hdr->bitmap_size;
        }
    }

    /**
     * @brief 获取指定槽位的指针
     * @param slot_no 槽位号
     * @return 槽位指针
     * @note RmPageHandle不再自动unpin页面，需要手动管理页面的pin/unpin
     */
    char *get_slot(int slot_no) const {
        return slots + slot_no * file_hdr->record_size;
    }
};
// ===============================================

/* 对表数据文件中的页面进行封装 */
// struct RmPageHandle {
//     const RmFileHdr *file_hdr;  // 当前页面所在文件的文件头指针
//     Page *page;                 // 页面的实际数据，包括页面存储的数据、元信息等
//     RmPageHdr *page_hdr;        // page->data的第一部分，存储页面元信息，指针指向首地址，长度为sizeof(RmPageHdr)
//     char *bitmap;               // page->data的第二部分，存储页面的bitmap，指针指向首地址，长度为file_hdr->bitmap_size
//     char *slots;                // page->data的第三部分，存储表的记录，指针指向首地址，每个slot的长度为file_hdr->record_size

//     RmPageHandle(const RmFileHdr *fhdr_, Page *page_) : file_hdr(fhdr_), page(page_) {
//         page_hdr = reinterpret_cast<RmPageHdr *>(page->get_data() + page->OFFSET_PAGE_HDR);
//         bitmap = page->get_data() + sizeof(RmPageHdr) + page->OFFSET_PAGE_HDR;
//         slots = bitmap + file_hdr->bitmap_size;
//     }

//     // 返回指定slot_no的slot存储收地址
//     char* get_slot(int slot_no) const {
//         return slots + slot_no * file_hdr->record_size;  // slots的首地址 + slot个数 * 每个slot的大小(每个record的大小)
//     }
// };

/**
 * @class RmFileHandle
 * @brief 记录文件句柄
 * @description: 每个RmFileHandle对应一个表的数据文件，里面有多个page，每个page的数据封装在RmPageHandle中
 */
class RmFileHandle {
    friend class RmScan;
    friend class RmManager;

   private:
    DiskManager *disk_manager_;           ///< 磁盘管理器
    BufferPoolManager *buffer_pool_manager_;  ///< 缓冲池管理器
    int fd_;                             ///< 打开文件后产生的文件句柄
    RmFileHdr file_hdr_;                 ///< 文件头，维护当前表文件的元数据

   public:
    /**
     * @brief 构造函数
     * @param disk_manager 磁盘管理器指针
     * @param buffer_pool_manager 缓冲池管理器指针
     * @param fd 文件描述符
     */
    RmFileHandle(DiskManager *disk_manager, BufferPoolManager *buffer_pool_manager, int fd)
        : disk_manager_(disk_manager), buffer_pool_manager_(buffer_pool_manager), fd_(fd) {
        // 注意：这里从磁盘中读出文件描述符为fd的文件的file_hdr，读到内存中
        // 这里实际就是初始化file_hdr，只不过是从磁盘中读出进行初始化
        // init file_hdr_
        disk_manager_->read_page(fd, RM_FILE_HDR_PAGE, (char *)&file_hdr_, sizeof(file_hdr_));
        // disk_manager管理的fd对应的文件中，设置从file_hdr_.num_pages开始分配page_no
        disk_manager_->set_fd2pageno(fd, file_hdr_.num_pages);
    }

    /**
     * @brief 获取文件头
     * @return 文件头结构
     */
    RmFileHdr get_file_hdr() {
        return file_hdr_;
    }
    
    /**
     * @brief 获取文件描述符
     * @return 文件描述符
     */
    int GetFd() {
        return fd_;
    }

    /**
     * @brief 判断指定位置上是否已经存在一条记录
     * @param rid 记录标识符
     * @return 是否存在记录
     * @description: 通过Bitmap来判断
     */
    bool is_record(const Rid &rid) const {
        RmPageHandle page_handle = fetch_page_handle(rid.page_no);
        bool result = Bitmap::is_set(page_handle.bitmap, rid.slot_no);  // page的slot_no位置上是否有record

        // 手动unpin页面（只读操作）
        buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);

        return result;
    }

    /**
     * @brief 获取指定位置的记录
     * @param rid 记录标识符
     * @param context 上下文
     * @return 记录指针
     */
    std::unique_ptr<RmRecord> get_record(const Rid &rid, Context *context) const;

    /**
     * @brief 插入记录
     * @param buf 记录数据缓冲区
     * @param context 上下文
     * @return 插入记录的标识符
     */
    Rid insert_record(char *buf, Context *context);

    /**
     * @brief 在指定位置插入记录
     * @param rid 记录标识符
     * @param buf 记录数据缓冲区
     */
    void insert_record(const Rid &rid, char *buf);

    /**
     * @brief 删除记录
     * @param rid 记录标识符
     * @param context 上下文
     */
    void delete_record(const Rid &rid, Context *context);

    /**
     * @brief 更新记录
     * @param rid 记录标识符
     * @param buf 新的记录数据缓冲区
     * @param context 上下文
     */
    void update_record(const Rid &rid, char *buf, Context *context);

    /**
     * @brief 创建新的页面句柄
     * @return 页面句柄
     */
    RmPageHandle create_new_page_handle();

    /**
     * @brief 获取指定页面的页面句柄
     * @param page_no 页面号
     * @return 页面句柄
     */
    RmPageHandle fetch_page_handle(int page_no) const;

   private:
    /**
     * @brief 创建页面句柄
     * @return 页面句柄
     */
    RmPageHandle create_page_handle();

    /**
     * @brief 释放页面句柄
     * @param page_handle 页面句柄引用
     */
    void release_page_handle(RmPageHandle &page_handle);
};