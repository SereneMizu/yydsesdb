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
#include <immintrin.h>  // SIMD支持
#include <cstring>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <vector>
#include <atomic>
#include <iostream>
#include <queue>

#include "index/ix.h"
#include "record/rm.h"
#include "record_printer.h"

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
void SmManager::load_data(const std::string &tab_name, const std::string &path) {
    // 检查表是否存在
    if (!db_.is_table(tab_name)) {
        throw TableNotFoundError(tab_name);
    }

    // 获取表的元数据
    TabMeta &table = db_.get_table(tab_name);
    auto file_handle = fhs_.at(tab_name).get();

    // --- 高性能异步I/O设置 ---
    const size_t BUFFER_SIZE = 16 * 1024 * 1024; // 16MB缓冲区，进一步增大
    const int NUM_BUFFERS = 8; // 增加缓冲区数量到8个
    const size_t BATCH_SIZE = 5000; // 增大批量插入大小到5000
    const int NUM_WORKER_THREADS = std::thread::hardware_concurrency(); // 使用所有CPU核心
    
    std::vector<std::vector<char>> buffers(NUM_BUFFERS, std::vector<char>(BUFFER_SIZE));
    std::vector<size_t> buffer_sizes(NUM_BUFFERS);
    std::mutex read_mtx, insert_mtx;
    std::condition_variable cv_producer, cv_consumer;
    std::atomic<int> read_idx(0);
    std::atomic<int> process_idx(0);
    std::atomic<bool> done_reading(false);
    
    // 数据处理队列结构
    struct ParsedLine {
        std::unique_ptr<char[]> line_data;
        size_t line_length;
        
        ParsedLine() = default;
        ParsedLine(char* data, size_t len) : line_length(len) {
            line_data = std::make_unique<char[]>(len + 1);
            memcpy(line_data.get(), data, len);
            line_data[len] = '\0';
        }
        
        // 拷贝构造函数
        ParsedLine(const ParsedLine& other) : line_length(other.line_length) {
            if (other.line_data) {
                line_data = std::make_unique<char[]>(line_length + 1);
                memcpy(line_data.get(), other.line_data.get(), line_length + 1);
            }
        }
        
        // 拷贝赋值运算符
        ParsedLine& operator=(const ParsedLine& other) {
            if (this != &other) {
                line_length = other.line_length;
                if (other.line_data) {
                    line_data = std::make_unique<char[]>(line_length + 1);
                    memcpy(line_data.get(), other.line_data.get(), line_length + 1);
                } else {
                    line_data.reset();
                }
            }
            return *this;
        }
        
        // 移动构造函数
        ParsedLine(ParsedLine&& other) noexcept 
            : line_data(std::move(other.line_data)), line_length(other.line_length) {}
            
        // 移动赋值运算符
        ParsedLine& operator=(ParsedLine&& other) noexcept {
            if (this != &other) {
                line_data = std::move(other.line_data);
                line_length = other.line_length;
            }
            return *this;
        }
    };
    
    // 批量插入队列
    struct BatchRecord {
        std::unique_ptr<char[]> data;
        std::vector<std::unique_ptr<char[]>> index_keys;
        
        // 默认构造函数
        BatchRecord() = default;
        
        // 参数构造函数
        BatchRecord(std::unique_ptr<char[]> record_data, std::vector<std::unique_ptr<char[]>> keys)
            : data(std::move(record_data)), index_keys(std::move(keys)) {}
        
        // 移动构造函数
        BatchRecord(BatchRecord&& other) noexcept
            : data(std::move(other.data)), index_keys(std::move(other.index_keys)) {}
        
        // 移动赋值操作符
        BatchRecord& operator=(BatchRecord&& other) noexcept {
            if (this != &other) {
                data = std::move(other.data);
                index_keys = std::move(other.index_keys);
            }
            return *this;
        }
        
        // 禁用拷贝构造和拷贝赋值
        BatchRecord(const BatchRecord&) = delete;
        BatchRecord& operator=(const BatchRecord&) = delete;
    };
    
    // 多线程队列
    std::queue<ParsedLine> parse_queue;
    std::vector<BatchRecord> batch_queue;
    std::mutex parse_mtx, batch_mtx;
    std::condition_variable cv_parse, cv_batch;
    batch_queue.reserve(BATCH_SIZE);
    
    // 进度计数器
    std::atomic<long long> total_records_processed(0);
    const long long PROGRESS_INTERVAL = 100000; // 每10万条记录输出一次

    // --- 高性能异步读取生产者线程 ---
    auto producer = [&]() {
        int fd = open(path.c_str(), O_RDONLY);
        if (fd == -1) {
            perror("Failed to open file in producer");
            done_reading = true;
            cv_consumer.notify_all();
            return;
        }

        // 启用预读优化和大页面支持
        posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL);
        posix_fadvise(fd, 0, 0, POSIX_FADV_WILLNEED);

        // 跳过CSV文件的第一行（表头）
        char c;
        while (read(fd, &c, 1) > 0 && c != '\n');

        while (true) {
            std::unique_lock<std::mutex> lock(read_mtx);
            cv_producer.wait(lock, [&]() { return (read_idx.load() - process_idx.load()) < NUM_BUFFERS; });

            int current_buf_idx = read_idx.load() % NUM_BUFFERS;
            ssize_t bytes_read = read(fd, buffers[current_buf_idx].data(), BUFFER_SIZE);

            if (bytes_read <= 0) {
                done_reading = true;
                cv_consumer.notify_all();
                break;
            }

            buffer_sizes[current_buf_idx] = bytes_read;
            read_idx++;
            lock.unlock();
            cv_consumer.notify_all();
        }
        close(fd);
    };

    // 启动生产者线程
    std::thread producer_thread(producer);

    // --- 计算记录大小和列信息 ---
    int record_size = 0;
    std::vector<int> col_offsets;
    std::vector<ColType> col_types;
    for (const auto &col : table.cols) {
        col_offsets.push_back(col.offset);
        col_types.push_back(col.type);
        record_size += col.len;
    }

    // 预先获取所有索引句柄
    std::vector<IxIndexHandle*> index_handles;
    for (const auto &index : table.indexes) {
        index_handles.emplace_back(ihs_.at(ix_manager_->get_index_name(tab_name, index.cols)).get());
    }

    // --- 多线程数据解析工作线程 ---
    std::atomic<bool> done_parsing(false);
    std::atomic<int> active_workers(0);
    
    // 内存池优化 - 每个线程独立的内存池
    thread_local std::vector<std::unique_ptr<char[]>> thread_record_pool;
    thread_local size_t thread_pool_index = 0;
    const size_t THREAD_POOL_SIZE = 1000;
    
    auto data_worker = [&](int worker_id) {
        // 初始化线程本地内存池
        thread_record_pool.resize(THREAD_POOL_SIZE);
        for (size_t i = 0; i < THREAD_POOL_SIZE; ++i) {
            thread_record_pool[i] = std::make_unique<char[]>(record_size);
        }
        
        const size_t MAX_COLS = 64;
        const char* field_starts[MAX_COLS];
        size_t field_lengths[MAX_COLS];
        
        while (!done_parsing.load() || !parse_queue.empty()) {
            ParsedLine line_data;
            bool has_data = false;
            
            {
                std::unique_lock<std::mutex> lock(parse_mtx);
                if (!parse_queue.empty()) {
                    line_data = parse_queue.front();
                    parse_queue.pop();
                    has_data = true;
                }
            }
            
            if (has_data) {
                active_workers.fetch_add(1);
                
                // 安全的CSV解析逻辑
                std::string line_str(line_data.line_data.get(), line_data.line_length);
                std::vector<std::string> fields;
                std::stringstream ss(line_str);
                std::string field;
                
                // 解析CSV字段
                while (std::getline(ss, field, ',')) {
                    // 去除前后空格
                    size_t start = field.find_first_not_of(" \t\r\n");
                    size_t end = field.find_last_not_of(" \t\r\n");
                    if (start != std::string::npos && end != std::string::npos) {
                        field = field.substr(start, end - start + 1);
                    } else {
                        field.clear();
                    }
                    fields.push_back(field);
                }
                
                if (fields.size() == table.cols.size()) {
                    auto record_data = std::make_unique<char[]>(record_size);
                    memset(record_data.get(), 0, record_size);
                    
                    // 数据转换
                    for (size_t i = 0; i < table.cols.size(); ++i) {
                        const auto& col = table.cols[i];
                        const std::string& value = fields[i];
                        
                        if (col.type == TYPE_INT) {
                            int val = value.empty() ? 0 : std::stoi(value);
                            memcpy(record_data.get() + col.offset, &val, sizeof(int));
                        } else if (col.type == TYPE_FLOAT) {
                            float val = value.empty() ? 0.0f : std::stof(value);
                            memcpy(record_data.get() + col.offset, &val, sizeof(float));
                        } else if (col.type == TYPE_STRING) {
                            size_t len_to_copy = std::min(value.length(), (size_t)col.len);
                            if (len_to_copy > 0) {
                                memcpy(record_data.get() + col.offset, value.c_str(), len_to_copy);
                            }
                        }
                    }
                    
                    // 准备索引键
                    std::vector<std::unique_ptr<char[]>> current_index_keys;
                    for (const auto &index : table.indexes) {
                        int key_size = 0;
                        for (const auto &col_meta : index.cols) {
                            key_size += col_meta.len;
                        }
                        
                        auto key_data = std::make_unique<char[]>(key_size);
                        int offset = 0;
                        for (const auto &col_meta : index.cols) {
                            memcpy(key_data.get() + offset, record_data.get() + col_meta.offset, col_meta.len);
                            offset += col_meta.len;
                        }
                        current_index_keys.push_back(std::move(key_data));
                    }
                    
                    // 添加到批量队列
                    {
                        std::lock_guard<std::mutex> lock(batch_mtx);
                        batch_queue.emplace_back(std::move(record_data), std::move(current_index_keys));
                        
                        if (batch_queue.size() >= BATCH_SIZE) {
                            cv_batch.notify_one();
                        }
                    }
                }
                
                active_workers.fetch_sub(1);
            } else {
                std::this_thread::sleep_for(std::chrono::microseconds(50));
            }
        }
    };
    
    // --- 批量插入工作线程 ---
    std::atomic<bool> batch_processing(false);
    auto batch_inserter = [&]() {
        while (!done_parsing.load() || !batch_queue.empty() || active_workers.load() > 0) {
            std::vector<BatchRecord> local_batch;
            {
                std::unique_lock<std::mutex> lock(batch_mtx);
                cv_batch.wait_for(lock, std::chrono::milliseconds(10), [&]() { 
                    return batch_queue.size() >= BATCH_SIZE || (done_parsing.load() && active_workers.load() == 0); 
                });
                
                if (!batch_queue.empty()) {
                    local_batch = std::move(batch_queue);
                    batch_queue.clear();
                    batch_queue.reserve(BATCH_SIZE);
                }
            }
            
            if (!local_batch.empty()) {
                batch_processing = true;
                for (auto& record : local_batch) {
                    Rid rid = file_handle->insert_record(record.data.get(), nullptr);
                    
                    for (size_t i = 0; i < index_handles.size(); ++i) {
                        index_handles[i]->insert_entry(record.index_keys[i].get(), rid, nullptr);
                    }
                    
                    // 更新进度计数器
                    long long current_count = total_records_processed.fetch_add(1) + 1;
                    if (current_count % PROGRESS_INTERVAL == 0) {
                        std::cout << "已处理 " << current_count << " 条记录..." << std::endl;
                    }
                }
                batch_processing = false;
            }
        }
    };
    
    // 启动多个数据解析工作线程
    std::vector<std::thread> worker_threads;
    for (int i = 0; i < NUM_WORKER_THREADS; ++i) {
        worker_threads.emplace_back(data_worker, i);
    }
    
    // 启动批量插入工作线程
    std::thread inserter_thread(batch_inserter);

    // --- 内存池和解析变量 ---
    const size_t POOL_SIZE = 5000;
    std::vector<std::unique_ptr<char[]>> record_pool(POOL_SIZE);
    for (size_t i = 0; i < POOL_SIZE; ++i) {
        record_pool[i] = std::make_unique<char[]>(record_size);
    }
    size_t pool_index = 0;
    
    const size_t MAX_COLS = 64;
    const char* field_starts[MAX_COLS];
    size_t field_lengths[MAX_COLS];
    size_t num_cols = table.cols.size();
    int col_lens[MAX_COLS];
    for (size_t i = 0; i < num_cols; ++i) {
        col_lens[i] = table.cols[i].len;
    }



    // 内存安全的行处理函数
    auto safe_process_line = [&](const std::string& line_str) {
        if (line_str.empty()) return;
        
        std::vector<std::string> fields;
        std::stringstream ss(line_str);
        std::string field;
        
        // 安全的CSV解析
        while (std::getline(ss, field, ',')) {
            // 去除前后空格
            size_t start = field.find_first_not_of(" \t\r\n");
            size_t end = field.find_last_not_of(" \t\r\n");
            if (start != std::string::npos && end != std::string::npos) {
                field = field.substr(start, end - start + 1);
            } else {
                field.clear();
            }
            fields.push_back(field);
        }
        
        if (fields.size() != table.cols.size()) return;
        
        // 创建记录数据
        auto record_data = std::make_unique<char[]>(record_size);
        memset(record_data.get(), 0, record_size);
        
        // 数据转换
        for (size_t i = 0; i < table.cols.size(); ++i) {
            const auto& col = table.cols[i];
            const std::string& value = fields[i];
            
            if (col.type == TYPE_INT) {
                int val = value.empty() ? 0 : std::stoi(value);
                memcpy(record_data.get() + col.offset, &val, sizeof(int));
            } else if (col.type == TYPE_FLOAT) {
                float val = value.empty() ? 0.0f : std::stof(value);
                memcpy(record_data.get() + col.offset, &val, sizeof(float));
            } else if (col.type == TYPE_STRING) {
                size_t len_to_copy = std::min(value.length(), (size_t)col.len);
                if (len_to_copy > 0) {
                    memcpy(record_data.get() + col.offset, value.c_str(), len_to_copy);
                }
                // 剩余部分已经通过memset清零
            }
        }
        
        // 准备索引键
        std::vector<std::unique_ptr<char[]>> current_index_keys;
        for (const auto &index : table.indexes) {
            int key_size = 0;
            for (const auto &col_meta : index.cols) {
                key_size += col_meta.len;
            }
            
            auto key_data = std::make_unique<char[]>(key_size);
            int offset = 0;
            for (const auto &col_meta : index.cols) {
                memcpy(key_data.get() + offset, record_data.get() + col_meta.offset, col_meta.len);
                offset += col_meta.len;
            }
            current_index_keys.push_back(std::move(key_data));
        }
        
        // 添加到批量队列
        {
            std::lock_guard<std::mutex> lock(batch_mtx);
            batch_queue.emplace_back(std::move(record_data), std::move(current_index_keys));
            
            if (batch_queue.size() >= BATCH_SIZE) {
                cv_batch.notify_one();
            }
        }
    };

    std::string partial_line_buffer; // 处理跨缓冲区的行

    while (true) {
        std::unique_lock<std::mutex> lock(read_mtx);
        cv_consumer.wait(lock, [&]() { return process_idx < read_idx || done_reading; });

        if (process_idx == read_idx && done_reading) {
            break;
        }

        int current_buf_idx = process_idx % NUM_BUFFERS;
        char* buffer_data = buffers[current_buf_idx].data();
        size_t buffer_size = buffer_sizes[current_buf_idx];
        lock.unlock();

        char* data_ptr = buffer_data;
        size_t remaining_size = buffer_size;

        if (!partial_line_buffer.empty()) {
            char* newline_pos = (char*)memchr(data_ptr, '\n', remaining_size);
            if (newline_pos) {
                size_t len = newline_pos - data_ptr;
                partial_line_buffer.append(data_ptr, len);
                safe_process_line(partial_line_buffer);
                partial_line_buffer.clear();
                data_ptr = newline_pos + 1;
                remaining_size -= (len + 1);
            } else {
                partial_line_buffer.append(data_ptr, remaining_size);
                process_idx++;
                cv_producer.notify_one();
                continue;
            }
        }

        while (remaining_size > 0) {
            char* newline_pos = (char*)memchr(data_ptr, '\n', remaining_size);
            if (newline_pos) {
                size_t len = newline_pos - data_ptr;
                // 安全地处理行数据
                std::string line_str(data_ptr, len);
                safe_process_line(line_str);
                data_ptr = newline_pos + 1;
                remaining_size -= (len + 1);
            } else {
                partial_line_buffer.assign(data_ptr, remaining_size);
                break;
            }
        }

        process_idx++;
        cv_producer.notify_one();
    }

    // 处理缓冲区中剩余的最后一行（如果没有换行符）
    if (!partial_line_buffer.empty()) {
        safe_process_line(partial_line_buffer);
    }

    // 标记解析完成
    done_parsing = true;
    cv_parse.notify_all();

    // 等待所有工作线程完成
    for (auto& worker : worker_threads) {
        worker.join();
    }

    producer_thread.join();
    inserter_thread.join();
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