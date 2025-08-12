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

#include <execution/executor_insert.h>
#include <fcntl.h>
#include <immintrin.h>  // SIMD支持
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <climits>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "index/ix.h"
#include "record/rm.h"
#include "record_printer.h"

// 定义全局变量
bool write_position_output = true;

struct ValueHasher {
    std::size_t operator()(const Value& val) const {
        return val.hash();
    }
};
struct ValueEqualTo {
    bool operator()(const Value& a, const Value& b) const {
        return a == b;
    }
};

// 高性能浮点数解析函数
static float fast_strtof(const char *p) {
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
    tab.num_rows = 0;
    for (auto &col_def : col_defs) {
        ColMeta col = {.tab_name = tab_name,
                       .name = col_def.name,
                       .type = col_def.type,
                       .len = col_def.len,
                       .offset = curr_offset,
                       .index = false};
        col.num_distinct = 1;
        curr_offset += col_def.len;
        tab.cols.push_back(col);
    }
    // Create & open record file
    int record_size = curr_offset;  // record_size就是col meta所占的大小（表的元数据也是以记录的形式进行存储的）
    rm_manager_->create_file(tab_name, record_size);
    db_.tabs_[tab_name] = tab;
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
        auto curRecord = fileHanlder->get_record(indexScan.rid(), nullptr);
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

// int SmManager::get_table_cardinality(const std::string &tab_name) {
//     if (db_.tabs_.find(tab_name) == db_.tabs_.end()) {
//         throw TableNotFoundError(tab_name);
//     }

//     auto it = fhs_.find(tab_name);
//     if (it == fhs_.end()) {
//         throw InternalError("File handle for table " + tab_name + " not found in cache.");
//     }
//     RmFileHandle *file_handle = it->second.get();

//     RmFileHdr file_hdr = file_handle->get_file_hdr();

//     int total_records = 0;
//     for (int page_no = RM_FIRST_RECORD_PAGE; page_no < file_hdr.num_pages; ++page_no) {
//         RmPageHandle page_handle = file_handle->fetch_page_handle(page_no);

//         total_records += page_handle.page_hdr->num_records;

//         buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);
//     }

//     return total_records;
// }
int SmManager::get_table_cardinality(const std::string &tab_name) {
    if (db_.tabs_.find(tab_name) == db_.tabs_.end()) {
        throw TableNotFoundError(tab_name);
    }
    // 直接从元数据缓存中返回行数
    return db_.get_table(tab_name).num_rows;
}

void SmManager::load_data(const std::string &tab_name, const std::string &path) {
    // 检查表是否存在
    if (!db_.is_table(tab_name)) {
        throw TableNotFoundError(tab_name);
    }

    // 获取表的元数据
    TabMeta &table = db_.get_table(tab_name);
    auto file_handle = fhs_.at(tab_name).get();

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
    char *file_data = static_cast<char *>(mmap(nullptr, file_size, PROT_READ, MAP_PRIVATE, fd, 0));
    if (file_data == MAP_FAILED) {
        close(fd);

        throw std::runtime_error("Cannot mmap file: " + path);
    }

    // 关闭文件描述符（mmap后不再需要）
    close(fd);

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

    // 内存池预分配
    const size_t POOL_SIZE = 10000;
    std::vector<std::unique_ptr<char[]>> record_pool;
    record_pool.reserve(POOL_SIZE);
    for (size_t i = 0; i < POOL_SIZE; ++i) {
        record_pool.emplace_back(std::make_unique<char[]>(record_size));
    }
    size_t pool_index = 0;

    // 预先获取所有索引句柄，避免重复查找
    std::vector<IxIndexHandle *> index_handles;
    std::vector<std::unique_ptr<char[]>> index_keys;
    for (const auto &index : table.indexes) {
        index_handles.emplace_back(ihs_.at(ix_manager_->get_index_name(tab_name, index.cols)).get());
        index_keys.emplace_back(std::make_unique<char[]>(index.col_tot_len));
    }

    // 使用strchr快速跳过第一行（表头）
    char *line_start = file_data;
    char *line_end = std::strchr(line_start, '\n');
    if (line_end) {
        line_start = line_end + 1;
    }

    char *data_end = file_data + file_size;

    int inserted_count = 0;

    // 预分配固定大小字段缓冲区，避免动态分配
    const size_t MAX_COLS = 64;  // 假设最多64列
    const char *field_starts[MAX_COLS];
    size_t field_lengths[MAX_COLS];
    size_t num_cols = table.cols.size();

    // 预计算列信息以减少运行时开销
    int col_lens[MAX_COLS];
    for (size_t i = 0; i < num_cols; ++i) {
        col_lens[i] = table.cols[i].len;
    }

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
        char *field_start = line_start;
        char *pos = line_start;

        // 使用SIMD加速逗号查找（如果行足够长）
        if (line_end - line_start >= 16) {
            __m128i comma_vec = _mm_set1_epi8(',');
            char *simd_pos = line_start;
            char *simd_end = line_end - 15;

            while (simd_pos < simd_end && field_count < num_cols - 1) {
                __m128i data = _mm_loadu_si128((__m128i *)simd_pos);
                __m128i cmp = _mm_cmpeq_epi8(data, comma_vec);
                int mask = _mm_movemask_epi8(cmp);

                if (mask != 0) {
                    // 找到逗号，处理字段
                    int offset = __builtin_ctz(mask);
                    pos = simd_pos + offset;

                    // 快速去除前后空格
                    char *start = field_start;
                    char *finish = pos - 1;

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

        // 处理剩余部分（标量方式）
        while (pos <= line_end && field_count < num_cols) {
            if (pos == line_end || *pos == ',') {
                // 快速去除前后空格
                char *start = field_start;
                char *finish = pos - 1;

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
        char *record_buf;
        if (pool_index < record_pool.size()) {
            record_buf = record_pool[pool_index].get();
            ++pool_index;
        } else {
            // 池用完了，动态分配
            record_buf = new char[record_size];
        }

        memset(record_buf, 0, record_size);

        // 极速数据转换
        bool conversion_error = false;
        for (size_t i = 0; i < num_cols && !conversion_error; ++i) {
            char *dest = record_buf + col_offsets[i];
            const char *src = field_starts[i];
            size_t len = field_lengths[i];

            switch (col_types[i]) {
                case TYPE_INT: {
                    // 先初始化为0，确保即使解析失败也有默认值
                    *reinterpret_cast<int *>(dest) = 0;

                    if (len == 0) {
                        break;
                    }

                    // 修复整数解析逻辑
                    int value = 0;
                    bool negative = false;
                    const char *p = src;
                    const char *p_end = src + len;

                    if (p < p_end && *p == '-') {
                        negative = true;
                        ++p;
                    } else if (p < p_end && *p == '+') {
                        ++p;
                    }

                    // 简化的整数解析，避免复杂的优化导致错误
                    while (p < p_end && !conversion_error) {
                        if (*p < '0' || *p > '9') {
                            conversion_error = true;
                            break;
                        }

                        // 检查溢出
                        if (value > (INT_MAX - (*p - '0')) / 10) {
                            conversion_error = true;
                            break;
                        }

                        value = value * 10 + (*p - '0');
                        ++p;
                    }

                    // 只有在没有错误的情况下才设置值
                    if (!conversion_error) {
                        if (negative) value = -value;
                        *reinterpret_cast<int *>(dest) = value;
                    }
                    break;
                }
                case TYPE_FLOAT: {
                    // 先初始化为0.0f，确保即使解析失败也有默认值
                    *reinterpret_cast<float *>(dest) = 0.0f;

                    if (len == 0) {
                        break;
                    }

                    // 使用优化的fast_strtof函数进行浮点数解析
                    char temp_buffer[64];  // 临时缓冲区，足够存储大部分浮点数
                    size_t copy_len = std::min(len, sizeof(temp_buffer) - 1);
                    memcpy(temp_buffer, src, copy_len);
                    temp_buffer[copy_len] = '\0';  // 确保字符串以null结尾

                    try {
                        *reinterpret_cast<float *>(dest) = fast_strtof(temp_buffer);
                    } catch (...) {
                        // 如果解析失败，保持默认值0.0f
                        conversion_error = true;
                    }
                    break;
                }
                case TYPE_STRING: {
                    // 先清零整个字符串字段，确保没有垃圾数据
                    memset(dest, 0, col_lens[i]);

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
            if (pool_index <= record_pool.size()) {
                --pool_index;  // 归还到池中
            } else {
                delete[] record_buf;
            }
            munmap(file_data, file_size);
            throw std::runtime_error("Data conversion error");
        }

        // 直接插入记录
        try {
            Rid rid = file_handle->insert_record(record_buf, nullptr);
            
            inserted_count++;

            // 使用预先获取的索引句柄更新索引
            for (size_t idx_num = 0; idx_num < table.indexes.size(); ++idx_num) {
                const auto &index = table.indexes[idx_num];

                char *key = index_keys[idx_num].get();
                int key_offset = 0;
                for (const auto &index_col : index.cols) {
                    memcpy(key + key_offset, record_buf + index_col.offset, index_col.len);
                    key_offset += index_col.len;
                }

                index_handles[idx_num]->insert_entry(key, rid, nullptr);
            }
        } catch (const std::exception &e) {
            if (pool_index <= record_pool.size()) {
                --pool_index;
            } else {
                delete[] record_buf;
            }
            munmap(file_data, file_size);
            throw std::runtime_error("Error inserting record: " + std::string(e.what()));
        }

        // 归还缓冲区到池中
        if (pool_index <= record_pool.size()) {
            --pool_index;
        } else {
            delete[] record_buf;
        }

        // 移动到下一行
        line_start = line_end + 1;
    }

    // 清理资源
    munmap(file_data, file_size);

    table.num_rows = inserted_count;
    flush_meta();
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

// int SmManager::get_col_ndistinct(const std::string& tab_name, const std::string& col_name) {
//     return 100;
// }

/**
 * @brief 【新增函数】对单个表进行统计信息分析 (高效版)
 */
void SmManager::update_table_statistics(const std::string& tab_name) {
    TabMeta& table = db_.get_table(tab_name);
    auto table_handle = fhs_.at(tab_name).get();

    std::vector<std::unordered_set<Value, ValueHasher, ValueEqualTo>> distinct_values_per_column(table.cols.size());
    
    int total_records = 0;
    for (int page_no = RM_FIRST_RECORD_PAGE; page_no < table_handle->get_file_hdr().num_pages; ++page_no) {
        auto page_handle = table_handle->fetch_page_handle(page_no);
        
        for (int slot_no = 0; slot_no < page_handle.page_hdr->num_records; ++slot_no) {
            Rid rid = {.page_no = page_no, .slot_no = slot_no};
            auto record = table_handle->get_record(rid, nullptr); // 此时 context 可以为 null

            if (record != nullptr) {
                total_records++;
                for (size_t i = 0; i < table.cols.size(); ++i) {
                    auto& col_meta = table.cols[i];
                    char* value_ptr = record->data + col_meta.offset;
                    Value val(col_meta.type, value_ptr, col_meta.len);
                    distinct_values_per_column[i].insert(val);
                }
            }
        }
        
        buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);
    }
    // 更新元数据
    for (size_t i = 0; i < table.cols.size(); ++i) {
        table.cols[i].num_distinct = distinct_values_per_column[i].size();
        if (table.cols[i].num_distinct == 0 && total_records > 0) {
            table.cols[i].num_distinct = 1;
        }
    }
    
    table.num_rows = total_records;
    
    flush_meta();
}

/**
 * @brief 【修正版】获取列的N-distinct值 (按需触发统计)
 */
int SmManager::get_col_ndistinct(const std::string& tab_name, const std::string& col_name) {
    TabMeta& table = db_.get_table(tab_name);
    auto col_it = table.get_col(col_name);
    if (col_it == table.cols.end()) {
        throw ColumnNotFoundError(tab_name + "." + col_name);
    }
    if (!table.cols.empty() && table.cols.front().num_distinct > 0) {
        return col_it->num_distinct;
    }
    update_table_statistics(tab_name);
    col_it = table.get_col(col_name);
    return col_it->num_distinct;
}