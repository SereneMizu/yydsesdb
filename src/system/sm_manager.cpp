/**
 * @file sm_manager.cpp
 * @brief 系统管理器实现文件
 * @details 负责数据库的创建、删除、打开、关闭，表的管理，索引的管理，以及数据加载等核心功能
 * 
 * Copyright (c) 2023 Renmin University of China
 * RMDB is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *         http://license.coscl.org.cn/MulanPSL2
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 */

#include "sm_manager.h"

// ==================== 系统头文件 ====================
#include <execution/executor_insert.h>  // 插入执行器
#include <fcntl.h>                      // 文件控制
#include <immintrin.h>                  // SIMD指令支持
#include <sys/mman.h>                   // 内存映射
#include <sys/stat.h>                   // 文件状态
#include <unistd.h>                     // UNIX标准定义

// ==================== C++标准库 ====================
#include <climits>                      // 数值限制
#include <cstring>                      // C字符串操作
#include <fstream>                      // 文件流
#include <sstream>                      // 字符串流
#include <stdexcept>                    // 标准异常

// ==================== 项目头文件 ====================
#include "index/ix.h"                   // 索引管理
#include "record/rm.h"                  // 记录管理
#include "record_printer.h"             // 记录打印工具

// ==================== 全局变量定义 ====================
bool write_position_output = true;      // 控制是否输出位置信息到文件

/**
 * @brief 高性能浮点数解析函数
 * @details 自定义实现的浮点数字符串解析函数，相比标准库strtof有更好的性能
 *          支持标准浮点数格式：[-]整数部分[.小数部分][e|E[+|-]指数部分]
 * @param p 指向待解析字符串的指针
 * @return 解析得到的浮点数值
 * @note 该函数假设输入字符串格式正确，不进行错误检查
 */
static float fast_strtof(const char *p) {
    double result = 0.0;        // 使用double精度进行中间计算，避免精度损失
    bool negative = false;      // 标记是否为负数
    
    // 处理符号位
    if (*p == '-') {
        negative = true;
        ++p;
    }

    // 解析整数部分
    // 使用Horner方法：result = result * 10 + digit
    while (*p >= '0' && *p <= '9') {
        result = (result * 10.0) + (*p - '0');
        ++p;
    }

    // 解析小数部分
    if (*p == '.') {
        ++p;
        double fraction = 0.0;  // 小数部分累加器
        double scale = 0.1;     // 小数位权重（0.1, 0.01, 0.001, ...）
        
        while (*p >= '0' && *p <= '9') {
            fraction += (*p - '0') * scale;  // 当前位数字 * 对应权重
            scale *= 0.1;                   // 权重递减
            ++p;
        }
        result += fraction;  // 将小数部分加到结果中
    }

    // 解析科学计数法指数部分（e或E）
    if (*p == 'e' || *p == 'E') {
        ++p;
        bool exp_negative = false;  // 指数符号
        
        // 处理指数符号
        if (*p == '-') {
            exp_negative = true;
            ++p;
        } else if (*p == '+') {
            ++p;
        }

        // 解析指数值
        int exponent = 0;
        while (*p >= '0' && *p <= '9') {
            exponent = exponent * 10 + (*p - '0');
            ++p;
        }

        // 计算10的指数次幂并应用到结果
        // 使用循环而非pow函数以获得更好的性能
        double exp_value = 1.0;
        int abs_exp = exponent;  // 指数的绝对值

        if (exp_negative) {
            // 负指数：除以10的abs_exp次方
            for (int i = 0; i < abs_exp; ++i) {
                exp_value *= 0.1;
            }
        } else {
            // 正指数：乘以10的abs_exp次方
            for (int i = 0; i < abs_exp; ++i) {
                exp_value *= 10.0;
            }
        }

        result *= exp_value;  // 应用指数
    }

    // 应用符号并转换为float返回
    return static_cast<float>(negative ? -result : result);
}

/**
 * @brief 判断指定路径是否为目录
 * @details 使用系统调用stat获取文件状态信息，检查是否为目录类型
 * @param db_name 数据库名称（对应目录名）
 * @return true 如果是目录，false 如果不是目录或路径不存在
 * @note 该函数用于检查数据库目录是否存在
 */
bool SmManager::is_dir(const std::string &db_name) {
    struct stat st;  // 文件状态结构体
    // stat系统调用获取文件信息，S_ISDIR宏检查是否为目录
    return stat(db_name.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

/**
 * @brief 创建新的数据库
 * @details 创建数据库目录，初始化元数据文件和日志文件
 * @param db_name 数据库名称
 * @throws DatabaseExistsError 如果数据库已存在
 * @throws UnixError 如果系统调用失败
 * @note 所有数据库相关文件都存储在以数据库名命名的目录中
 */
void SmManager::create_db(const std::string &db_name) {
    // 检查数据库是否已存在
    if (is_dir(db_name)) {
        throw DatabaseExistsError(db_name);
    }
    
    // 使用系统命令创建数据库目录
    std::string cmd = "mkdir " + db_name;
    if (system(cmd.c_str()) < 0) {  // 执行mkdir命令创建目录
        throw UnixError();
    }
    
    // 切换到新创建的数据库目录
    if (chdir(db_name.c_str()) < 0) {
        throw UnixError();
    }
    
    // 创建并初始化数据库元数据对象
    DbMeta *new_db = new DbMeta();
    new_db->name_ = db_name;  // 设置数据库名称

    // 创建元数据文件并写入初始信息
    std::ofstream ofs(DB_META_NAME);  // 打开元数据文件用于写入
    ofs << *new_db;  // 使用重载的<<操作符将元数据写入文件
    ofs.close();  // 关闭文件流

    // 释放元数据对象内存
    delete new_db;

    // 通过磁盘管理器创建日志文件
    disk_manager_->create_file(LOG_FILE_NAME);

    // 返回到上级目录
    if (chdir("..") < 0) {
        throw UnixError();
    }
}

/**
 * @brief 删除指定的数据库
 * @details 递归删除数据库目录及其所有内容，包括表文件、索引文件、日志文件等
 * @param db_name 要删除的数据库名称
 * @throws DatabaseNotFoundError 如果数据库不存在
 * @throws UnixError 如果系统调用失败
 * @warning 此操作不可逆，会永久删除数据库的所有数据
 */
void SmManager::drop_db(const std::string &db_name) {
    // 检查数据库目录是否存在
    if (!is_dir(db_name)) {
        throw DatabaseNotFoundError(db_name);
    }
    
    // 使用系统命令递归删除整个数据库目录
    std::string cmd = "rm -r " + db_name;
    if (system(cmd.c_str()) < 0) {
        throw UnixError();
    }
}

/**
 * @brief 打开指定的数据库
 * @details 切换到数据库目录，加载元数据文件，初始化表和索引的文件句柄
 * @param db_name 要打开的数据库名称
 * @throws DatabaseNotFoundError 如果数据库不存在
 * @throws UnixError 如果系统调用失败
 * @note 打开数据库后，所有表和索引的文件句柄都会被初始化
 */
void SmManager::open_db(const std::string &db_name) {
    // 检查数据库目录是否存在
    if (!is_dir(db_name)) {
        throw DatabaseNotFoundError(db_name);
    }
    
    // 切换到数据库目录
    if (chdir(db_name.c_str()) < 0) {
        throw UnixError();
    }
    
    // 读取数据库元数据文件
    std::ifstream fs(DB_META_NAME);
    fs >> db_;  // 使用重载的>>操作符读取元数据
    fs.close();
    
    // 为每个表初始化文件句柄
    for (auto &tableTab : db_.tabs_) {
        const std::string &tab_name = tableTab.first;
        // 为每个表打开记录文件句柄
        fhs_.emplace(tab_name, rm_manager_->open_file(tab_name));
        
        // 为每个表的索引打开索引文件句柄
        for (auto &index : tableTab.second.indexes) {
            std::cout << ix_manager_->get_index_name(index.tab_name, index.cols) << std::endl;
            // 生成索引名称并打开索引文件
            ihs_.emplace(ix_manager_->get_index_name(index.tab_name, index.cols), 
                        ix_manager_->open_index(index.tab_name, index.cols));
        }
    }
}

/**
 * @brief 将数据库元数据刷新到磁盘
 * @details 将内存中的数据库元数据写入到元数据文件中，确保数据持久化
 * @note 此操作会覆盖原有的元数据文件内容
 */
void SmManager::flush_meta() {
    // 以覆盖模式打开元数据文件
    std::ofstream ofs(DB_META_NAME);
    // 使用重载的<<操作符将元数据写入文件
    ofs << db_;
    ofs.close();  // 确保文件被正确关闭
}

/**
 * @brief 关闭数据库并清理资源
 * @details 关闭所有表和索引文件句柄，刷新元数据到磁盘，清理内存中的数据结构
 * @throws UnixError 如果切换目录失败
 * @note 确保所有数据被正确持久化到磁盘，并释放相关资源
 */
void SmManager::close_db() {
    // 关闭所有表的文件句柄
    for (auto &start : fhs_) {
        rm_manager_->close_file(start.second.get());
    }
    
    // 关闭所有索引的文件句柄
    for (auto &start : ihs_) {
        ix_manager_->close_index(start.second.get());
    }
    
    // 将元数据刷新到磁盘
    flush_meta();
    
    // 清理内存中的数据结构
    db_.tabs_.clear();   // 清空表信息
    db_.name_.clear();   // 清空数据库名称
    ihs_.clear();        // 清空索引句柄映射
    fhs_.clear();        // 清空文件句柄映射
    
    // 返回到上级目录
    if (chdir("..") < 0) {
        throw UnixError();
    }
}

/**
 * @brief 显示数据库中的所有表
 * @details 以表格形式输出所有表名，根据配置决定是否同时写入output.txt文件
 * @param context 执行上下文，用于控制输出格式和目标
 * @note 输出格式为带边框的表格，包含表头和分隔线
 */
void SmManager::show_tables(Context *context) {
    // 根据全局配置决定是否写入文件
    if (write_position_output) {
        // 同时输出到控制台和文件
        std::fstream outfile;
        outfile.open("output.txt", std::ios::out | std::ios::app);
        outfile << "| Tables |\n";  // 写入文件表头
        
        // 创建单列记录打印器
        RecordPrinter printer(1);
        printer.print_separator(context);           // 打印上边框
        printer.print_record({"Tables"}, context);  // 打印表头
        printer.print_separator(context);           // 打印分隔线
        
        // 遍历所有表并输出
        for (auto &entry : db_.tabs_) {
            auto &tab = entry.second;
            printer.print_record({tab.name}, context);  // 控制台输出
            outfile << "| " << tab.name << " |\n";      // 文件输出
        }
        
        printer.print_separator(context);  // 打印下边框
        outfile.close();
    } else {
        // 仅输出到控制台
        RecordPrinter printer(1);
        printer.print_separator(context);           // 打印上边框
        printer.print_record({"Tables"}, context);  // 打印表头
        printer.print_separator(context);           // 打印分隔线
        
        // 遍历所有表并输出到控制台
        for (auto &entry : db_.tabs_) {
            auto &tab = entry.second;
            printer.print_record({tab.name}, context);
        }
        
        printer.print_separator(context);  // 打印下边框
    }
}

/**
 * @brief 显示表的结构信息
 * @details 以表格形式显示表的所有字段信息，包括字段名、类型和是否有索引
 * @param tab_name 表名称
 * @param context 执行上下文，用于控制输出格式
 * @throws TableNotFoundError 如果表不存在
 * @note 输出格式包含Field、Type、Index三列
 */
void SmManager::desc_table(const std::string &tab_name, Context *context) {
    // 获取表的元数据信息
    TabMeta &tab = db_.get_table(tab_name);

    // 定义表头列名
    std::vector<std::string> captions = {"Field", "Type", "Index"};
    RecordPrinter printer(captions.size());
    
    // 打印表格上边框和表头
    printer.print_separator(context);
    printer.print_record(captions, context);
    printer.print_separator(context);
    
    // 遍历并打印每个字段的信息
    for (auto &col : tab.cols) {
        std::vector<std::string> field_info = {
            col.name,                           // 字段名
            coltype2str(col.type),             // 字段类型转换为字符串
            col.index ? "YES" : "NO"           // 是否有索引
        };
        printer.print_record(field_info, context);
    }
    
    // 打印表格下边框
    printer.print_separator(context);
}

/**
 * @brief 创建新表
 * @details 根据字段定义创建表的元数据，创建对应的记录文件，并更新数据库元数据
 * @param tab_name 表名称
 * @param col_defs 字段定义列表，包含字段名、类型、长度等信息
 * @param context 执行上下文
 * @throws TableExistsError 如果表已存在
 * @note 创建表后会自动打开文件句柄并刷新元数据到磁盘
 */
void SmManager::create_table(const std::string &tab_name, const std::vector<ColDef> &col_defs, Context *context) {
    // 检查表是否已存在
    if (db_.is_table(tab_name)) {
        throw TableExistsError(tab_name);
    }
    
    // 创建表的元数据
    int curr_offset = 0;  // 当前字段在记录中的偏移量
    TabMeta tab;
    tab.name = tab_name;
    
    // 遍历字段定义，创建列元数据
    for (auto &col_def : col_defs) {
        ColMeta col = {
            .tab_name = tab_name,        // 所属表名
            .name = col_def.name,        // 字段名
            .type = col_def.type,        // 字段类型
            .len = col_def.len,          // 字段长度
            .offset = curr_offset,       // 字段在记录中的偏移
            .index = false               // 初始时无索引
        };
        curr_offset += col_def.len;  // 更新偏移量
        tab.cols.push_back(col);     // 添加到表的字段列表
    }
    
    // 创建并打开记录文件
    int record_size = curr_offset;  // 记录大小等于所有字段长度之和
    rm_manager_->create_file(tab_name, record_size);
    
    // 将表元数据添加到数据库
    db_.tabs_[tab_name] = tab;
    
    // 打开表文件句柄
    fhs_.emplace(tab_name, rm_manager_->open_file(tab_name));

    // 将更新后的元数据刷新到磁盘
    flush_meta();
}

/**
 * @brief 删除指定的表
 * @details 关闭表文件句柄，删除表文件，删除所有相关索引，并更新数据库元数据
 * @param tab_name 要删除的表名称
 * @param context 执行上下文
 * @throws TableNotFoundError 如果表不存在
 * @note 删除表会同时删除该表的所有索引，此操作不可逆
 */
void SmManager::drop_table(const std::string &tab_name, Context *context) {
    // 检查表是否存在
    if (!db_.is_table(tab_name)) {
        throw TableNotFoundError(tab_name);
    }
    
    // 关闭并移除表的文件句柄
    auto fh_one = fhs_.find(tab_name);
    if (fh_one != fhs_.end()) {
        rm_manager_->close_file(fh_one->second.get());  // 关闭文件
        fhs_.erase(fh_one);                             // 从句柄映射中移除
    }
    
    // 删除表的物理文件
    rm_manager_->destroy_file(tab_name);
    
    // 删除表的所有索引
    for (auto index : db_.get_table(tab_name).indexes) {
        drop_index(tab_name, index.cols, context);
    }
    
    // 从数据库元数据中移除表信息
    db_.tabs_.erase(tab_name);
    
    // 将更新后的元数据刷新到磁盘
    flush_meta();
}

/**
 * @brief 为指定表的字段创建索引
 * @details 创建索引元数据，建立索引文件，并为表中现有记录构建索引项
 * @param tab_name 表名称
 * @param col_names 要创建索引的字段名列表
 * @param context 执行上下文，包含事务信息
 * @throws IndexExistsError 如果索引已存在
 * @note 创建索引时会扫描表中所有现有记录并插入到索引中
 */
void SmManager::create_index(const std::string &tab_name, const std::vector<std::string> &col_names, Context *context) {
    // 检查索引是否已存在
    if (ix_manager_->exists(tab_name, col_names)) {
        throw IndexExistsError(tab_name, col_names);
    }
    
    // 获取表的元数据
    TabMeta &table = db_.get_table(tab_name);
    std::vector<ColMeta> ColomnMetas;  // 索引字段的元数据列表
    
    // 创建索引元数据
    IndexMeta curIndex;
    curIndex.col_num = col_names.size();  // 索引字段数量
    curIndex.tab_name = tab_name;         // 所属表名
    curIndex.col_tot_len = 0;             // 索引键总长度
    
    // 收集索引字段的元数据并计算总长度
    for (auto &colomnIt : col_names) {
        ColomnMetas.push_back(*db_.get_table(tab_name).get_col(colomnIt));
        curIndex.col_tot_len += db_.get_table(tab_name).get_col(colomnIt)->len;
    }
    
    // 设置索引的字段信息并添加到表的索引列表
    curIndex.cols = ColomnMetas;
    db_.get_table(tab_name).indexes.push_back(curIndex);
    
    // 通过索引管理器创建索引文件
    ix_manager_->create_index(tab_name, ColomnMetas);
    
    // 打开新创建的索引
    auto indexHandler = ix_manager_->open_index(tab_name, ColomnMetas);
    
    // 获取表的文件句柄并创建扫描器
    auto fileHanlder = fhs_.at(tab_name).get();
    auto indexScan = RmScan(fileHanlder);
    
    // 为索引键分配内存缓冲区
    std::unique_ptr<char[]> key(new char[curIndex.col_tot_len]);
    
    // 扫描表中所有现有记录，为每条记录创建索引项
    for (; !indexScan.is_end(); indexScan.next()) {
        // 获取当前记录
        auto curRecord = fileHanlder->get_record(indexScan.rid(), nullptr);
        
        // 构造索引键：将多个字段的值连接成一个键
        int indexOffset = 0;
        for (int i = 0; i < curIndex.col_num; i++) {
            // 从记录中复制字段值到索引键缓冲区
            memcpy(key.get() + indexOffset, 
                   curRecord->data + curIndex.cols[i].offset, 
                   curIndex.cols[i].len);
            indexOffset += curIndex.cols[i].len;
        }
        
        // 将索引键和记录ID插入到索引中
        indexHandler->insert_entry(key.get(), indexScan.rid(), context->txn_);
    }
    
    // 将索引句柄添加到索引句柄映射中
    ihs_.emplace(ix_manager_->get_index_name(tab_name, ColomnMetas), std::move(indexHandler));
}
/**
 * @brief 删除指定表的索引
 * @details 关闭索引句柄，删除索引文件，并从表元数据中移除索引信息
 * @param tab_name 表名称
 * @param col_names 要删除的索引字段名列表
 * @param context 执行上下文
 * @throws TableNotFoundError 如果表不存在
 * @note 删除索引会永久移除索引文件和相关元数据
 */
void SmManager::drop_index(const std::string &tab_name, const std::vector<std::string> &col_names, Context *context) {
    // 检查表是否存在
    if (!db_.is_table(tab_name)) {
        throw TableNotFoundError(tab_name);
    }
    
    // 获取索引名称
    auto indexName = ix_manager_->get_index_name(tab_name, col_names);
    
    // 获取索引句柄并关闭
    auto indexId = ihs_.at(indexName).get();
    ix_manager_->close_index(indexId);
    
    // 删除索引文件
    ix_manager_->destroy_index(tab_name, col_names);
    
    // 从表的索引列表中移除索引元数据
    db_.get_table(tab_name).indexes.erase(db_.get_table(tab_name).get_index_meta(col_names));
    
    // 从索引句柄映射中移除
    ihs_.erase(ix_manager_->get_index_name(tab_name, col_names));
}

/**
 * @brief 删除索引（重载版本，接受字段元数据）
 * @details 将字段元数据转换为字段名列表，然后调用主删除函数
 * @param tab_name 表名称
 * @param cols 要删除的索引字段元数据列表
 * @param context 执行上下文
 * @note 这是drop_index的重载版本，用于处理字段元数据参数
 */
void SmManager::drop_index(const std::string &tab_name, const std::vector<ColMeta> &cols, Context *context) {
    // 将字段元数据转换为字段名列表
    std::vector<std::string> col_names;
    for (auto colomnMeta : cols) {
        col_names.emplace_back(colomnMeta.name);
    }
    
    // 调用主删除函数
    drop_index(tab_name, col_names, context);
}
/**
 * @brief 显示指定表的所有索引信息
 * @details 以表格形式输出表的索引信息，包括表名、索引类型和字段列表
 * @param tab_name 表名称
 * @param context 执行上下文，用于控制输出格式
 * @note 根据全局配置决定是否同时输出到文件和控制台
 */
void SmManager::show_index(const std::string &tab_name, Context *context) {
    // 根据全局配置决定输出方式
    if (write_position_output) {
        // 同时输出到控制台和文件
        std::fstream outfile;
        outfile.open("output.txt", std::ios::out | std::ios::app);
        RecordPrinter printer(3);
        
        // 遍历表的所有索引
        for (auto &entry : db_.get_table(tab_name).indexes) {
            printer.print_separator(context);
            
            // 构造文件输出格式：| 表名 | unique | (字段1,字段2,...) |
            auto middle = "| " + tab_name + " | unique | (";
            std::string cmd = "(";
            
            // 拼接索引字段名（除最后一个字段外都加逗号）
            for (auto i = 0; i < entry.cols.size() - 1; i++) {
                middle += entry.cols[i].name + ",";
                cmd += entry.cols[i].name + ",";
            }
            
            // 添加最后一个字段名和结束括号
            middle += entry.cols[entry.cols.size() - 1].name + ") |\n";
            cmd += entry.cols[entry.cols.size() - 1].name + ")";
            
            // 控制台输出
            printer.print_record({tab_name, "unique", cmd}, context);
            // 文件输出
            outfile << middle;
        }
        
        printer.print_separator(context);
        outfile.close();
    } else {
        // 仅输出到控制台
        RecordPrinter printer(3);
        
        // 遍历表的所有索引
        for (auto &index : db_.get_table(tab_name).indexes) {
            // 使用字符串流构造字段列表
            std::stringstream ss;
            ss << "(";
            
            // 添加第一个字段名
            auto item = index.cols.begin();
            ss << (*item).name;
            item++;
            
            // 添加剩余字段名（前面加逗号）
            for (; item != index.cols.end(); ++item) {
                ss << "," << (*item).name;
            }
            ss << ")";
            
            // 输出索引信息：表名、类型(unique)、字段列表
            printer.print_record({tab_name, "unique", ss.str()}, context);
        }
    }
}

/**
 * @brief 获取表的记录数量（基数）
 * @details 遍历表的所有数据页，统计总记录数
 * @param tab_name 表名称
 * @return 表中的记录总数
 * @throws TableNotFoundError 如果表不存在
 * @throws InternalError 如果文件句柄未找到
 * @note 此函数会遍历所有数据页，对于大表可能较慢
 */
int SmManager::get_table_cardinality(const std::string &tab_name) {
    // 检查表是否存在
    if (db_.tabs_.find(tab_name) == db_.tabs_.end()) {
        throw TableNotFoundError(tab_name);
    }

    // 获取表的文件句柄
    auto it = fhs_.find(tab_name);
    if (it == fhs_.end()) {
        throw InternalError("File handle for table " + tab_name + " not found in cache.");
    }
    RmFileHandle *file_handle = it->second.get();

    // 获取文件头信息
    RmFileHdr file_hdr = file_handle->get_file_hdr();

    // 遍历所有数据页统计记录数
    int total_records = 0;
    for (int page_no = RM_FIRST_RECORD_PAGE; page_no < file_hdr.num_pages; ++page_no) {
        // 获取页句柄
        RmPageHandle page_handle = file_handle->fetch_page_handle(page_no);

        // 累加当前页的记录数
        total_records += page_handle.page_hdr->num_records;

        // 释放页面（不需要写回）
        buffer_pool_manager_->unpin_page(page_handle.page->get_page_id(), false);
    }

    return total_records;
}
/**
 * @brief 从CSV文件批量加载数据到指定表
 * @details 使用内存映射和优化的解析算法高效加载大量数据
 * @param tab_name 目标表名称
 * @param path CSV文件路径
 * @throws TableNotFoundError 如果表不存在
 * @throws std::runtime_error 如果文件操作失败
 * @note 使用零拷贝技术和内存池优化性能，支持大文件加载
 */
void SmManager::load_data(const std::string &tab_name, const std::string &path) {
    // 检查表是否存在
    if (!db_.is_table(tab_name)) {
        throw TableNotFoundError(tab_name);
    }

    // 获取表的元数据和文件句柄
    TabMeta &table = db_.get_table(tab_name);
    auto file_handle = fhs_.at(tab_name).get();

    // 使用mmap进行零拷贝文件读取
    int fd = open(path.c_str(), O_RDONLY);
    if (fd == -1) {
        throw std::runtime_error("Cannot open CSV file: " + path);
    }

    // 获取文件大小
    size_t file_size = lseek(fd, 0, SEEK_END);
    lseek(fd, 0, SEEK_SET);

    // 处理空文件情况
    if (file_size == 0) {
        close(fd);
        return;
    }

    // 内存映射文件到进程地址空间
    char *file_data = static_cast<char *>(mmap(nullptr, file_size, PROT_READ, MAP_PRIVATE, fd, 0));
    if (file_data == MAP_FAILED) {
        close(fd);
        throw std::runtime_error("Cannot mmap file: " + path);
    }

    // 关闭文件描述符（mmap后不再需要）
    close(fd);

    // 计算记录大小和预处理列信息
    int record_size = 0;
    std::vector<int> col_offsets;     // 列在记录中的偏移量
    std::vector<ColType> col_types;   // 列的数据类型
    col_offsets.reserve(table.cols.size());
    col_types.reserve(table.cols.size());

    // 遍历表的所有列，收集元数据
    for (const auto &col : table.cols) {
        col_offsets.push_back(col.offset);
        col_types.push_back(col.type);
        record_size += col.len;
    }

    // 内存池预分配，减少动态内存分配开销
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
        // 获取索引句柄
        index_handles.emplace_back(ihs_.at(ix_manager_->get_index_name(tab_name, index.cols)).get());
        // 为索引键预分配内存
        index_keys.emplace_back(std::make_unique<char[]>(index.col_tot_len));
    }

    // 跳过CSV文件的第一行（表头）
    char *line_start = file_data;
    char *line_end = std::strchr(line_start, '\n');
    if (line_end) {
        line_start = line_end + 1;
    }

    // 文件数据结束位置
    char *data_end = file_data + file_size;

    // 预分配固定大小字段缓冲区，避免动态分配
    const size_t MAX_COLS = 64;  // 假设最多64列
    const char *field_starts[MAX_COLS];  // 字段起始位置数组
    size_t field_lengths[MAX_COLS];      // 字段长度数组
    size_t num_cols = table.cols.size();

    // 预计算列长度信息以减少运行时开销
    int col_lens[MAX_COLS];
    for (size_t i = 0; i < num_cols; ++i) {
        col_lens[i] = table.cols[i].len;
    }

    // 逐行处理CSV数据
    while (line_start < data_end) {
        // 查找当前行的结束位置
        line_end = std::strchr(line_start, '\n');
        if (!line_end) {
            line_end = data_end;  // 最后一行可能没有换行符
        }

        // 跳过空行
        if (line_end == line_start) {
            line_start = line_end + 1;
            continue;
        }

        // 高性能字段解析：使用SIMD指令加速
        size_t field_count = 0;
        char *field_start = line_start;
        char *pos = line_start;

        // 对于足够长的行，使用SIMD加速逗号查找
        if (line_end - line_start >= 16) {
            // 创建包含16个逗号的向量
            __m128i comma_vec = _mm_set1_epi8(',');
            char *simd_pos = line_start;
            char *simd_end = line_end - 15;  // 确保不会越界

            // SIMD循环：每次处理16个字符
            while (simd_pos < simd_end && field_count < num_cols - 1) {
                // 加载16个字符
                __m128i data = _mm_loadu_si128((__m128i *)simd_pos);
                // 与逗号向量比较
                __m128i cmp = _mm_cmpeq_epi8(data, comma_vec);
                // 生成掩码，每个匹配的字节对应一个位
                int mask = _mm_movemask_epi8(cmp);

                if (mask != 0) {
                    // 找到逗号，计算第一个逗号的位置
                    int offset = __builtin_ctz(mask);  // 计算尾随零的个数
                    pos = simd_pos + offset;

                    // 去除字段前后的空白字符
                    char *start = field_start;
                    char *finish = pos - 1;

                    // 跳过前导空白
                    while (start <= finish && (*start <= ' ')) ++start;
                    // 跳过尾随空白
                    while (finish >= start && (*finish <= ' ')) --finish;

                    // 记录字段信息
                    field_starts[field_count] = start;
                    field_lengths[field_count] = finish >= start ? finish - start + 1 : 0;
                    field_count++;

                    // 移动到下一个字段
                    field_start = pos + 1;
                    simd_pos = pos + 1;
                } else {
                    // 没找到逗号，继续下一个16字节块
                    simd_pos += 16;
                }
            }
            pos = simd_pos;
        }

        // 处理剩余部分（标量方式处理SIMD未覆盖的部分）
        while (pos <= line_end && field_count < num_cols) {
            if (pos == line_end || *pos == ',') {
                // 去除字段前后的空白字符
                char *start = field_start;
                char *finish = pos - 1;

                // 跳过前导和尾随空白
                while (start <= finish && (*start <= ' ')) ++start;
                while (finish >= start && (*finish <= ' ')) --finish;

                // 记录字段信息
                field_starts[field_count] = start;
                field_lengths[field_count] = finish >= start ? finish - start + 1 : 0;
                field_count++;

                // 移动到下一个字段
                field_start = pos + 1;
            }
            ++pos;
        }

        // 验证字段数量是否与表结构匹配
        if (field_count != num_cols) {
            munmap(file_data, file_size);
            throw std::runtime_error("CSV column count does not match table schema");
        }

        // 从内存池获取记录缓冲区
        char *record_buf;
        if (pool_index < record_pool.size()) {
            // 使用预分配的缓冲区
            record_buf = record_pool[pool_index].get();
            ++pool_index;
        } else {
            // 内存池用完，动态分配新缓冲区
            record_buf = new char[record_size];
        }

        // 初始化记录缓冲区
        memset(record_buf, 0, record_size);

        // 高效数据类型转换：将CSV字段转换为对应的数据类型
        bool conversion_error = false;
        for (size_t i = 0; i < num_cols && !conversion_error; ++i) {
            char *dest = record_buf + col_offsets[i];  // 目标字段在记录中的位置
            const char *src = field_starts[i];        // 源字段在CSV中的位置
            size_t len = field_lengths[i];            // 字段长度

            switch (col_types[i]) {
                case TYPE_INT: {
                    // 初始化为0，确保即使解析失败也有默认值
                    *reinterpret_cast<int *>(dest) = 0;

                    // 处理空字段
                    if (len == 0) {
                        break;
                    }

                    // 手工优化的整数解析逻辑
                    int value = 0;
                    bool negative = false;
                    const char *p = src;
                    const char *p_end = src + len;

                    // 处理正负号
                    if (p < p_end && *p == '-') {
                        negative = true;
                        ++p;
                    } else if (p < p_end && *p == '+') {
                        ++p;
                    }

                    // 逐位解析数字，同时检查溢出
                    while (p < p_end && !conversion_error) {
                        if (*p < '0' || *p > '9') {
                            conversion_error = true;
                            break;
                        }

                        // 检查整数溢出
                        if (value > (INT_MAX - (*p - '0')) / 10) {
                            conversion_error = true;
                            break;
                        }

                        value = value * 10 + (*p - '0');
                        ++p;
                    }

                    // 只有在没有错误的情况下才设置最终值
                    if (!conversion_error) {
                        if (negative) value = -value;
                        *reinterpret_cast<int *>(dest) = value;
                    }
                    break;
                }
                case TYPE_FLOAT: {
                    // 初始化为0.0f，确保即使解析失败也有默认值
                    *reinterpret_cast<float *>(dest) = 0.0f;

                    // 处理空字段
                    if (len == 0) {
                        break;
                    }

                    // 使用优化的fast_strtof函数进行浮点数解析
                    char temp_buffer[64];  // 临时缓冲区，足够存储大部分浮点数
                    size_t copy_len = std::min(len, sizeof(temp_buffer) - 1);
                    memcpy(temp_buffer, src, copy_len);
                    temp_buffer[copy_len] = '\0';  // 确保字符串以null结尾

                    try {
                        // 调用自定义的高性能浮点数解析函数
                        *reinterpret_cast<float *>(dest) = fast_strtof(temp_buffer);
                    } catch (...) {
                        // 如果解析失败，保持默认值0.0f并标记错误
                        conversion_error = true;
                    }
                    break;
                }
                case TYPE_STRING: {
                    // 清零整个字符串字段，确保没有垃圾数据
                    memset(dest, 0, col_lens[i]);

                    // 计算实际拷贝长度（不超过字段最大长度）
                    size_t copy_len = std::min(len, static_cast<size_t>(col_lens[i]));
                    if (copy_len > 0) {
                        // 针对不同长度使用不同的拷贝策略
                        if (copy_len <= 8) {
                            // 小字符串逐字节拷贝（可能更快）
                            for (size_t j = 0; j < copy_len; ++j) {
                                dest[j] = src[j];
                            }
                        } else {
                            // 大字符串使用memcpy批量拷贝
                            memcpy(dest, src, copy_len);
                        }
                    }
                    break;
                }
                default:
                    // 不支持的数据类型
                    conversion_error = true;
                    break;
            }
        }

        // 处理数据转换错误
        if (conversion_error) {
            // 清理资源
            if (pool_index <= record_pool.size()) {
                --pool_index;  // 归还缓冲区到内存池
            } else {
                delete[] record_buf;  // 释放动态分配的内存
            }
            munmap(file_data, file_size);  // 解除内存映射
            throw std::runtime_error("Data conversion error");
        }

        // 插入记录到表文件
        try {
            Rid rid = file_handle->insert_record(record_buf, nullptr);

            // 更新所有相关索引
            for (size_t idx_num = 0; idx_num < table.indexes.size(); ++idx_num) {
                const auto &index = table.indexes[idx_num];

                // 构建索引键
                char *key = index_keys[idx_num].get();
                int key_offset = 0;
                for (const auto &index_col : index.cols) {
                    // 将记录中对应字段的值拷贝到索引键中
                    memcpy(key + key_offset, record_buf + index_col.offset, index_col.len);
                    key_offset += index_col.len;
                }

                // 将索引项插入到索引中
                index_handles[idx_num]->insert_entry(key, rid, nullptr);
            }
        } catch (const std::exception &e) {
            // 插入失败时清理资源
            if (pool_index <= record_pool.size()) {
                --pool_index;
            } else {
                delete[] record_buf;
            }
            munmap(file_data, file_size);
            throw std::runtime_error("Error inserting record: " + std::string(e.what()));
        }

        // 归还缓冲区到内存池以供重用
        if (pool_index <= record_pool.size()) {
            --pool_index;
        } else {
            delete[] record_buf;
        }

        // 移动到下一行继续处理
        line_start = line_end + 1;
    }

    // 清理资源：解除内存映射
    munmap(file_data, file_size);
}

/**
 * @brief 设置是否输出位置信息到文件
 * @description: 控制全局变量write_position_output的值，决定是否将查询结果的位置信息输出到文件中
 * @param open_type true表示开启文件输出，false表示关闭文件输出
 * @note 这个函数影响全局的输出行为，主要用于调试和测试目的
 */
void SmManager::set_output_file(bool open_type) {
    write_position_output = open_type;  // 设置全局输出控制标志
}