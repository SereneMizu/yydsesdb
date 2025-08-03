/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "sm_manager.h"
#include <unistd.h>
#include <climits>

#include <execution/executor_insert.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#ifdef __SSE2__
#include <immintrin.h>  // SIMD支持
#endif
#include <cstring>
#include <thread>
#include <future>
#include <queue>
#include <atomic>
#include <condition_variable>
#include <iostream>
#include <chrono>
#include <iomanip>

#include "index/ix.h"
#include "record/rm.h"
#include "record_printer.h"
#include "transaction/transaction_manager.h"

// 高性能浮点数解析函数
static float fast_strtof(const char* p) {
    double result = 0.0;
    bool negative = false;
    if (*p == '-') {
        negative = true;
        ++p;
    }
    
    // 整数部分
    while (*p >= '0' && *p <= '9') {
        result = (result * 10.0) + (*p - '0');
        ++p;
    }
    
    // 小数部分
    if (*p == '.') {
        ++p;
        double fraction = 0.0;
        double scale = 0.1;
        while (*p >= '0' && *p <= '9') {
            fraction += (*p - '0') * scale;
            scale *= 0.1;
            ++p;
        }
        result += fraction;
    }
    
    // 指数部分
    if (*p == 'e' || *p == 'E') {
        ++p;
        bool exp_negative = false;
        if (*p == '-') {
            exp_negative = true;
            ++p;
        } else if (*p == '+') {
            ++p;
        }
        
        int exponent = 0;
        while (*p >= '0' && *p <= '9') {
            exponent = exponent * 10 + (*p - '0');
            ++p;
        }
        
        // 快速幂运算
        double exp_value = 1.0;
        double base = 10.0;
        int abs_exp = exp_negative ? exponent : exponent;
        
        if (exp_negative) {
            for (int i = 0; i < abs_exp; ++i) {
                exp_value *= 0.1;
            }
        } else {
            for (int i = 0; i < abs_exp; ++i) {
                exp_value *= 10.0;
            }
        }
        
        result *= exp_value;
    }
    
    return static_cast<float>(negative ? -result : result);
}

/**
 * @description: 判断是否为一个文件夹
 * @return {bool} 返回是否为一个文件夹
 * @param {string&} db_name 数据库文件名称，与文件夹同名
 */
bool SmManager::is_dir(const std::string &db_name) {
    struct stat st;
    return stat(db_name.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

/**
 * @description: 创建数据库，所有的数据库相关文件都放在数据库同名文件夹下
 * @param {string&} db_name 数据库名称
 */
void SmManager::create_db(const std::string &db_name) {
    if (is_dir(db_name)) {
        throw DatabaseExistsError(db_name);
    }
    // 为数据库创建一个子目录
    std::string cmd = "mkdir " + db_name;
    if (system(cmd.c_str()) < 0) {  // 创建一个名为db_name的目录
        throw UnixError();
    }
    if (chdir(db_name.c_str()) < 0) {  // 进入名为db_name的目录
        throw UnixError();
    }
    // 创建系统目录
    DbMeta *new_db = new DbMeta();
    new_db->name_ = db_name;

    // 注意，此处ofstream会在当前目录创建(如果没有此文件先创建)和打开一个名为DB_META_NAME的文件
    std::ofstream ofs(DB_META_NAME);

    // 将new_db中的信息，按照定义好的operator<<操作符，写入到ofs打开的DB_META_NAME文件中
    ofs << *new_db;  // 注意：此处重载了操作符<<

    delete new_db;

    // 创建日志文件
    disk_manager_->create_file(LOG_FILE_NAME);

    // 回到根目录
    if (chdir("..") < 0) {
        throw UnixError();
    }
}

/**
 * @description: 删除数据库，同时需要清空相关文件以及数据库同名文件夹
 * @param {string&} db_name 数据库名称，与文件夹同名
 */
void SmManager::drop_db(const std::string &db_name) {
    if (!is_dir(db_name)) {
        throw DatabaseNotFoundError(db_name);
    }
    std::string cmd = "rm -r " + db_name;
    if (system(cmd.c_str()) < 0) {
        throw UnixError();
    }
}

/**
 * @description: 打开数据库，找到数据库对应的文件夹，并加载数据库元数据和相关文件
 * @param {string&} db_name 数据库名称，与文件夹同名
 */
void SmManager::open_db(const std::string &db_name) {
    if (!is_dir(db_name)) {
        throw DatabaseNotFoundError(db_name);
    }
    if (chdir(db_name.c_str()) < 0) {
        throw UnixError();
    }
    std::ifstream fs(DB_META_NAME);
    fs >> db_;
    fs.close();
    for (auto &tableTab : db_.tabs_) {
        const std::string &tab_name = tableTab.first;
        fhs_.emplace(tab_name, rm_manager_->open_file(tab_name));
        for (auto &index : tableTab.second.indexes) {
            std::cout << ix_manager_->get_index_name(index.tab_name, index.cols) << std::endl;
            ihs_.emplace(ix_manager_->get_index_name(index.tab_name, index.cols), ix_manager_->open_index(index.tab_name, index.cols));
        }
    }
}

/**
 * @description: 把数据库相关的元数据刷入磁盘中
 */
void SmManager::flush_meta() {
    // 默认清空文件
    std::ofstream ofs(DB_META_NAME);
    ofs << db_;
}

/**
 * @description: 关闭数据库并把数据落盘
 */
void SmManager::close_db() {
    for (auto &start : fhs_) {
        rm_manager_->close_file(start.second.get());
    }
    for (auto &start : ihs_) {
        ix_manager_->close_index(start.second.get());
    }
    flush_meta();
    db_.tabs_.clear();
    db_.name_.clear();
    ihs_.clear();
    fhs_.clear();
    if (chdir("..") < 0) {
        throw UnixError();
    }
}

/**
 * @description: 显示所有的表,通过测试需要将其结果写入到output.txt,详情看题目文档
 * @param {Context*} context
 */
void SmManager::show_tables(Context *context) {
    // std::fstream outfile;
    // outfile.open("output.txt", std::ios::out | std::ios::app);
    // outfile << "| Tables |\n";
    // RecordPrinter printer(1);
    // printer.print_separator(context);
    // printer.print_record({"Tables"}, context);
    // printer.print_separator(context);
    // for (auto &entry : db_.tabs_) {
    //     auto &tab = entry.second;
    //     printer.print_record({tab.name}, context);
    //     outfile << "| " << tab.name << " |\n";
    // }
    // printer.print_separator(context);
    // outfile.close();
    if (write_position_output) {
        std::fstream outfile;
        outfile.open("output.txt", std::ios::out | std::ios::app);
        outfile << "| Tables |\n";
        RecordPrinter printer(1);
        printer.print_separator(context);
        printer.print_record({"Tables"}, context);
        printer.print_separator(context);
        for (auto &entry : db_.tabs_) {
            auto &tab = entry.second;
            printer.print_record({tab.name}, context);
            outfile << "| " << tab.name << " |\n";
        }
        printer.print_separator(context);
        outfile.close();
    } else {
        RecordPrinter printer(1);
        printer.print_separator(context);
        printer.print_record({"Tables"}, context);
        printer.print_separator(context);
        for (auto &entry : db_.tabs_) {
            auto &tab = entry.second;
            printer.print_record({tab.name}, context);
        }
        printer.print_separator(context);
    }
}

/**
 * @description: 显示表的元数据
 * @param {string&} tab_name 表名称
 * @param {Context*} context
 */
void SmManager::desc_table(const std::string &tab_name, Context *context) {
    TabMeta &tab = db_.get_table(tab_name);

    std::vector<std::string> captions = {"Field", "Type", "Index"};
    RecordPrinter printer(captions.size());
    // Print header
    printer.print_separator(context);
    printer.print_record(captions, context);
    printer.print_separator(context);
    // Print fields
    for (auto &col : tab.cols) {
        std::vector<std::string> field_info = {col.name, coltype2str(col.type), col.index ? "YES" : "NO"};
        printer.print_record(field_info, context);
    }
    // Print footer
    printer.print_separator(context);
}

/**
 * @description: 创建表
 * @param {string&} tab_name 表的名称
 * @param {vector<ColDef>&} col_defs 表的字段
 * @param {Context*} context
 */
void SmManager::create_table(const std::string &tab_name, const std::vector<ColDef> &col_defs, Context *context) {
    if (db_.is_table(tab_name)) {
        throw TableExistsError(tab_name);
    }
    // Create table meta
    int curr_offset = 0;
    TabMeta tab;
    tab.name = tab_name;
    for (auto &col_def : col_defs) {
        ColMeta col = {.tab_name = tab_name,
                       .name = col_def.name,
                       .type = col_def.type,
                       .len = col_def.len,
                       .offset = curr_offset,
                       .index = false};
        curr_offset += col_def.len;
        tab.cols.push_back(col);
    }
    // Create & open record file
    int record_size = curr_offset;  // record_size就是col meta所占的大小（表的元数据也是以记录的形式进行存储的）
    rm_manager_->create_file(tab_name, record_size);
    db_.tabs_[tab_name] = tab;
    // fhs_[tab_name] = rm_manager_->open_file(tab_name);
    fhs_.emplace(tab_name, rm_manager_->open_file(tab_name));

    flush_meta();
}

/**
 * @description: 删除表
 * @param {string&} tab_name 表的名称
 * @param {Context*} context
 */
void SmManager::drop_table(const std::string &tab_name, Context *context) {
    if (!db_.is_table(tab_name)) {
        throw TableNotFoundError(tab_name);
    }
    auto fh_one = fhs_.find(tab_name);
    if (fh_one != fhs_.end()) {
        rm_manager_->close_file(fh_one->second.get());
        fhs_.erase(fh_one);
    }
    rm_manager_->destroy_file(tab_name);
    for (auto index : db_.get_table(tab_name).indexes) {
        drop_index(tab_name, index.cols, context);
    }
    db_.tabs_.erase(tab_name);
    flush_meta();
}

/**
 * @description: 创建索引
 * @param {string&} tab_name 表的名称
 * @param {vector<string>&} col_names 索引包含的字段名称
 * @param {Context*} context
 */
void SmManager::create_index(const std::string &tab_name, const std::vector<std::string> &col_names, Context *context) {
    if (ix_manager_->exists(tab_name, col_names)) {
        throw IndexExistsError(tab_name, col_names);
    }
    // 不加锁会报错，加锁试试
    //  context->lock_mgr_->lock_shared_on_table(context->txn_,fhs_[tab_name]->GetFd());
    TabMeta &table = db_.get_table(tab_name);
    std::vector<ColMeta> ColomnMetas;
    IndexMeta curIndex;
    curIndex.col_num = col_names.size();
    curIndex.tab_name = tab_name;
    curIndex.col_tot_len = 0;
    for (auto &colomnIt : col_names) {
        ColomnMetas.push_back(*db_.get_table(tab_name).get_col(colomnIt));
        curIndex.col_tot_len += db_.get_table(tab_name).get_col(colomnIt)->len;
    }
    curIndex.cols = ColomnMetas;
    db_.get_table(tab_name).indexes.push_back(curIndex);
    ix_manager_->create_index(tab_name, ColomnMetas);
    auto indexHandler = ix_manager_->open_index(tab_name, ColomnMetas);
    auto fileHanlder = fhs_.at(tab_name).get();
    auto indexScan = RmScan(fileHanlder);
    std::unique_ptr<char[]> key(new char[curIndex.col_tot_len]);
    for (; !indexScan.is_end(); indexScan.next()) {
        auto curRecord = fileHanlder->get_record(indexScan.rid(), context);
        int indexOffset = 0;
        for (int i = 0; i < curIndex.col_num; i++) {
            memcpy(key.get() + indexOffset, curRecord->data + curIndex.cols[i].offset, curIndex.cols[i].len);
            indexOffset += curIndex.cols[i].len;
        }
        indexHandler->insert_entry(key.get(), indexScan.rid(), context->txn_);
    }
    ihs_.emplace(ix_manager_->get_index_name(tab_name, ColomnMetas), std::move(indexHandler));
}
/**
 * @description: 删除索引
 * @param {string&} tab_name 表名称
 * @param {vector<string>&} col_names 索引包含的字段名称
 * @param {Context*} context
 */
void SmManager::drop_index(const std::string &tab_name, const std::vector<std::string> &col_names, Context *context) {
    if (!db_.is_table(tab_name)) {
        throw TableNotFoundError(tab_name);
    }
    auto indexName = ix_manager_->get_index_name(tab_name, col_names);
    auto indexId = ihs_.at(indexName).get();
    ix_manager_->close_index(indexId);
    ix_manager_->destroy_index(tab_name, col_names);
    db_.get_table(tab_name).indexes.erase(db_.get_table(tab_name).get_index_meta(col_names));
    ihs_.erase(ix_manager_->get_index_name(tab_name, col_names));
}

/**
 * @description: 删除索引
 * @param {string&} tab_name 表名称
 * @param {vector<ColMeta>&} 索引包含的字段元数据
 * @param {Context*} context
 */
void SmManager::drop_index(const std::string &tab_name, const std::vector<ColMeta> &cols, Context *context) {
    std::vector<std::string> col_names;
    for (auto colomnMeta : cols) {
        col_names.emplace_back(colomnMeta.name);
    }
    drop_index(tab_name, col_names, context);
}
void SmManager::show_index(const std::string &tab_name, Context *context) {
    if (write_position_output) {
        std::fstream outfile;
        outfile.open("output.txt", std::ios::out | std::ios::app);
        RecordPrinter printer(3);
        for (auto &entry : db_.get_table(tab_name).indexes) {
            printer.print_separator(context);
            auto middle = "| " + tab_name + " | unique | (";
            std::string cmd = "(";
            for (auto i = 0; i < entry.cols.size() - 1; i++) {
                middle += entry.cols[i].name + ",";
                cmd += entry.cols[i].name + ",";
            }
            middle += entry.cols[entry.cols.size() - 1].name + ") |\n";
            cmd += entry.cols[entry.cols.size() - 1].name + ")";
            printer.print_record({tab_name, "unique", cmd}, context);
            outfile << middle;
        }
        printer.print_separator(context);
        outfile.close();
    } else {
        RecordPrinter printer(3);
        for (auto &index : db_.get_table(tab_name).indexes) {
            std::stringstream ss;
            ss << "(";
            auto item = index.cols.begin();
            ss << (*item).name;
            item++;
            for (; item != index.cols.end(); ++item) {
                ss << "," << (*item).name;
            }
            ss << ")";
            printer.print_record({tab_name, "unique", ss.str()}, context);
        }
    }
}

int SmManager::get_table_cardinality(const std::string &tab_name) {
    if (db_.tabs_.find(tab_name) == db_.tabs_.end()) {
        throw TableNotFoundError(tab_name);
    }

    auto it = fhs_.find(tab_name);
    if (it == fhs_.end()) {
        throw InternalError("File handle for table " + tab_name + " not found in cache.");
    }
    RmFileHandle *file_handle = it->second.get();

    RmFileHdr file_hdr = file_handle->get_file_hdr();

    int total_records = 0;
    for (int page_no = RM_FIRST_RECORD_PAGE; page_no < file_hdr.num_pages; ++page_no) {
        RmPageHandle page_handle = file_handle->fetch_page_handle(page_no);

        total_records += page_handle.page_hdr->num_records;

        buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);
    }

    return total_records;
}
// 异步批量插入结构
struct AsyncBatch {
    std::vector<std::unique_ptr<char[]>> records;
    std::vector<Rid> rids;
    std::vector<std::vector<std::unique_ptr<char[]>>> index_keys;
    size_t batch_size;
    
    AsyncBatch(size_t size) : batch_size(size) {
        records.reserve(size);
        rids.reserve(size);
        index_keys.reserve(size);
    }
};

void SmManager::load_data(const std::string &tab_name, const std::string &path) {
    // 性能计时开始
    auto start_time = std::chrono::high_resolution_clock::now();
    
    // 检查表是否存在
    if (!db_.is_table(tab_name)) {
        throw TableNotFoundError(tab_name);
    }
    
    // 获取表的元数据
    TabMeta &table = db_.get_table(tab_name);
    
    // 安全获取文件句柄
    auto fh_iter = fhs_.find(tab_name);
    if (fh_iter == fhs_.end()) {
        throw std::runtime_error("File handle not found for table: " + tab_name);
    }
    auto file_handle = fh_iter->second.get();
    if (!file_handle) {
        throw std::runtime_error("File handle is null for table: " + tab_name);
    }
    
    // 输出开始处理信息
    std::cout << "开始加载数据到表 " << tab_name << "..." << std::endl;
    
    // 使用mmap进行零拷贝文件读取
    int fd = open(path.c_str(), O_RDONLY);
    if (fd == -1) {
        throw std::runtime_error("Cannot open CSV file: " + path);
    }
    
    // 简化的文件大小获取方法
    size_t file_size = lseek(fd, 0, SEEK_END);
    lseek(fd, 0, SEEK_SET);
    
    if (file_size == 0) {
        close(fd);
        return;
    }
    
    // 内存映射文件
    char* file_data = static_cast<char*>(mmap(nullptr, file_size, PROT_READ, MAP_PRIVATE, fd, 0));
    if (file_data == MAP_FAILED) {
        close(fd);
        throw std::runtime_error("Cannot mmap file: " + path);
    }
    
    // 关闭文件描述符（mmap后不再需要）
    close(fd);
    
    // 极致性能批处理配置
    const size_t BATCH_SIZE = 16000;  // 大幅增大批次大小以最大化吞吐量
    
    // 细粒度锁设计
    std::mutex record_insertion_mutex;  // 记录插入锁
    std::vector<std::unique_ptr<std::mutex>> index_mutexes;  // 每个索引一个锁
    index_mutexes.reserve(table.indexes.size());
    for (size_t i = 0; i < table.indexes.size(); ++i) {
        index_mutexes.emplace_back(std::make_unique<std::mutex>());
    }
    
    // 计算记录大小和列信息
    int record_size = 0;
    std::vector<int> col_offsets;
    std::vector<ColType> col_types;
    col_offsets.reserve(table.cols.size());
    col_types.reserve(table.cols.size());
    
    for (const auto &col : table.cols) {
        col_offsets.push_back(col.offset);
        col_types.push_back(col.type);
        record_size += col.len;
    }
    
    // 超大容量无锁内存池设计
    const size_t POOL_SIZE = BATCH_SIZE * 16;  // 大幅增大内存池以减少动态分配
    struct MemoryPool {
        std::vector<std::unique_ptr<char[]>> buffers;
        std::atomic<size_t> head{0};
        std::atomic<size_t> tail{0};
        size_t capacity;
        
        MemoryPool(size_t size, size_t buffer_size) : capacity(size) {
            buffers.resize(size);
            for (size_t i = 0; i < size; ++i) {
                buffers[i] = std::make_unique<char[]>(buffer_size);
            }
        }
        
        std::unique_ptr<char[]> acquire() {
            size_t current_head = head.load(std::memory_order_relaxed);
            if (current_head < capacity && head.compare_exchange_weak(current_head, current_head + 1)) {
                return std::move(buffers[current_head]);
            }
            return nullptr;  // 池已空，需要动态分配
        }
    };
    
    MemoryPool memory_pool(POOL_SIZE, record_size);
    
    // 预先获取所有索引句柄，避免重复查找
    std::vector<IxIndexHandle*> index_handles;
    std::vector<std::unique_ptr<char[]>> index_keys;
    for (const auto &index : table.indexes) {
        std::string index_name = ix_manager_->get_index_name(tab_name, index.cols);
        auto ih_iter = ihs_.find(index_name);
        if (ih_iter == ihs_.end()) {
            munmap(file_data, file_size);
            throw std::runtime_error("Index handle not found for index: " + index_name);
        }
        auto index_handle = ih_iter->second.get();
        if (!index_handle) {
            munmap(file_data, file_size);
            throw std::runtime_error("Index handle is null for index: " + index_name);
        }
        index_handles.emplace_back(index_handle);
        index_keys.emplace_back(std::make_unique<char[]>(index.col_tot_len));
    }
    
    // MVCC事务管理器（假设已经在系统中初始化）
    // 这里需要根据实际系统架构获取TransactionManager实例
    // TransactionManager* txn_manager = get_transaction_manager();
    
    // 极致并发异步处理配置
     const size_t CPU_CORES = std::thread::hardware_concurrency();
     const size_t MAX_CONCURRENT_BATCHES = std::min(CPU_CORES > 8 ? CPU_CORES - 1 : CPU_CORES, static_cast<size_t>(24)); // 最大化线程利用率
    const bool ENABLE_ASYNC = table.indexes.size() > 0 || BATCH_SIZE > 1000; // 有索引或大批次时启用异步
    
    // 超大容量动态队列：最大化缓冲能力
    const size_t BASE_QUEUE_SIZE = MAX_CONCURRENT_BATCHES * 8;
    const size_t ADAPTIVE_QUEUE_SIZE = std::min(BASE_QUEUE_SIZE + (file_size / (1024 * 1024 * 50)), static_cast<size_t>(128)); // 每50MB增加1个队列槽位，最大128
    const size_t MAX_QUEUE_SIZE = std::max(ADAPTIVE_QUEUE_SIZE, static_cast<size_t>(32)); // 最小保证32个槽位
    
    // 异步配置已启用
     
     // 极致性能无锁队列设计
     struct LockFreeQueue {
          std::atomic<std::shared_ptr<AsyncBatch>*> queue[256]; // 固定大小环形缓冲区
          std::atomic<size_t> head{0};
          std::atomic<size_t> tail{0};
          const size_t MASK = 255;
         
         LockFreeQueue() {
             for (auto& slot : queue) {
                 slot.store(nullptr, std::memory_order_relaxed);
             }
         }
         
         bool try_push(std::shared_ptr<AsyncBatch> item) {
             size_t current_tail = tail.load(std::memory_order_relaxed);
             size_t next_tail = (current_tail + 1) & MASK;
             
             if (next_tail == head.load(std::memory_order_acquire)) {
                 return false; // 队列满
             }
             
             auto* item_ptr = new std::shared_ptr<AsyncBatch>(std::move(item));
             queue[current_tail].store(item_ptr, std::memory_order_release);
             tail.store(next_tail, std::memory_order_release);
             return true;
         }
         
         std::shared_ptr<AsyncBatch> try_pop() {
             size_t current_head = head.load(std::memory_order_relaxed);
             
             if (current_head == tail.load(std::memory_order_acquire)) {
                 return nullptr; // 队列空
             }
             
             auto* item_ptr = queue[current_head].load(std::memory_order_acquire);
             if (!item_ptr) {
                 return nullptr;
             }
             
             queue[current_head].store(nullptr, std::memory_order_relaxed);
             head.store((current_head + 1) & MASK, std::memory_order_release);
             
             auto result = *item_ptr;
             delete item_ptr;
             return result;
         }
         
         size_t size() const {
             size_t h = head.load(std::memory_order_relaxed);
             size_t t = tail.load(std::memory_order_relaxed);
             return (t - h) & MASK;
         }
         
         bool empty() const {
             return head.load(std::memory_order_relaxed) == tail.load(std::memory_order_relaxed);
         }
     };
     
     LockFreeQueue lockfree_queue;
     std::mutex fallback_mutex; // 仅用于条件变量
     std::condition_variable queue_cv;
     std::condition_variable producer_cv; // 生产者等待条件变量
     std::atomic<bool> processing_complete{false};
     std::atomic<size_t> active_workers{0};
     std::atomic<bool> has_error{false};
     std::string error_message;
     std::vector<std::future<void>> worker_futures;
     
     // 队列性能监控
     std::atomic<size_t> total_queued_batches{0};
     std::atomic<size_t> total_processed_batches{0};
     std::atomic<size_t> queue_full_events{0};
     std::atomic<size_t> sync_fallback_count{0};
     auto queue_monitor_start = std::chrono::high_resolution_clock::now();
     
     // 用于保护共享资源的互斥锁
     std::mutex insertion_mutex;
    
    // 高性能异步批量插入函数 - 使用细粒度锁和并行索引插入
    auto async_batch_insert = [&](std::shared_ptr<AsyncBatch> batch, size_t thread_id) -> void {
        try {
            // 检查批次有效性
            if (!batch || batch->records.empty()) {
                return;
            }
            
            const size_t batch_size = batch->records.size();
            
            // 确保rids向量大小与records匹配
            if (batch->rids.size() != batch_size) {
                batch->rids.resize(batch_size);
            }
            
            // 检查文件句柄有效性
            if (!file_handle) {
                throw std::runtime_error("File handle is null for table: " + tab_name);
            }
            
            std::vector<Rid> batch_rids(batch_size);
            
            // 第一阶段：批量插入记录（使用记录插入锁）
            {
                std::lock_guard<std::mutex> lock(record_insertion_mutex);
                
                for (size_t i = 0; i < batch_size; ++i) {
                    if (!batch->records[i]) {
                        throw std::runtime_error("Invalid record at index " + std::to_string(i));
                    }
                    
                    try {
                        Rid rid = file_handle->insert_record(batch->records[i].get(), nullptr);
                        batch_rids[i] = rid;
                        batch->rids[i] = rid;
                    } catch (const std::exception& rec_e) {
                        throw std::runtime_error("Record insertion failed at index " + std::to_string(i) + ": " + rec_e.what());
                    }
                }
            }
            
            // 第二阶段：并行索引插入（每个索引使用独立锁）
            if (!index_handles.empty() && !batch->index_keys.empty()) {
                std::vector<std::future<void>> index_futures;
                
                // 为每个索引创建并行任务
                for (size_t idx_num = 0; idx_num < index_handles.size(); ++idx_num) {
                    if (idx_num < index_mutexes.size()) {
                        index_futures.emplace_back(std::async(std::launch::async, [&, idx_num]() {
                            std::lock_guard<std::mutex> idx_lock(*index_mutexes[idx_num]);
                            
                            for (size_t i = 0; i < batch_size; ++i) {
                                if (i < batch->index_keys.size() && 
                                    idx_num < batch->index_keys[i].size() && 
                                    batch->index_keys[i][idx_num] && 
                                    index_handles[idx_num]) {
                                    try {
                                        index_handles[idx_num]->insert_entry(
                                            batch->index_keys[i][idx_num].get(), 
                                            batch_rids[i], 
                                            nullptr
                                        );
                                    } catch (const std::exception& idx_e) {
                                        throw std::runtime_error("Index " + std::to_string(idx_num) + 
                                                               " insertion failed: " + idx_e.what());
                                    }
                                }
                            }
                        }));
                    }
                }
                
                // 等待所有索引插入完成
                for (auto& future : index_futures) {
                    future.get();
                }
            }
            
        } catch (const std::exception& e) {
            throw std::runtime_error("Async batch insertion error: " + std::string(e.what()));
        } catch (...) {
            throw std::runtime_error("Unknown error in async batch insert");
        }
    };
    
    // 高级智能工作线程函数 - 支持动态负载均衡和性能监控
    auto worker_thread = [&](size_t thread_id) {
        active_workers.fetch_add(1);
        size_t processed_batches = 0;
        auto thread_start_time = std::chrono::high_resolution_clock::now();
        auto last_report_time = thread_start_time;
        size_t idle_cycles = 0;
        
        try {
            while (true) {
                std::shared_ptr<AsyncBatch> batch;
                auto wait_start = std::chrono::high_resolution_clock::now();
                
                // 无锁队列获取 - 极致性能
                
                // 尝试从无锁队列获取批次
                batch = lockfree_queue.try_pop();
                
                if (!batch) {
                    std::unique_lock<std::mutex> lock(fallback_mutex);
                    
                    // 极致响应动态超时：最小化等待时间
                    auto timeout_ms = lockfree_queue.empty() ? 
                                     (idle_cycles > 3 ? 100 : 50) : // 大幅减少空闲等待时间
                                     (lockfree_queue.size() > MAX_QUEUE_SIZE / 4 ? 10 : 25); // 更激进的快速响应策略
                    
                    if (!queue_cv.wait_for(lock, std::chrono::milliseconds(timeout_ms), 
                                          [&] { return !lockfree_queue.empty() || processing_complete.load() || has_error.load(); })) {
                        idle_cycles++;
                        
                        // 空闲检查
                        
                        // 超时检查，继续循环
                        if (processing_complete.load() && lockfree_queue.empty()) {
                            break;
                        }
                        continue;
                    }
                    
                    // 重置空闲计数器
                    if (!lockfree_queue.empty()) {
                        idle_cycles = 0;
                    }
                    
                    if (has_error.load() || (lockfree_queue.empty() && processing_complete.load())) {
                        break;
                    }
                    
                    // 再次尝试从无锁队列获取
                    batch = lockfree_queue.try_pop();
                    
                    if (batch) {
                        // 极致生产者通知：更激进的通知策略
                        if (lockfree_queue.size() < MAX_QUEUE_SIZE * 0.5) { // 队列使用率低于50%时立即通知生产者
                            producer_cv.notify_all(); // 使用notify_all提高响应速度
                        }
                    }
                }
                
                // 高效批次处理
                if (batch) {
                    auto batch_start = std::chrono::high_resolution_clock::now();
                    
                    try {
                        async_batch_insert(batch, thread_id);
                        processed_batches++;
                        total_processed_batches.fetch_add(1);
                        
                        auto batch_end = std::chrono::high_resolution_clock::now();
                        auto batch_duration = std::chrono::duration_cast<std::chrono::milliseconds>(batch_end - batch_start);
                        
                        // 批次处理完成
                        
                    } catch (const std::exception& e) {
                        // 增强的错误处理
                        {
                            std::lock_guard<std::mutex> lock(fallback_mutex);
                            if (!has_error.load()) {
                                has_error.store(true);
                                error_message = "线程 " + std::to_string(thread_id) + " 处理错误: " + e.what();
                            }
                        }
                        queue_cv.notify_all();
                        producer_cv.notify_all();
                        break;
                    }
                }
            }
        } catch (const std::exception& e) {
            // 线程级别的异常处理
            std::lock_guard<std::mutex> lock(fallback_mutex);
            if (!has_error.load()) {
                has_error.store(true);
                error_message = "线程 " + std::to_string(thread_id) + " 致命错误: " + e.what();
            }
            queue_cv.notify_all();
            producer_cv.notify_all();
        }
        
        // 线程完成
        
        active_workers.fetch_sub(1);
    };
    
    // 启动工作线程
    if (ENABLE_ASYNC && MAX_CONCURRENT_BATCHES > 1) {
        for (size_t i = 0; i < MAX_CONCURRENT_BATCHES; ++i) {
            worker_futures.emplace_back(std::async(std::launch::async, worker_thread, i));
        }
    }
    
    // 高级智能批次提交函数 - 支持动态负载均衡和队列优化
    auto submit_batch = [&](std::shared_ptr<AsyncBatch> batch) {
        if (ENABLE_ASYNC && MAX_CONCURRENT_BATCHES > 1) {
            // 检查是否有错误
            if (has_error.load()) {
                throw std::runtime_error("Previous batch processing error: " + error_message);
            }
            
            // 异步处理 - 使用无锁队列和智能背压控制
            size_t retry_count = 0;
            const size_t MAX_RETRIES = 100;
            
            // 尝试无锁插入
            while (!lockfree_queue.try_push(batch) && retry_count < MAX_RETRIES) {
                retry_count++;
                
                // 动态调整策略：根据队列状态和系统负载
                size_t current_queue_size = lockfree_queue.size();
                double queue_utilization = static_cast<double>(current_queue_size) / MAX_QUEUE_SIZE;
                
                // 极致自适应等待策略：最小化阻塞时间
                
                if (current_queue_size >= MAX_QUEUE_SIZE * 0.9) {
                    queue_full_events.fetch_add(1);
                    
                    // 极致等待时间：最小化延迟
                    auto base_wait = std::chrono::microseconds(100 + static_cast<int>(queue_utilization * 500));
                    auto exponential_factor = std::min(retry_count / 10, size_t(3)); // 更快的指数增长
                    auto wait_time = base_wait * (1 << exponential_factor);
                    
                    // 短暂等待后重试
                    std::this_thread::sleep_for(wait_time);
                }
                
                if (has_error.load()) {
                    throw std::runtime_error("Batch processing error: " + error_message);
                }
            }
            
            // 检查是否成功插入
            if (retry_count >= MAX_RETRIES) {
                // 智能降级策略：队列持续满载时同步处理
                sync_fallback_count.fetch_add(1);
                async_batch_insert(batch, 0);
                total_processed_batches.fetch_add(1);
                return;
            }
            
            // 成功加入无锁队列
            total_queued_batches.fetch_add(1);
            queue_cv.notify_one();
        } else {
            // 同步处理
            async_batch_insert(batch, 0);
        }
    };
    
    // 使用strchr快速跳过第一行（表头）
    char* line_start = file_data;
    char* line_end = std::strchr(line_start, '\n');
    if (line_end) {
        line_start = line_end + 1;
    }
    
    char* data_end = file_data + file_size;
    
    // 预分配固定大小字段缓冲区，避免动态分配
    const size_t MAX_COLS = 64;  // 假设最多64列
    const char* field_starts[MAX_COLS];
    size_t field_lengths[MAX_COLS];
    size_t num_cols = table.cols.size();
    
    // 检查列数是否超过限制
    if (num_cols > MAX_COLS) {
        munmap(file_data, file_size);
        throw std::runtime_error("Table has too many columns (max: " + std::to_string(MAX_COLS) + ")");
    }
    
    // 预计算列信息以减少运行时开销
    int col_lens[MAX_COLS];
    for (size_t i = 0; i < num_cols; ++i) {
        col_lens[i] = table.cols[i].len;
    }
    
    // 当前批次和批次计数器
    std::shared_ptr<AsyncBatch> current_batch = std::make_shared<AsyncBatch>(BATCH_SIZE);
    size_t batch_record_count = 0;
    size_t total_processed = 0;
    
    // 逐行处理
    while (line_start < data_end) {
        // 使用strchr快速查找行结束
        line_end = std::strchr(line_start, '\n');
        if (!line_end) {
            line_end = data_end;
        }
        
        if (line_end == line_start) {
            // 空行，跳过
            line_start = line_end + 1;
            continue;
        }
        
        // 高性能字段解析
        size_t field_count = 0;
        char* field_start = line_start;
        char* pos = line_start;
        
        // 使用极致优化的SIMD加速逗号查找（如果行足够长且支持SSE2）
        #ifdef __SSE2__
        if (line_end - line_start >= 64 && field_count < num_cols - 1) {
            __m128i comma_vec = _mm_set1_epi8(',');
            char* simd_pos = line_start;
            char* simd_end = line_end - 63; // 处理更大的块
            
            // 激进预取策略：预取多个缓存行
            __builtin_prefetch(simd_pos + 64, 0, 3);
            __builtin_prefetch(simd_pos + 128, 0, 3);
            __builtin_prefetch(simd_pos + 192, 0, 3);
            
            while (simd_pos < simd_end && field_count < num_cols - 1) {
                // 并行处理四个128位向量以最大化吞吐量
                __m128i data1 = _mm_loadu_si128((__m128i*)simd_pos);
                __m128i data2 = _mm_loadu_si128((__m128i*)(simd_pos + 16));
                __m128i data3 = _mm_loadu_si128((__m128i*)(simd_pos + 32));
                __m128i data4 = _mm_loadu_si128((__m128i*)(simd_pos + 48));
                
                __m128i cmp1 = _mm_cmpeq_epi8(data1, comma_vec);
                __m128i cmp2 = _mm_cmpeq_epi8(data2, comma_vec);
                __m128i cmp3 = _mm_cmpeq_epi8(data3, comma_vec);
                __m128i cmp4 = _mm_cmpeq_epi8(data4, comma_vec);
                
                int mask1 = _mm_movemask_epi8(cmp1);
                int mask2 = _mm_movemask_epi8(cmp2);
                int mask3 = _mm_movemask_epi8(cmp3);
                int mask4 = _mm_movemask_epi8(cmp4);
                
                // 激进预取策略：预取更远的缓存行
                if (simd_pos + 256 < data_end) {
                    __builtin_prefetch(simd_pos + 256, 0, 3);
                    __builtin_prefetch(simd_pos + 320, 0, 3);
                }
                
                if (mask1 != 0) {
                    // 在第一个向量中找到逗号
                    int offset = __builtin_ctz(mask1);
                    pos = simd_pos + offset;
                    
                    if (pos < line_end) {
                        // 快速去除前后空格
                        char* start = field_start;
                        char* finish = pos - 1;
                        
                        // 优化的空格跳过 - 使用位运算加速
                        while (start <= finish && (*start <= ' ')) ++start;
                        while (finish >= start && (*finish <= ' ')) --finish;
                        
                        field_starts[field_count] = start;
                        field_lengths[field_count] = finish >= start ? finish - start + 1 : 0;
                        field_count++;
                        
                        field_start = pos + 1;
                        simd_pos = pos + 1;
                        continue;
                    }
                } else if (mask2 != 0) {
                    // 在第二个向量中找到逗号
                    int offset = __builtin_ctz(mask2);
                    pos = simd_pos + 16 + offset;
                    
                    if (pos < line_end) {
                        // 快速去除前后空格
                        char* start = field_start;
                        char* finish = pos - 1;
                        
                        // 优化的空格跳过 - 使用位运算加速
                        while (start <= finish && (*start <= ' ')) ++start;
                        while (finish >= start && (*finish <= ' ')) --finish;
                        
                        field_starts[field_count] = start;
                        field_lengths[field_count] = finish >= start ? finish - start + 1 : 0;
                        field_count++;
                        
                        field_start = pos + 1;
                        simd_pos = pos + 1;
                        continue;
                    }
                } else if (mask3 != 0) {
                    // 在第三个向量中找到逗号
                    int offset = __builtin_ctz(mask3);
                    pos = simd_pos + 32 + offset;
                    
                    if (pos < line_end) {
                        char* start = field_start;
                        char* finish = pos - 1;
                        
                        while (start <= finish && (*start <= ' ')) ++start;
                        while (finish >= start && (*finish <= ' ')) --finish;
                        
                        field_starts[field_count] = start;
                        field_lengths[field_count] = finish >= start ? finish - start + 1 : 0;
                        field_count++;
                        
                        field_start = pos + 1;
                        simd_pos = pos + 1;
                        continue;
                    }
                } else if (mask4 != 0) {
                    // 在第四个向量中找到逗号
                    int offset = __builtin_ctz(mask4);
                    pos = simd_pos + 48 + offset;
                    
                    if (pos < line_end) {
                        char* start = field_start;
                        char* finish = pos - 1;
                        
                        while (start <= finish && (*start <= ' ')) ++start;
                        while (finish >= start && (*finish <= ' ')) --finish;
                        
                        field_starts[field_count] = start;
                        field_lengths[field_count] = finish >= start ? finish - start + 1 : 0;
                        field_count++;
                        
                        field_start = pos + 1;
                        simd_pos = pos + 1;
                        continue;
                    }
                }
                
                simd_pos += 64; // 处理64字节块
            }
            pos = simd_pos;
        }
        #endif
        
        // 处理剩余部分（标量方式）
        while (pos <= line_end && field_count < num_cols) {
            if (pos == line_end || *pos == ',') {
                // 快速去除前后空格
                char* start = field_start;
                char* finish = pos - 1;
                
                while (start <= finish && (*start <= ' ')) ++start;
                while (finish >= start && (*finish <= ' ')) --finish;
                
                field_starts[field_count] = start;
                field_lengths[field_count] = finish >= start ? finish - start + 1 : 0;
                field_count++;
                
                field_start = pos + 1;
            }
            ++pos;
        }
        
        // 检查列数
        if (field_count != num_cols) {
            munmap(file_data, file_size);
            throw std::runtime_error("CSV column count does not match table schema");
        }
        
        // 获取记录缓冲区
        std::unique_ptr<char[]> record_buf = memory_pool.acquire();
        if (!record_buf) {
            // 池用完了，动态分配
            record_buf = std::make_unique<char[]>(record_size);
        }
        
        memset(record_buf.get(), 0, record_size);
        
        // 极速数据转换
        bool conversion_error = false;
        for (size_t i = 0; i < num_cols && !conversion_error; ++i) {
            // 边界检查
            if (i >= col_offsets.size() || i >= col_types.size()) {
                conversion_error = true;
                break;
            }
            
            char *dest = record_buf.get() + col_offsets[i];
            const char* src = field_starts[i];
            size_t len = field_lengths[i];
            
            // 检查源指针有效性
            if (src == nullptr || src < file_data || src >= file_data + file_size) {
                conversion_error = true;
                break;
            }
            
            switch (col_types[i]) {
                case TYPE_INT: {
                    if (len == 0) {
                        *reinterpret_cast<int*>(dest) = 0;
                        break;
                    }
                    
                    // 超快整数解析
                    int value = 0;
                    bool negative = false;
                    const char* p = src;
                    const char* p_end = src + len;
                    
                    if (p < p_end && *p == '-') {
                        negative = true;
                        ++p;
                    }
                    
                    // 展开循环提高性能
                    while (p + 3 < p_end) {
                        if (p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9' ||
                            p[2] < '0' || p[2] > '9' || p[3] < '0' || p[3] > '9') {
                            conversion_error = true;
                            break;
                        }
                        value = value * 10000 + (p[0] - '0') * 1000 + (p[1] - '0') * 100 + 
                               (p[2] - '0') * 10 + (p[3] - '0');
                        p += 4;
                    }
                    
                    while (p < p_end && !conversion_error) {
                        if (*p < '0' || *p > '9') {
                            conversion_error = true;
                            break;
                        }
                        value = value * 10 + (*p - '0');
                        ++p;
                    }
                    
                    if (negative) value = -value;
                    *reinterpret_cast<int*>(dest) = value;
                    break;
                }
                case TYPE_FLOAT: {
                    if (len == 0) {
                        *reinterpret_cast<float*>(dest) = 0.0f;
                        break;
                    }
                    
                    // 使用优化的fast_strtof函数进行浮点数解析
                    char temp_buffer[64]; // 临时缓冲区，足够存储大部分浮点数
                    size_t copy_len = std::min(len, sizeof(temp_buffer) - 1);
                    memcpy(temp_buffer, src, copy_len);
                    temp_buffer[copy_len] = '\0'; // 确保字符串以null结尾
                    
                    *reinterpret_cast<float*>(dest) = fast_strtof(temp_buffer);
                    break;
                }
                case TYPE_STRING: {
                    size_t copy_len = std::min(len, static_cast<size_t>(col_lens[i]));
                    if (copy_len > 0) {
                        // 使用更快的字符串拷贝
                        if (copy_len <= 8) {
                            // 小字符串直接拷贝
                            for (size_t j = 0; j < copy_len; ++j) {
                                dest[j] = src[j];
                            }
                        } else {
                            memcpy(dest, src, copy_len);
                        }
                    }
                    break;
                }
                default:
                    conversion_error = true;
                    break;
            }
        }
        
        if (conversion_error) {
            munmap(file_data, file_size);
            throw std::runtime_error("Data conversion error at record " + std::to_string(total_processed + 1) + 
                                   ", please check data format and column types");
        }
        
        // 准备索引键
        std::vector<std::unique_ptr<char[]>> record_index_keys;
        for (size_t idx_num = 0; idx_num < table.indexes.size(); ++idx_num) {
            const auto &index = table.indexes[idx_num];
            auto key = std::make_unique<char[]>(index.col_tot_len);
            
            int key_offset = 0;
            for (const auto &index_col : index.cols) {
                memcpy(key.get() + key_offset, record_buf.get() + index_col.offset, index_col.len);
                key_offset += index_col.len;
            }
            
            record_index_keys.push_back(std::move(key));
        }
        
        // 添加到当前批次
        current_batch->records.push_back(std::move(record_buf));
        current_batch->index_keys.push_back(std::move(record_index_keys));
        current_batch->rids.emplace_back();  // 占位符，将在插入时填充
        batch_record_count++;
        total_processed++;
        
        // 每处理10万条数据输出进度信息
        if (total_processed % 100000 == 0) {
            std::cout << "已处理 " << total_processed << " 条数据..." << std::endl;
        }
        
        // 检查是否需要提交当前批次
        if (batch_record_count >= BATCH_SIZE) {
            // 使用异步批量插入处理
            try {
                submit_batch(current_batch);
            } catch (const std::exception& e) {
                munmap(file_data, file_size);
                throw std::runtime_error("Batch submission error: " + std::string(e.what()));
            }
            
            // 创建新批次
            current_batch = std::make_shared<AsyncBatch>(BATCH_SIZE);
            batch_record_count = 0;
        }
        
        // 移动到下一行
        line_start = line_end + 1;
    }
    
    // 处理最后一个不完整的批次
    if (batch_record_count > 0) {
        try {
            submit_batch(current_batch);
        } catch (const std::exception& e) {
            munmap(file_data, file_size);
            throw std::runtime_error("Final batch submission error: " + std::string(e.what()));
        }
    }
    
    // 等待所有异步任务完成
     if (ENABLE_ASYNC && MAX_CONCURRENT_BATCHES > 1) {
         // 通知所有工作线程完成
         {
             std::lock_guard<std::mutex> lock(fallback_mutex);
             processing_complete.store(true);
         }
         queue_cv.notify_all();
         producer_cv.notify_all();
         
         // 等待所有工作线程完成
         for (auto& future : worker_futures) {
             try {
                 future.get();
             } catch (const std::exception& e) {
                 munmap(file_data, file_size);
                 throw std::runtime_error("Worker thread error: " + std::string(e.what()));
             }
         }
         
         // 检查是否有处理错误
         if (has_error.load()) {
             munmap(file_data, file_size);
             throw std::runtime_error("Async processing error: " + error_message);
         }
         
         // 确保所有工作线程都已退出
         while (active_workers.load() > 0) {
             std::this_thread::sleep_for(std::chrono::milliseconds(1));
         }
     }
    
    // 清理内存映射
    munmap(file_data, file_size);
    
    // 详细性能统计信息
    auto end_time = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);
    double records_per_second = duration.count() > 0 ? static_cast<double>(total_processed) / (duration.count() / 1000.0) : 0;
    double mb_per_second = duration.count() > 0 ? (file_size / 1024.0 / 1024.0) / (duration.count() / 1000.0) : 0;
    
    std::cout << "\n=== 高性能数据加载完成 ===" << std::endl;
    std::cout << "📊 处理统计:" << std::endl;
    std::cout << "  • 总记录数: " << total_processed << " 条" << std::endl;
    std::cout << "  • 文件大小: " << (file_size / 1024.0 / 1024.0) << " MB" << std::endl;
    std::cout << "  • 处理时间: " << duration.count() << " 毫秒" << std::endl;
    std::cout << "  • 记录处理速度: " << static_cast<int>(records_per_second) << " 记录/秒" << std::endl;
    std::cout << "  • 数据吞吐量: " << std::fixed << std::setprecision(2) << mb_per_second << " MB/秒" << std::endl;
    
    std::cout << "\n⚙️  优化配置:" << std::endl;
    std::cout << "  • 批次大小: " << BATCH_SIZE << " 条/批次" << std::endl;
    std::cout << "  • 处理模式: " << (ENABLE_ASYNC && MAX_CONCURRENT_BATCHES > 1 ? "异步并行处理" : "同步批量处理") << std::endl;
    std::cout << "  • 工作线程数: " << (ENABLE_ASYNC && MAX_CONCURRENT_BATCHES > 1 ? MAX_CONCURRENT_BATCHES : 1) << std::endl;
    std::cout << "  • 内存池大小: " << POOL_SIZE << " 个缓冲区" << std::endl;
    std::cout << "  • 队列容量: " << MAX_QUEUE_SIZE << " 个批次" << std::endl;
    std::cout << "  • 索引数量: " << index_handles.size() << " 个" << std::endl;
    std::cout << "  • SIMD优化: " << 
    #ifdef __SSE2__
    "启用 (SSE2)" << std::endl;
    #else
    "未启用" << std::endl;
    #endif
    
    // 性能统计完成
    
    std::cout << "==========================================\n" << std::endl;
}



/**
 * @description: 设置是否输出 output
 */
void SmManager::set_output_file(bool open_type) {
    if (open_type) {
        write_position_output = true;
    } else {
        write_position_output = false;
    }
}