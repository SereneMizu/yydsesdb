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

#include "index/ix.h"
#include "record/rm.h"
#include "record_printer.h"
#include "transaction/transaction_manager.h"
#include "common/config.h"  // 添加这个头文件以使用INVALID_PAGE_ID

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
    
    // 确保向量大小与批次大小匹配的方法
    void ensure_size() {
        if (rids.size() != records.size()) {
            Rid default_rid;
            default_rid.page_no = INVALID_PAGE_ID;
            default_rid.slot_no = -1;
            rids.resize(records.size(), default_rid);
        }
        if (index_keys.size() != records.size()) {
            index_keys.resize(records.size());
        }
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
    
    // 异步I/O配置 - 优化性能参数
    const size_t BATCH_SIZE = 5000;  // 增大批次大小以减少任务切换开销
    const size_t MAX_CONCURRENT_BATCHES = std::thread::hardware_concurrency() * 2;  // 基于CPU核心数动态设置
    
    // 启用高性能异步处理
    const bool ENABLE_ASYNC = true;  // 启用异步处理以提升性能
    
    // 高性能异步任务管理
    std::queue<std::future<void>> async_tasks;
    std::mutex queue_mutex;
    std::condition_variable queue_cv;
    std::atomic<size_t> active_tasks{0};
    std::atomic<bool> has_error{false};
    std::string error_message;
    
    // 资源保护互斥锁，使用更细粒度的锁策略
    std::mutex resource_mutex;
    
    // 线程池优化：预创建线程池以避免线程创建开销
    static thread_local bool thread_pool_initialized = false;
    if (!thread_pool_initialized) {
        // 这里可以初始化线程池，但由于std::async已经有内部优化，我们主要依赖其实现
        thread_pool_initialized = true;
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
    
    // 高性能线程安全内存池，减少内存分配开销
    const size_t POOL_SIZE = BATCH_SIZE * MAX_CONCURRENT_BATCHES * 2;  // 基于并发数动态计算池大小
    std::queue<std::unique_ptr<char[]>> record_pool;
    std::mutex pool_mutex;
    
    // 预填充内存池
    for (size_t i = 0; i < POOL_SIZE; ++i) {
        record_pool.emplace(std::make_unique<char[]>(record_size));
    }
    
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
    
    // 高性能异步批量插入函数
    auto async_batch_insert = [&](std::shared_ptr<AsyncBatch> batch) -> void {
        try {
            // 检查批次有效性
            if (!batch || batch->records.empty()) {
                active_tasks.fetch_sub(1);
                queue_cv.notify_one();
                return;
            }
            
            // 确保批次向量大小一致
            batch->ensure_size();
            
            // 快速获取资源句柄的本地副本，减少锁持有时间
            RmFileHandle* local_file_handle = nullptr;
            std::vector<IxIndexHandle*> local_index_handles;
            {
                std::lock_guard<std::mutex> resource_lock(resource_mutex);
                local_file_handle = file_handle;
                local_index_handles = index_handles;  // 复制句柄向量
            }
            
            // 检查文件句柄有效性
            if (!local_file_handle) {
                throw std::runtime_error("File handle is null for table: " + tab_name);
            }
            
            // 为每个批次创建独立的MVCC事务
            // Transaction* txn = txn_manager->begin(nullptr, log_manager);
            // Context* context = new Context(lock_manager, log_manager, txn, log_manager->get_log_buffer());
            
            // 高效批量插入记录
            const size_t batch_size = batch->records.size();
            
            // 确保RID向量大小与记录数量匹配
            if (batch->rids.size() != batch_size) {
                Rid default_rid;
                default_rid.page_no = INVALID_PAGE_ID;
                default_rid.slot_no = -1;
                batch->rids.resize(batch_size, default_rid);
            }
            
            for (size_t i = 0; i < batch_size; ++i) {
                // 检查记录有效性
                if (!batch->records[i]) {
                    throw std::runtime_error("Invalid record at index " + std::to_string(i));
                }
                
                try {
                    // 插入记录到表
                    Rid rid = local_file_handle->insert_record(batch->records[i].get(), nullptr);
                    
                    // 验证返回的RID是否有效
                    if (rid.page_no == INVALID_PAGE_ID || rid.page_no < 0) {
                        throw std::runtime_error("Invalid page number returned: " + std::to_string(rid.page_no));
                    }
                    
                    batch->rids[i] = rid;
                    
                    // 高效批量更新索引
                    if (i < batch->index_keys.size()) {
                        const auto& record_index_keys = batch->index_keys[i];
                        const size_t num_indexes = std::min(local_index_handles.size(), record_index_keys.size());
                        
                        for (size_t j = 0; j < num_indexes; ++j) {
                            if (record_index_keys[j] && local_index_handles[j]) {
                                try {
                                    local_index_handles[j]->insert_entry(record_index_keys[j].get(), rid, nullptr);
                                } catch (const std::exception& idx_e) {
                                    throw std::runtime_error("Index insertion failed for index " + std::to_string(j) + ": " + idx_e.what());
                                }
                            }
                        }
                    }
                } catch (const std::exception& rec_e) {
                    throw std::runtime_error("Record insertion failed at index " + std::to_string(i) + ": " + rec_e.what());
                }
            }
            
            // 提交事务
            // txn_manager->commit(txn, log_manager);
            // delete context;
            
        } catch (const std::exception& e) {
            has_error.store(true);
            std::lock_guard<std::mutex> lock(queue_mutex);
            error_message = "Async insertion error: " + std::string(e.what());
            queue_cv.notify_all();
        } catch (...) {
            has_error.store(true);
            std::lock_guard<std::mutex> lock(queue_mutex);
            error_message = "Unknown error in async batch insert";
            queue_cv.notify_all();
        }
        
        // 归还内存缓冲区到池中
        {
            std::lock_guard<std::mutex> lock(pool_mutex);
            for (auto& record : batch->records) {
                if (record) {
                    record_pool.emplace(std::move(record));
                }
            }
        }
        
        active_tasks.fetch_sub(1);
        queue_cv.notify_one();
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
        
        // 使用SIMD加速逗号查找（如果行足够长且支持SSE2）
        #ifdef __SSE2__
        if (line_end - line_start >= 16 && field_count < num_cols - 1) {
            __m128i comma_vec = _mm_set1_epi8(',');
            char* simd_pos = line_start;
            char* simd_end = line_end - 15;
            
            while (simd_pos < simd_end && field_count < num_cols - 1) {
                __m128i data = _mm_loadu_si128((__m128i*)simd_pos);
                __m128i cmp = _mm_cmpeq_epi8(data, comma_vec);
                int mask = _mm_movemask_epi8(cmp);
                
                if (mask != 0) {
                    // 找到逗号，处理字段
                    int offset = __builtin_ctz(mask);
                    pos = simd_pos + offset;
                    
                    // 边界检查
                    if (pos >= line_end) {
                        break;
                    }
                    
                    // 快速去除前后空格
                    char* start = field_start;
                    char* finish = pos - 1;
                    
                    // 优化的空格跳过
                    while (start <= finish && (*start <= ' ')) ++start;
                    while (finish >= start && (*finish <= ' ')) --finish;
                    
                    field_starts[field_count] = start;
                    field_lengths[field_count] = finish >= start ? finish - start + 1 : 0;
                    field_count++;
                    
                    field_start = pos + 1;
                    simd_pos = pos + 1;
                } else {
                    simd_pos += 16;
                }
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
        std::unique_ptr<char[]> record_buf;
        {
            std::lock_guard<std::mutex> lock(pool_mutex);
            if (!record_pool.empty()) {
                record_buf = std::move(record_pool.front());
                record_pool.pop();
            }
        }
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
        Rid default_rid;
        default_rid.page_no = INVALID_PAGE_ID;
        default_rid.slot_no = -1;
        current_batch->rids.push_back(default_rid);  // 使用有效的初始值而不是默认构造
        batch_record_count++;
        total_processed++;
        
        // 每处理10万条数据输出进度信息
        if (total_processed % 100000 == 0) {
            std::cout << "已处理 " << total_processed << " 条数据..." << std::endl;
        }
        
        // 检查是否需要提交当前批次
        if (batch_record_count >= BATCH_SIZE) {
            if (ENABLE_ASYNC) {
                // 异步处理
                std::unique_lock<std::mutex> lock(queue_mutex);
                queue_cv.wait(lock, [&] { 
                    return active_tasks.load() < MAX_CONCURRENT_BATCHES || has_error.load(); 
                });
                
                if (has_error.load()) {
                    munmap(file_data, file_size);
                    throw std::runtime_error("Async insertion error: " + error_message);
                }
                
                // 高性能异步任务启动
                active_tasks.fetch_add(1);
                auto future = std::async(std::launch::async | std::launch::deferred, async_batch_insert, current_batch);
                async_tasks.push(std::move(future));
            } else {
                // 同步处理
                try {
                    for (size_t i = 0; i < current_batch->records.size(); ++i) {
                        // 插入记录
                        current_batch->rids[i] = file_handle->insert_record(current_batch->records[i].get(), nullptr);
                        
                        // 更新索引
                        for (size_t j = 0; j < index_handles.size(); ++j) {
                            index_handles[j]->insert_entry(current_batch->index_keys[i][j].get(), current_batch->rids[i], nullptr);
                        }
                    }
                    
                    // 归还内存缓冲区到池中
                    {
                        std::lock_guard<std::mutex> lock(pool_mutex);
                        for (auto& record : current_batch->records) {
                            if (record) {
                                record_pool.emplace(std::move(record));
                            }
                        }
                    }
                } catch (const std::exception& e) {
                    munmap(file_data, file_size);
                    throw std::runtime_error("Sync insertion error: " + std::string(e.what()));
                }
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
        if (ENABLE_ASYNC) {
            // 异步处理最后一个批次
            std::unique_lock<std::mutex> lock(queue_mutex);
            queue_cv.wait(lock, [&] { 
                return active_tasks.load() < MAX_CONCURRENT_BATCHES || has_error.load(); 
            });
            
            if (has_error.load()) {
                munmap(file_data, file_size);
                throw std::runtime_error("Async insertion error: " + error_message);
            }
            
            // 启动最后一个高性能异步任务
            active_tasks.fetch_add(1);
            auto future = std::async(std::launch::async | std::launch::deferred, async_batch_insert, current_batch);
            async_tasks.push(std::move(future));
        } else {
            // 同步处理最后一个批次
            try {
                for (size_t i = 0; i < current_batch->records.size(); ++i) {
                     // 插入记录
                     current_batch->rids[i] = file_handle->insert_record(current_batch->records[i].get(), nullptr);
                     
                     // 更新索引
                     for (size_t j = 0; j < index_handles.size(); ++j) {
                         index_handles[j]->insert_entry(current_batch->index_keys[i][j].get(), current_batch->rids[i], nullptr);
                     }
                 }
                 
                 // 归还内存缓冲区到池中
                 {
                     std::lock_guard<std::mutex> lock(pool_mutex);
                     for (auto& record : current_batch->records) {
                         if (record) {
                             record_pool.emplace(std::move(record));
                         }
                     }
                 }
            } catch (const std::exception& e) {
                munmap(file_data, file_size);
                throw std::runtime_error("Sync insertion error: " + std::string(e.what()));
            }
        }
    }
    
    // 只有在异步模式下才等待异步任务完成
    if (ENABLE_ASYNC) {
        // 等待所有异步任务完成
        while (!async_tasks.empty()) {
            auto& future = async_tasks.front();
            try {
                future.get();  // 等待任务完成并检查异常
            } catch (const std::exception& e) {
                // 清理剩余任务
                while (!async_tasks.empty()) {
                    async_tasks.pop();
                }
                munmap(file_data, file_size);
                throw std::runtime_error("Async insertion failed: " + std::string(e.what()));
            }
            async_tasks.pop();
        }
        
        // 最终检查是否有错误
        if (has_error.load()) {
            munmap(file_data, file_size);
            throw std::runtime_error("Async insertion error: " + error_message);
        }
    }
    
    // 清理内存映射
    munmap(file_data, file_size);
    
    // 性能统计信息
     auto end_time = std::chrono::high_resolution_clock::now();
     auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);
     double records_per_second = duration.count() > 0 ? static_cast<double>(total_processed) / (duration.count() / 1000.0) : 0;
     
     std::cout << "=== 数据加载完成 ===" << std::endl;
     std::cout << "总记录数: " << total_processed << std::endl;
     std::cout << "处理时间: " << duration.count() << " 毫秒" << std::endl;
     std::cout << "处理速度: " << static_cast<int>(records_per_second) << " 记录/秒" << std::endl;
     std::cout << "批次大小: " << BATCH_SIZE << std::endl;
     std::cout << "最大并发数: " << MAX_CONCURRENT_BATCHES << std::endl;
     std::cout << "异步模式: " << (ENABLE_ASYNC ? "启用" : "禁用") << std::endl;
     std::cout << "内存池大小: " << POOL_SIZE << std::endl;
     std::cout << "索引数量: " << index_handles.size() << std::endl;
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