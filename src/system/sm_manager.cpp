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

#include "index/ix.h"
#include "record/rm.h"
#include "record_printer.h"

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
    
    // 使用mmap进行零拷贝文件读取
    int fd = open(path.c_str(), O_RDONLY);
    if (fd == -1) {
        throw std::runtime_error("Cannot open CSV file: " + path);
    }
    
    struct stat file_stat;
    if (fstat(fd, &file_stat) == -1) {
        close(fd);
        throw std::runtime_error("Cannot get file size: " + path);
    }
    
    size_t file_size = file_stat.st_size;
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
    
    // 预分配索引键缓冲区
    std::vector<std::unique_ptr<char[]>> index_keys;
    for (const auto &index : table.indexes) {
        index_keys.emplace_back(std::make_unique<char[]>(index.col_tot_len));
    }
    
    // 快速跳过第一行（表头）
    char* current = file_data;
    char* end = file_data + file_size;
    
    // 跳过第一行
    while (current < end && *current != '\n') {
        ++current;
    }
    if (current < end) ++current; // 跳过换行符
    
    // 预分配字段缓冲区
    std::vector<const char*> field_starts;
    std::vector<size_t> field_lengths;
    field_starts.reserve(table.cols.size());
    field_lengths.reserve(table.cols.size());
    
    // 逐行处理
    while (current < end) {
        char* line_start = current;
        char* line_end = current;
        
        // 找到行结束
        while (line_end < end && *line_end != '\n' && *line_end != '\r') {
            ++line_end;
        }
        
        if (line_end == line_start) {
            // 空行，跳过
            current = line_end + 1;
            continue;
        }
        
        // 零拷贝字段解析
        field_starts.clear();
        field_lengths.clear();
        
        char* field_start = line_start;
        char* pos = line_start;
        
        while (pos <= line_end) {
            if (pos == line_end || *pos == ',') {
                // 去除前后空格
                char* start = field_start;
                char* finish = pos - 1;
                
                while (start <= finish && (*start == ' ' || *start == '\t')) ++start;
                while (finish >= start && (*finish == ' ' || *finish == '\t')) --finish;
                
                field_starts.push_back(start);
                field_lengths.push_back(finish >= start ? finish - start + 1 : 0);
                
                field_start = pos + 1;
            }
            ++pos;
        }
        
        // 检查列数
        if (field_starts.size() != table.cols.size()) {
            munmap(file_data, file_size);
            close(fd);
            throw std::runtime_error("CSV column count does not match table schema");
        }
        
        // 获取记录缓冲区
        char* record_buf;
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
        for (size_t i = 0; i < table.cols.size() && !conversion_error; ++i) {
            char *dest = record_buf + col_offsets[i];
            const char* src = field_starts[i];
            size_t len = field_lengths[i];
            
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
                    
                    // 快速浮点数解析
                    char temp_buf[32];
                    if (len < sizeof(temp_buf)) {
                        memcpy(temp_buf, src, len);
                        temp_buf[len] = '\0';
                        *reinterpret_cast<float*>(dest) = strtof(temp_buf, nullptr);
                    } else {
                        conversion_error = true;
                    }
                    break;
                }
                case TYPE_STRING: {
                    size_t copy_len = std::min(len, static_cast<size_t>(table.cols[i].len));
                    if (copy_len > 0) {
                        memcpy(dest, src, copy_len);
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
                --pool_index; // 归还到池中
            } else {
                delete[] record_buf;
            }
            munmap(file_data, file_size);
            close(fd);
            throw std::runtime_error("Data conversion error");
        }
        
        // 直接插入记录
        try {
            Rid rid = file_handle->insert_record(record_buf, nullptr);
            
            // 更新索引
            for (size_t idx_num = 0; idx_num < table.indexes.size(); ++idx_num) {
                const auto &index = table.indexes[idx_num];
                auto index_handle = ihs_.at(ix_manager_->get_index_name(tab_name, index.cols)).get();
                
                char* key = index_keys[idx_num].get();
                int key_offset = 0;
                for (const auto &index_col : index.cols) {
                    memcpy(key + key_offset, record_buf + index_col.offset, index_col.len);
                    key_offset += index_col.len;
                }
                
                index_handle->insert_entry(key, rid, nullptr);
            }
        } catch (const std::exception &e) {
            if (pool_index <= record_pool.size()) {
                --pool_index;
            } else {
                delete[] record_buf;
            }
            munmap(file_data, file_size);
            close(fd);
            throw std::runtime_error("Error inserting record: " + std::string(e.what()));
        }
        
        // 归还缓冲区到池中
        if (pool_index <= record_pool.size()) {
            --pool_index;
        } else {
            delete[] record_buf;
        }
        
        // 移动到下一行
        current = line_end;
        while (current < end && (*current == '\n' || *current == '\r')) {
            ++current;
        }
    }
    
    // 清理资源
    munmap(file_data, file_size);
    close(fd);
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