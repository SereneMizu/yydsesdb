#include <iostream>
#include <fstream>
#include <memory>
#include <vector>

// 假设您的日志相关定义都在这些头文件中
// 请根据您的项目结构调整include路径
#include "recovery/log_manager.h"
#include "common/config.h"

/**
 * @brief 根据日志类型创建对应的LogRecord派生类实例
 * @param log_type 日志类型
 * @return 指向新创建的LogRecord对象的unique_ptr
 */
std::unique_ptr<LogRecord> create_log_record(LogType log_type) {
    switch (log_type) {
        case LogType::INSERT:
            return std::make_unique<InsertLogRecord>();
        case LogType::DELETE:
            return std::make_unique<DeleteLogRecord>();
        case LogType::UPDATE:
            return std::make_unique<UpdateLogRecord>();
        case LogType::BEGIN:
            return std::make_unique<BeginLogRecord>();
        case LogType::COMMIT:
            return std::make_unique<CommitLogRecord>();
        case LogType::ABORT:
            return std::make_unique<AbortLogRecord>();
        case LogType::BEGIN_CHECKPOINT:
            return std::make_unique<BeginCheckpointLogRecord>();
        case LogType::END_CHECKPOINT:
            return std::make_unique<EndCheckpointLogRecord>();
        // 如果您添加了CHECKPOINT日志，也可以在这里加上
        // case LogType::CHECKPOINT:
        //     return std::make_unique<CheckpointLogRecord>();
        default:
            return nullptr;
    }
}

/**
 * @brief 主函数：读取并打印日志文件内容
 */
int main(int argc, char** argv) {
    // 1. 检查命令行参数
    if (argc != 2) {
        std::cerr << "用法: " << argv[0] << " <日志文件路径>" << std::endl;
        return 1;
    }

    std::string log_file_path = argv[1];
    std::ifstream log_file(log_file_path, std::ios::in | std::ios::binary);

    // 2. 检查日志文件是否成功打开
    if (!log_file.is_open()) {
        std::cerr << "错误: 无法打开日志文件 " << log_file_path << std::endl;
        return 1;
    }

    std::cout << "--- 开始解析日志文件: " << log_file_path << " ---" << std::endl;
    
    // 使用一个足够大的缓冲区来读取每条日志
    char log_buffer[PAGE_SIZE];
    uint32_t log_record_count = 0;

    // 3. 循环读取日志文件，直到文件末尾
    while (true) {
        // 首先，尝试读取一个日志记录的头部
        log_file.read(log_buffer, LOG_HEADER_SIZE);

        // 如果读取失败（很可能是到了文件末尾），则退出循环
        if (log_file.gcount() == 0) {
            break;
        }
        if (log_file.gcount() < LOG_HEADER_SIZE) {
            std::cerr << "警告: 文件末尾存在不完整的日志头。" << std::endl;
            break;
        }

        // 从头部信息中解析出整条日志的长度
        uint32_t record_total_len = *reinterpret_cast<const uint32_t*>(log_buffer + OFFSET_LOG_TOT_LEN);
        if (record_total_len == 0 || record_total_len > PAGE_SIZE) {
            std::cerr << "错误: 检测到非法的日志记录长度 " << record_total_len << "，可能文件已损坏。" << std::endl;
            break;
        }

        // 读取该日志记录的剩余部分
        log_file.read(log_buffer + LOG_HEADER_SIZE, record_total_len - LOG_HEADER_SIZE);
        if (log_file.gcount() < record_total_len - LOG_HEADER_SIZE) {
            std::cerr << "警告: 文件末尾存在不完整的日志记录。" << std::endl;
            break;
        }

        // 现在 log_buffer 中包含了一条完整的日志记录
        // 从头部解析出日志类型
        LogType log_type = *reinterpret_cast<const LogType*>(log_buffer);

        // 使用工厂函数创建对应的日志记录对象
        auto log_record = create_log_record(log_type);

        if (log_record == nullptr) {
            std::cerr << "警告: 遇到未知的日志类型 " << static_cast<int>(log_type) << "，跳过该记录。" << std::endl;
            continue;
        }

        // 反序列化并打印
        log_record->deserialize(log_buffer);
        
        std::cout << "\n--- 日志 #" << log_record_count++ << " ---" << std::endl;
        log_record->format_print(); // 调用您实现的打印函数
    }

    log_file.close();
    std::cout << "\n--- 日志文件解析完毕 ---" << std::endl;

    return 0;
}