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
    is_load = true;
    TabMeta &tab_ = db_.get_table(tab_name);

    int fd = open(path.c_str(), O_RDONLY);
    if (fd == -1) {
        std::cout<<"Failed to open file."<<std::endl;
        return;
    }

    size_t size = lseek(fd, 0, SEEK_END);
    lseek(fd, 0, SEEK_SET);

    char *data = static_cast<char *>(mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0));
    if (data == MAP_FAILED) {
        std::cout<<"Failed to map file."<<std::endl;
        close(fd);
        return;
    }

    close(fd);

    const char *line_start = data;
    const char *line_end = nullptr;

    // 跳过表头
    line_end = std::strchr(line_start, '\n');
    if (line_end) line_start = line_end + 1;

    // 缓存常用对象和变量
    auto fh_ = fhs_.at(tab_name).get();
    const auto &ixm = db_.tabs_[tab_name].indexes;
    const size_t index_count = ixm.size();
    
    // 预分配索引句柄数组
    std::vector<IxIndexHandle *> ix;
    ix.reserve(index_count);
    for (const auto &index: ixm) {
        ix.emplace_back(ihs_.at(get_ix_manager()->get_index_name(tab_name, index.cols)).get());
    }
    
    // 批量处理配置
    const size_t BATCH_SIZE = 2048;  // 增大批量大小
    const int record_size = fh_->get_file_hdr().record_size;
    
    // 预分配批量记录缓冲区 - 使用连续内存
    std::unique_ptr<char[]> batch_records_buffer = std::make_unique<char[]>(BATCH_SIZE * record_size);
    std::vector<char*> batch_records;
    batch_records.reserve(BATCH_SIZE);
    for (size_t i = 0; i < BATCH_SIZE; ++i) {
        batch_records.push_back(batch_records_buffer.get() + i * record_size);
    }
    
    // 预分配批量索引键缓冲区 - 使用连续内存
    std::vector<std::unique_ptr<char[]>> batch_index_keys_buffers(index_count);
    std::vector<std::vector<char*>> batch_index_keys(index_count);
    for (size_t i = 0; i < index_count; ++i) {
        const size_t key_size = ixm[i].col_tot_len;
        batch_index_keys_buffers[i] = std::make_unique<char[]>(BATCH_SIZE * key_size);
        batch_index_keys[i].reserve(BATCH_SIZE);
        for (size_t j = 0; j < BATCH_SIZE; ++j) {
            batch_index_keys[i].push_back(batch_index_keys_buffers[i].get() + j * key_size);
        }
    }
    
    // 批量RID和记录收集
    std::vector<Rid> batch_rids;
    batch_rids.reserve(BATCH_SIZE);
    std::vector<char*> batch_record_ptrs;
    batch_record_ptrs.reserve(BATCH_SIZE);
    
    // 预计算列信息
    const size_t num_cols = tab_.cols.size();
    const ColMeta* cols_ptr = tab_.cols.data();
    
    // 预分配解析缓冲区
    char parse_buffer[32];
    
    size_t batch_count = 0;
    
    while (line_start < data + size) {
        // 使用memchr快速查找行结束
        line_end = static_cast<const char*>(memchr(line_start, '\n', data + size - line_start));
        if (!line_end) line_end = data + size;
        
        // 预先计算所有字段分隔符位置
        std::vector<const char*> field_positions;
        field_positions.reserve(num_cols + 1);
        field_positions.push_back(line_start);
        
        const char *search_pos = line_start;
        for (size_t i = 0; i < num_cols - 1 && search_pos < line_end; ++i) {
            const char *comma_pos = static_cast<const char*>(memchr(search_pos, ',', line_end - search_pos));
            if (comma_pos) {
                field_positions.push_back(comma_pos + 1);
                search_pos = comma_pos + 1;
            } else {
                break;
            }
        }
        field_positions.push_back(line_end);
        
        char *rec_ptr = batch_records[batch_count];
        
        // 一次性清零整个记录缓冲区
        memset(rec_ptr, 0, record_size);

        // 优化的字段解析
        for (size_t col_index = 0; col_index < num_cols && col_index + 1 < field_positions.size(); ++col_index) {
            const char *col_start = field_positions[col_index];
            const char *field_end = field_positions[col_index + 1] - (col_index < num_cols - 1 ? 1 : 0);
            
            const size_t field_len = field_end - col_start;
            const ColMeta &col = cols_ptr[col_index];
            char *dest_ptr = rec_ptr + col.offset;
            
            // 优化的类型处理
            if (field_len > 0) {
            switch (col.type) {
                case TYPE_INT: {
                    int val = 0;
                    const char *p = col_start;
                    const char *end = field_end;
                    bool neg = false;
                    
                    if (*p == '-') {
                        neg = true;
                        ++p;
                    }
                    
                    // 展开循环优化整数解析
                    while (p + 3 < end) {
                        if (p[0] >= '0' && p[0] <= '9' &&
                            p[1] >= '0' && p[1] <= '9' &&
                            p[2] >= '0' && p[2] <= '9' &&
                            p[3] >= '0' && p[3] <= '9') {
                            val = val * 10000 + 
                                  (p[0] - '0') * 1000 + 
                                  (p[1] - '0') * 100 + 
                                  (p[2] - '0') * 10 + 
                                  (p[3] - '0');
                            p += 4;
                        } else {
                            break;
                        }
                    }
                    
                    // 处理剩余数字
                    while (p < end && *p >= '0' && *p <= '9') {
                        val = val * 10 + (*p - '0');
                        ++p;
                    }
                    
                    *reinterpret_cast<int*>(dest_ptr) = neg ? -val : val;
                    break;
                }
                case TYPE_FLOAT: {
                    // 优化浮点数解析
                    if (field_len < sizeof(parse_buffer)) {
                        memcpy(parse_buffer, col_start, field_len);
                        parse_buffer[field_len] = '\0';
                        *reinterpret_cast<float*>(dest_ptr) = std::strtof(parse_buffer, nullptr);
                    } else {
                        *reinterpret_cast<float*>(dest_ptr) = 0.0f;
                    }
                    break;
                }
                case TYPE_STRING: {
                    const size_t copy_len = std::min(field_len, static_cast<size_t>(col.len));
                    memcpy(dest_ptr, col_start, copy_len);
                    break;
                }
            }
        }
        }

        // 收集记录到批量缓冲区
        batch_record_ptrs.push_back(rec_ptr);
        
        // 构建索引键
        for (size_t i = 0; i < index_count; ++i) {
            const auto &index = ixm[i];
            char *key_ptr = batch_index_keys[i][batch_count];
            char *key_pos = key_ptr;
            
            for (size_t j = 0; j < index.col_num; ++j) {
                const auto &idx_col = index.cols[j];
                memcpy(key_pos, rec_ptr + idx_col.offset, idx_col.len);
                key_pos += idx_col.len;
            }
        }
        
        batch_count++;
        
        // 当批量达到阈值或处理完所有数据时，批量插入记录和索引
        if (batch_count >= BATCH_SIZE || line_start + (line_end - line_start + 1) >= data + size) {
            // 批量插入记录
            for (size_t j = 0; j < batch_count; ++j) {
                Rid rid = fh_->insert_record(batch_record_ptrs[j], nullptr);
                batch_rids.push_back(rid);
            }
            
            // 批量插入索引
            for (size_t i = 0; i < index_count; ++i) {
                for (size_t j = 0; j < batch_count; ++j) {
                    ix[i]->insert_entry(batch_index_keys[i][j], batch_rids[j], nullptr);
                }
            }
            
            // 重置批量计数器
            batch_count = 0;
            batch_rids.clear();
            batch_record_ptrs.clear();
        }
        
        line_start = line_end + 1;
    }
    
    munmap(data, size);
    is_load = false;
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