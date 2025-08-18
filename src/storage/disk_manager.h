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
 * @file disk_manager.h
 * @brief 磁盘管理器头文件
 * @description: 定义了磁盘管理器类，负责管理磁盘文件的读写操作，
 * 包括页面的读写、文件和目录的创建删除、以及WAL日志的管理
 */

#pragma once

#include <fcntl.h>     
#include <sys/stat.h>  
#include <unistd.h>    

#include <atomic>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_map>

#include "common/config.h"
#include "errors.h"  

/**
 * @brief 磁盘管理器类
 * @description: 负责管理磁盘文件的各种操作，包括页面的读写、文件和目录的管理、
 * 页面分配和回收、以及WAL日志的读写。作为存储层的底层组件，为上层提供统一的磁盘访问接口。
 */
class DiskManager {
   public:
    /**
     * @brief 磁盘管理器构造函数
     * @description: 初始化磁盘管理器，设置初始状态
     */
    explicit DiskManager();

    /**
     * @brief 磁盘管理器析构函数
     * @description: 默认析构函数
     */
    ~DiskManager() = default;

    /**
     * @brief 向磁盘页面写入数据
     * @param fd 文件描述符
     * @param page_no 页面号
     * @param offset 要写入的数据
     * @param num_bytes 写入的字节数
     * @description: 将指定数据写入到文件的指定页面位置
     */
    void write_page(int fd, page_id_t page_no, const char *offset, int num_bytes);

    /**
     * @brief 从磁盘页面读取数据
     * @param fd 文件描述符
     * @param page_no 页面号
     * @param offset 读取数据的缓冲区
     * @param num_bytes 读取的字节数
     * @description: 从文件的指定页面位置读取数据到缓冲区
     */
    void read_page(int fd, page_id_t page_no, char *offset, int num_bytes);

    /**
     * @brief 为文件分配新页面
     * @param fd 文件描述符
     * @return 新分配的页面号
     * @description: 为指定文件分配一个新的页面，返回页面号
     */
    page_id_t allocate_page(int fd);

    /**
     * @brief 回收页面
     * @param page_id 要回收的页面ID
     * @description: 回收指定的页面（当前实现为空）
     */
    void deallocate_page(page_id_t page_id);

    // 目录操作
    /**
     * @brief 检查路径是否为目录
     * @param path 要检查的路径
     * @return 如果是目录返回true，否则返回false
     * @description: 使用stat系统调用检查指定路径是否为目录
     */
    bool is_dir(const std::string &path);

    /**
     * @brief 创建目录
     * @param path 要创建的目录路径
     * @description: 创建指定路径的目录
     */
    void create_dir(const std::string &path);

    /**
     * @brief 删除目录
     * @param path 要删除的目录路径
     * @description: 删除指定路径的目录及其内容
     */
    void destroy_dir(const std::string &path);

    // 文件操作
    /**
     * @brief 检查路径是否为文件
     * @param path 要检查的路径
     * @return 如果是文件返回true，否则返回false
     * @description: 使用stat系统调用检查指定路径是否为普通文件
     */
    bool is_file(const std::string &path);

    /**
     * @brief 创建文件
     * @param path 要创建的文件路径
     * @description: 创建指定路径的文件，如果文件已存在则抛出异常
     */
    void create_file(const std::string &path);

    /**
     * @brief 删除文件
     * @param path 要删除的文件路径
     * @description: 删除指定路径的文件，如果文件不存在则抛出异常
     */
    void destroy_file(const std::string &path);

    /**
     * @brief 打开文件
     * @param path 要打开的文件路径
     * @return 文件描述符
     * @description: 以读写模式打开文件，返回文件描述符
     */
    int open_file(const std::string &path);

    /**
     * @brief 关闭文件
     * @param fd 要关闭的文件描述符
     * @description: 关闭指定的文件描述符
     */
    void close_file(int fd);

    /**
     * @brief 获取文件大小
     * @param file_name 文件名
     * @return 文件大小（字节数）
     * @description: 获取指定文件的大小
     */
    int get_file_size(const std::string &file_name);

    /**
     * @brief 根据文件描述符获取文件名
     * @param fd 文件描述符
     * @return 文件路径
     * @description: 根据文件描述符查找对应的文件路径
     */
    std::string get_file_name(int fd);

    /**
     * @brief 根据文件名获取文件描述符
     * @param file_name 文件名
     * @return 文件描述符
     * @description: 根据文件路径查找对应的文件描述符
     */
    int get_file_fd(const std::string &file_name);

    // 日志操作
    /**
     * @brief 读取日志数据
     * @param log_data 读取数据的缓冲区
     * @param size 读取的字节数
     * @param offset 读取的偏移量
     * @return 实际读取的字节数
     * @description: 从WAL日志文件中读取指定大小的数据
     */
    int read_log(char *log_data, int size, int offset);

    /**
     * @brief 写入日志数据
     * @param log_data 要写入的数据
     * @param size 写入的字节数
     * @description: 向WAL日志文件中写入数据
     */
    void write_log(char *log_data, int size);

    /**
     * @brief 设置日志文件描述符
     * @param log_fd 日志文件描述符
     * @description: 设置WAL日志文件的文件描述符
     */
    void SetLogFd(int log_fd) { log_fd_ = log_fd; }

    /**
     * @brief 获取日志文件描述符
     * @return 日志文件描述符
     * @description: 获取当前WAL日志文件的文件描述符
     */
    int GetLogFd() { return log_fd_; }

    /**
     * @brief 设置文件已分配的页面个数
     * @param fd 文件对应的文件句柄
     * @param start_page_no 已经分配的页面个数，即文件接下来从start_page_no开始分配页面编号
     * @description: 设置指定文件已经分配的页面个数，用于页面分配管理
     */
    void set_fd2pageno(int fd, int start_page_no) { fd2pageno_[fd] = start_page_no; }

    /**
     * @brief 获取文件目前已分配的页面个数
     * @param fd 文件对应的句柄
     * @return 已分配的页面个数
     * @description: 获得文件目前已分配的页面个数，即如果文件要分配一个新页面，需要从fd2pageno_[fd]开始分配
     */
    page_id_t get_fd2pageno(int fd) { return fd2pageno_[fd]; }

    static constexpr int MAX_FD = 8192;  ///< 支持的最大文件描述符数量

   private:
    std::unordered_map<std::string, int> path2fd_;  ///< 文件路径到文件描述符的映射哈希表
    std::unordered_map<int, std::string> fd2path_;  ///< 文件描述符到文件路径的映射哈希表

    int log_fd_ = -1;  ///< WAL日志文件的文件句柄，默认为-1表示未打开日志文件
    std::atomic<page_id_t> fd2pageno_[MAX_FD]{};  ///< 每个文件已分配的页面个数数组，使用原子操作保证线程安全
};