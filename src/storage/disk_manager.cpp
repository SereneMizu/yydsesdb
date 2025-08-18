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
 * @file disk_manager.cpp
 * @brief 磁盘管理器实现
 * @description: 实现数据库系统的磁盘I/O操作，包括页面读写、文件管理、目录管理等功能
 * 磁盘管理器是存储层的底层组件，负责与操作系统文件系统交互
 */

#include "storage/disk_manager.h"

#include <assert.h>    // 断言宏
#include <string.h>    // 内存操作函数
#include <sys/stat.h>  // 文件状态信息
#include <unistd.h>    // UNIX标准定义

#include "defs.h"  // 系统定义

/**
 * @brief 磁盘管理器构造函数
 * @description: 初始化文件描述符到页面号的映射数组
 * 确保所有文件的页面计数器从0开始
 */
DiskManager::DiskManager() {
    // 初始化文件描述符到页面号的映射数组
    memset(fd2pageno_, 0, MAX_FD * (sizeof(std::atomic<page_id_t>) / sizeof(char)));
}

/**
 * @brief 将数据写入文件的指定页面
 * @description: 通过文件描述符和页面号定位到磁盘上的具体位置，将内存中的数据写入磁盘
 * 这是数据库持久化的核心操作之一
 * @param fd 目标文件的文件描述符
 * @param page_no 目标页面的编号
 * @param offset 要写入的数据缓冲区指针
 * @param num_bytes 要写入的数据字节数
 * @throws InternalError 当写入字节数与预期不符时抛出异常
 * @note 页面在文件中的偏移量 = PAGE_SIZE * page_no
 */
void DiskManager::write_page(int fd, page_id_t page_no, const char *offset, int num_bytes) {
    // 定位到目标页面在文件中的位置
    lseek(fd, PAGE_SIZE * page_no, SEEK_SET);
    
    // 执行写入操作
    ssize_t sz = write(fd, offset, num_bytes);
    
    // 检查写入是否成功
    if (sz != num_bytes) {
        throw InternalError("DiskManager::write_page Error");
    }
}

/**
 * @brief 从文件的指定页面读取数据到内存
 * @description: 通过文件描述符和页面号定位到磁盘上的具体位置，将磁盘数据读取到内存缓冲区
 * 这是数据库数据加载的核心操作之一
 * @param fd 源文件的文件描述符
 * @param page_no 源页面的编号
 * @param offset 读取数据的目标缓冲区指针
 * @param num_bytes 要读取的数据字节数
 * @throws InternalError 当读取字节数与预期不符时抛出异常
 * @note 页面在文件中的偏移量 = PAGE_SIZE * page_no
 */
void DiskManager::read_page(int fd, page_id_t page_no, char *offset, int num_bytes) {
    // 定位到目标页面在文件中的位置
    lseek(fd, PAGE_SIZE * page_no, SEEK_SET);
    
    // 执行读取操作
    ssize_t sz = read(fd, offset, num_bytes);
    
    // 检查读取是否成功
    if (sz != num_bytes) {
        throw InternalError("DiskManager::read_page Error");
    }
}

/**
 * @brief 为指定文件分配一个新的页面号
 * @description: 使用简单的自增策略为文件分配新页面，每次调用都会返回下一个可用的页面号
 * 这是数据库扩展存储空间的基础操作
 * @param fd 目标文件的文件描述符
 * @return 新分配的页面号
 * @note 使用原子操作确保线程安全
 */
page_id_t DiskManager::allocate_page(int fd) {
    // 检查文件描述符的有效性
    assert(fd >= 0 && fd < MAX_FD);
    
    // 返回当前页面号并自增（原子操作）
    return fd2pageno_[fd]++;
}

/**
 * @brief 释放指定的页面号
 * @description: 当前实现为空，未来可以实现页面回收机制
 * @param page_id 要释放的页面号（当前未使用）
 * @note 当前版本不支持页面回收，页面号只增不减
 */
void DiskManager::deallocate_page(__attribute__((unused)) page_id_t page_id) {
    // 当前实现为空，未来可以添加页面回收逻辑
}

/**
 * @brief 检查指定路径是否为目录
 * @description: 使用系统调用stat获取路径信息，判断是否为目录类型
 * @param path 要检查的路径
 * @return true 如果路径存在且为目录，false 否则
 */
bool DiskManager::is_dir(const std::string &path) {
    struct stat st;
    // 获取路径状态信息并检查是否为目录
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

/**
 * @brief 创建指定路径的目录
 * @description: 使用系统命令mkdir创建目录，如果创建失败则抛出异常
 * @param path 要创建的目录路径
 * @throws UnixError 当目录创建失败时抛出异常
 */
void DiskManager::create_dir(const std::string &path) {
    // 构造mkdir命令
    std::string cmd = "mkdir " + path;
    
    // 执行系统命令创建目录
    if (system(cmd.c_str()) < 0) {
        throw UnixError();
    }
}

/**
 * @brief 删除指定路径的目录及其所有内容
 * @description: 使用系统命令rm -r递归删除目录，如果删除失败则抛出异常
 * @param path 要删除的目录路径
 * @throws UnixError 当目录删除失败时抛出异常
 * @warning 此操作会递归删除目录下的所有文件和子目录，请谨慎使用
 */
void DiskManager::destroy_dir(const std::string &path) {
    // 构造rm -r命令
    std::string cmd = "rm -r " + path;
    
    // 执行系统命令删除目录
    if (system(cmd.c_str()) < 0) {
        throw UnixError();
    }
}

/**
 * @brief 检查指定路径是否为普通文件
 * @description: 使用系统调用stat获取路径信息，判断是否为普通文件类型
 * @param path 要检查的文件路径
 * @return true 如果路径存在且为普通文件，false 否则
 */
bool DiskManager::is_file(const std::string &path) {
    struct stat st;
    // 获取路径状态信息并检查是否为普通文件
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

/**
 * @brief 创建指定路径的文件
 * @description: 使用系统调用open创建新文件，如果文件已存在则抛出异常
 * @param path 要创建的文件路径
 * @throws FileExistsError 当文件已存在时抛出异常
 * @note 使用O_EXCL标志确保不会覆盖已存在的文件
 */
void DiskManager::create_file(const std::string &path) {
    // 使用O_CREAT | O_EXCL标志创建文件，确保文件不存在
    int fd = open(path.c_str(), O_CREAT | O_EXCL, 0644);
    
    // 检查文件创建是否成功
    if (fd == -1) {
        throw FileExistsError("DiskManager::create_file Error");
    }
    
    // 关闭文件描述符，避免资源泄漏
    close(fd);
}

/**
 * @brief 删除指定路径的文件
 * @description: 检查文件是否存在且未被打开，然后使用系统调用unlink删除文件
 * @param path 要删除的文件路径
 * @throws FileNotFoundError 当文件不存在时抛出异常
 * @note 只有在文件未被打开的情况下才能删除
 */
void DiskManager::destroy_file(const std::string &path) {
    // 检查文件是否存在
    if (!is_file(path)) {
        throw FileNotFoundError("DiskManager::destroy_file Error");
    }
    
    // 只有在文件未被打开时才能删除
    if (!path2fd_.count(path)) {
        unlink(path.c_str());
    }
}

/**
 * @brief 打开指定路径的文件
 * @description: 以读写模式打开文件，维护文件路径与文件描述符的双向映射
 * 如果文件已经打开，则直接返回已有的文件描述符
 * @param path 要打开的文件路径
 * @return 文件描述符
 * @throws FileNotFoundError 当文件不存在或打开失败时抛出异常
 */
int DiskManager::open_file(const std::string &path) {
    // 检查文件是否已经打开
    if (path2fd_.count(path)) {
        return path2fd_[path];
    }
    
    // 以读写模式打开文件
    int fd = open(path.c_str(), O_RDWR);
    if (fd == -1) {
        throw FileNotFoundError("DiskManager::open_file Error");
    }
    
    // 更新路径到文件描述符的映射
    path2fd_[path] = fd;
    fd2path_[fd] = path;
    
    return fd;
}

/**
 * @brief 关闭指定文件描述符对应的文件
 * @description: 关闭文件并清理文件路径与文件描述符的双向映射
 * @param fd 要关闭的文件描述符
 * @note 只有已打开的文件才能被关闭
 */
void DiskManager::close_file(int fd) {
    // 获取文件路径
    const std::string path = fd2path_[fd];

    // 检查文件是否已打开，如果是则关闭
    if (fd2path_.count(fd)) {
        close(fd);
    }
    
    // 清理双向映射
    fd2path_.erase(fd);
    path2fd_.erase(path);
}

/**
 * @brief 获取指定文件的大小
 * @description: 使用系统调用stat获取文件状态信息，返回文件大小
 * @param file_name 文件名
 * @return 文件大小（字节数）
 */
int DiskManager::get_file_size(const std::string &file_name) {
    struct stat stat_buf;
    // 获取文件状态信息
    int rc = stat(file_name.c_str(), &stat_buf);
    // 返回文件大小，失败时返回-1
    return rc == 0 ? stat_buf.st_size : -1;
}

/**
 * @brief 根据文件描述符获取文件路径
 * @description: 通过文件描述符查找对应的文件路径
 * @param fd 文件描述符
 * @return 文件路径
 * @throws FileNotOpenError 当文件描述符未打开时抛出异常
 */
std::string DiskManager::get_file_name(int fd) {
    // 检查文件描述符是否存在
    if (!fd2path_.count(fd)) {
        throw FileNotOpenError(fd);
    }
    // 返回对应的文件路径
    return fd2path_[fd];
}

/**
 * @brief 根据文件路径获取文件描述符
 * @description: 通过文件路径查找对应的文件描述符，如果文件未打开则自动打开
 * @param file_name 文件路径
 * @return 文件描述符
 */
int DiskManager::get_file_fd(const std::string &file_name) {
    // 如果文件未打开，则先打开文件
    if (!path2fd_.count(file_name)) {
        return open_file(file_name);
    }
    // 返回已打开文件的描述符
    return path2fd_[file_name];
}

/**
 * @brief 从日志文件读取数据
 * @description: 从指定偏移位置读取指定大小的日志数据到缓冲区
 * @param log_data 读取数据的目标缓冲区
 * @param size 要读取的数据大小
 * @param offset 读取起始位置在文件中的偏移量
 * @return 实际读取的字节数，-1表示偏移量超出文件大小
 */
int DiskManager::read_log(char *log_data, int size, int offset) {
    // 如果日志文件未打开，则先打开
    if (log_fd_ == -1) {
        log_fd_ = open_file(LOG_FILE_NAME);
    }
    
    // 获取日志文件大小
    int file_size = get_file_size(LOG_FILE_NAME);
    if (offset > file_size) {
        return -1;
    }

    // 调整读取大小，不超过文件剩余部分
    size = std::min(size, file_size - offset);
    if (size == 0)
        return 0;
        
    // 定位到指定偏移位置并读取数据
    lseek(log_fd_, offset, SEEK_SET);
    ssize_t bytes_read = read(log_fd_, log_data, size);
    assert(bytes_read == size);
    return bytes_read;
}

/**
 * @brief 向日志文件写入数据
 * @description: 将指定大小的数据追加写入到日志文件末尾
 * @param log_data 要写入的数据缓冲区
 * @param size 要写入的数据大小
 */
void DiskManager::write_log(char *log_data, int size) {
    // 如果日志文件未打开，则先打开
    if (log_fd_ == -1) {
        log_fd_ = open_file(LOG_FILE_NAME);
    }

    // 定位到文件末尾，准备追加写入
    lseek(log_fd_, 0, SEEK_END);
    
    // 执行写入操作
    ssize_t bytes_write = write(log_fd_, log_data, size);
    
    // 确保写入成功
    assert(bytes_write == size);
    if (bytes_write != size) {
        throw UnixError();
    }
}