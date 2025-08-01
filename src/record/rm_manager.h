/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#pragma once

#include <assert.h>

#include "bitmap.h"
#include "rm_defs.h"
#include "rm_file_handle.h"

/* 记录管理器，用于管理表的数据文件，进行文件的创建、打开、删除、关闭 */
class RmManager {
   private:
    DiskManager *disk_manager_;
    BufferPoolManager *buffer_pool_manager_;

   public:
    RmManager(DiskManager *disk_manager, BufferPoolManager *buffer_pool_manager)
        : disk_manager_(disk_manager), buffer_pool_manager_(buffer_pool_manager) {}

    /**
     * @description: 创建表的数据文件并初始化相关信息
     * @param {string&} filename 要创建的文件名称
     * @param {int} record_size 表中记录的大小
     */ 
    void create_file(const std::string& filename, int record_size) {
        if (record_size < 1 || record_size > RM_MAX_RECORD_SIZE) {
            throw InvalidRecordSizeError(record_size);
        }
        disk_manager_->create_file(filename);
        int fd = disk_manager_->open_file(filename);

        // 【核心修正 A.1】创建一个临时的页大小的缓冲区
        char header_buf[PAGE_SIZE] = {};

        // 初始化file header
        // RmFileHdr file_hdr{};
        // file_hdr.record_size = record_size;
        // file_hdr.num_pages = 1;
        // file_hdr.first_free_page_no = RM_NO_PAGE;
        // // We have: sizeof(hdr) + (n + 7) / 8 + n * record_size <= PAGE_SIZE
        // file_hdr.num_records_per_page =
        //     (BITMAP_WIDTH * (PAGE_SIZE - 1 - (int)sizeof(RmFileHdr)) + 1) / (1 + record_size * BITMAP_WIDTH);
        // file_hdr.bitmap_size = (file_hdr.num_records_per_page + BITMAP_WIDTH - 1) / BITMAP_WIDTH;

        // 初始化file header
        RmFileHdr* file_hdr = reinterpret_cast<RmFileHdr*>(header_buf);
        file_hdr->record_size = record_size;
        file_hdr->num_pages = 1; // 文件头本身是第0页, 所以初始页数是1
        file_hdr->first_free_page_no = RM_NO_PAGE;
        file_hdr->num_records_per_page =
            (BITMAP_WIDTH * (PAGE_SIZE - sizeof(RmPageHdr))) / (1 + record_size * BITMAP_WIDTH);
        file_hdr->bitmap_size = (file_hdr->num_records_per_page + 7) / 8;
        
        // 将file header写入磁盘文件（名为file name，文件描述符为fd）中的第0页
        // head page直接写入磁盘，没有经过缓冲区的NewPage，那么也就不需要FlushPage
        // disk_manager_->write_page(fd, RM_FILE_HDR_PAGE, (char *)&file_hdr, sizeof(file_hdr));
        // disk_manager_->close_file(fd);

        // 【核心修正 A.2】写入一个完整的页面
        disk_manager_->write_page(fd, RM_FILE_HDR_PAGE, header_buf, PAGE_SIZE);
        
        disk_manager_->close_file(fd);
    }

    /**
     * @description: 删除表的数据文件
     * @param {string&} filename 要删除的文件名称
     */    
    void destroy_file(const std::string& filename) { disk_manager_->destroy_file(filename); }

    // 注意这里打开文件，创建并返回了record file handle的指针
    /**
     * @description: 打开表的数据文件，并返回文件句柄
     * @param {string&} filename 要打开的文件名称
     * @return {unique_ptr<RmFileHandle>} 文件句柄的指针
     */
    std::unique_ptr<RmFileHandle> open_file(const std::string& filename) {
        int fd = disk_manager_->open_file(filename);

        // 【核心修正 B】在打开文件后，立即读取文件头来初始化页面分配器
        // 1. 创建一个临时的 RmFileHandle 来读取文件头
        auto file_handle = std::make_unique<RmFileHandle>(disk_manager_, buffer_pool_manager_, fd);
        // 2. RmFileHandle 的构造函数会自动读取文件头并调用 set_fd2pageno
        //    现在我们可以返回这个已经正确初始化的 file_handle
        return file_handle;

        // return std::make_unique<RmFileHandle>(disk_manager_, buffer_pool_manager_, fd);
    }
    /**
     * @description: 关闭表的数据文件
     * @param {RmFileHandle*} file_handle 要关闭文件的句柄
     */
    void close_file(const RmFileHandle* file_handle) {
        // disk_manager_->write_page(file_handle->fd_, RM_FILE_HDR_PAGE, (char *)&file_handle->file_hdr_,
        //                           sizeof(file_handle->file_hdr_));
        // // 缓冲区的所有页刷到磁盘，注意这句话必须写在close_file前面
        // buffer_pool_manager_->flush_all_pages(file_handle->fd_);
        
        // 确保所有脏页（包括可能变脏的头页面）被刷回
        buffer_pool_manager_->flush_all_pages(file_handle->fd_);
        // 在关闭前，最后再写一次内存中的文件头副本，确保万无一失
        disk_manager_->write_page(file_handle->fd_, RM_FILE_HDR_PAGE, (char *)&file_handle->file_hdr_, PAGE_SIZE);
        
        disk_manager_->close_file(file_handle->fd_);
    }
};
