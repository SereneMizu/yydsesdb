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
 * @file rmdb.cpp
 * @brief RMDB数据库系统主程序文件
 * 
 * 本文件实现了RMDB数据库系统的主要功能，包括：
 * - 数据库服务器的启动和管理
 * - 客户端连接处理
 * - SQL语句解析、优化和执行
 * - 事务管理
 * - 网络通信
 * 
 * @author RMDB Team
 * @date 2023
 */

// 系统头文件
#include <netinet/in.h>     // 网络地址结构定义
#include <readline/history.h> // readline历史功能
#include <readline/readline.h> // readline交互式输入
#include <setjmp.h>         // 非局部跳转
#include <signal.h>         // 信号处理
#include <unistd.h>         // UNIX标准定义

// C++标准库
#include <algorithm>        // 算法库
#include <atomic>           // 原子操作
#include <sstream>          // 字符串流

// RMDB系统头文件
#include "analyze/analyze.h"           // SQL语义分析器
#include "common/config.h"             // 系统配置
#include "errors.h"                    // 错误定义
#include "optimizer/explain_plan.h"    // 执行计划解释器
#include "optimizer/optimizer.h"       // 查询优化器
#include "optimizer/plan.h"            // 执行计划
#include "optimizer/planner.h"         // 计划生成器
#include "portal.h"                    // 查询门户
#include "recovery/log_recovery.h"     // 日志恢复
#include "storage/buffer_pool_manager.h" // 缓冲池管理器

// 网络配置常量
#define SOCK_PORT 8765          // 服务器监听端口号
#define MAX_CONN_LIMIT 8        // 最大并发连接数

// 全局控制变量
static bool should_exit = false;  // 服务器退出标志

// ==================== 全局管理器对象初始化 ====================
// 按照依赖关系顺序创建各个管理器组件

// 存储层管理器
auto disk_manager = std::make_unique<DiskManager>();  // 磁盘管理器，负责页面的读写
auto buffer_pool_manager = std::make_unique<BufferPoolManager>(BUFFER_POOL_SIZE, disk_manager.get());  // 缓冲池管理器，管理内存中的页面

// 记录和索引管理器
auto rm_manager = std::make_unique<RmManager>(disk_manager.get(), buffer_pool_manager.get());  // 记录管理器，处理表记录的增删改查
auto ix_manager = std::make_unique<IxManager>(disk_manager.get(), buffer_pool_manager.get());  // 索引管理器，处理B+树索引

// 系统管理器
auto sm_manager = std::make_unique<SmManager>(disk_manager.get(), buffer_pool_manager.get(), rm_manager.get(), ix_manager.get());  // 系统管理器，管理数据库元数据

// 并发控制管理器
auto lock_manager = std::make_unique<LockManager>();  // 锁管理器，处理并发控制
auto txn_manager = std::make_unique<TransactionManager>(lock_manager.get(), sm_manager.get());  // 事务管理器，管理事务的生命周期

// 查询处理管理器
auto planner = std::make_unique<Planner>(sm_manager.get());  // 计划生成器，将SQL转换为执行计划
auto optimizer = std::make_unique<Optimizer>(sm_manager.get(), planner.get());  // 查询优化器，优化执行计划
auto ql_manager = std::make_unique<QlManager>(sm_manager.get(), txn_manager.get(), nullptr);  // 查询语言管理器，执行SQL语句

// 日志和恢复管理器
auto log_manager = std::make_unique<LogManager>(disk_manager.get());  // 日志管理器，管理WAL日志
auto recovery = std::make_unique<RecoveryManager>(disk_manager.get(), buffer_pool_manager.get(), sm_manager.get());  // 恢复管理器，处理崩溃恢复

// 查询门户和分析器
auto portal = std::make_unique<Portal>(sm_manager.get());  // 查询门户，管理查询执行状态
auto analyze = std::make_unique<Analyze>(sm_manager.get());  // 语义分析器，进行SQL语义分析

// 线程同步互斥锁
pthread_mutex_t *buffer_mutex;   // 缓冲区访问互斥锁
pthread_mutex_t *sockfd_mutex;   // 套接字文件描述符互斥锁

/**
 * @brief 递归打印执行计划树
 * 
 * 以树形结构打印查询执行计划，支持缩进显示层次关系
 * 
 * @param node 执行计划节点指针
 * @param indent 当前缩进级别
 * @param ss 输出字符串流
 */
void print_explain_plan(const ExplainPlanNode *node, int indent, std::stringstream &ss) {
    if (!node) return;  // 空节点直接返回
    
    // 添加缩进，表示树的层次结构
    for (int i = 0; i < indent; ++i) {
        ss << "\t";
    }
    // 输出当前节点的字符串表示
    ss << node->ToString() << std::endl;

    // 递归处理子节点
    if (!node->children.empty()) {
        // 只对非Join节点的子节点进行排序
        if (node->type == ExplainPlanNode::Type::Join) {
            // Join节点保持原有顺序，因为左右子树的顺序很重要
            for (const auto &child : node->children) {
                print_explain_plan(child.get(), indent + 1, ss);
            }
        } else {
            // 非Join节点对子节点进行排序，便于输出的一致性
            std::vector<const ExplainPlanNode *> child_pointers;
            for (const auto &child : node->children) {
                child_pointers.push_back(child.get());
            }

            // 使用自定义比较函数对子节点排序
            std::sort(child_pointers.begin(), child_pointers.end(),
                      [](const ExplainPlanNode *a, const ExplainPlanNode *b) {
                          return CompareExplainPlanNodes(a, b);
                      });

            // 递归打印排序后的子节点
            for (const auto *child_ptr : child_pointers) {
                print_explain_plan(child_ptr, indent + 1, ss);
            }
        }
    }
}

// 非局部跳转缓冲区，用于信号处理中的跳转
static jmp_buf jmpbuf;

/**
 * @brief SIGINT信号处理函数
 * 
 * 当接收到Ctrl+C信号时，优雅地关闭服务器：
 * 1. 设置退出标志
 * 2. 刷新日志到磁盘
 * 3. 通过longjmp跳出主循环
 * 
 * @param signo 信号编号
 */
void sigint_handler(int signo) {
    should_exit = true;  // 设置服务器退出标志
    log_manager->flush_log_to_disk();  // 确保所有日志都写入磁盘
    std::cout << "The Server receive Crtl+C, will been closed\n";
    longjmp(jmpbuf, 1);  // 跳转到setjmp设置的位置，优雅退出
}

/**
 * @brief 设置和管理事务上下文
 * 
 * 判断当前正在执行的是显式事务还是单条SQL语句的事务，并更新事务ID。
 * 如果当前没有活跃事务或事务已结束，则创建新的事务。
 * 
 * @param txn_id 事务ID指针，用于输入和输出事务ID
 * @param context 执行上下文，包含事务管理器等信息
 */
void SetTransaction(txn_id_t *txn_id, Context *context) {
    // 设置上下文中的事务管理器
    context->txn_mgr_ = txn_manager.get();
    
    // 根据事务ID获取当前事务
    context->txn_ = txn_manager->get_transaction(*txn_id);
    
    // 检查是否需要创建新事务：
    // 1. 事务不存在（txn_id为INVALID_TXN_ID）
    // 2. 事务已提交
    // 3. 事务已回滚
    if (context->txn_ == nullptr || context->txn_->get_state() == TransactionState::COMMITTED ||
        context->txn_->get_state() == TransactionState::ABORTED) {
        // 开始新事务
        context->txn_ = txn_manager->begin(nullptr, context->log_mgr_);
        // 更新事务ID
        *txn_id = context->txn_->get_transaction_id();
        // 设置为自动提交模式（单条SQL语句事务）
        context->txn_->set_txn_mode(false);
    }
}

/**
 * @brief 客户端连接处理函数
 * 
 * 每个客户端连接都会创建一个独立的线程来执行此函数。
 * 负责处理客户端的SQL请求，包括解析、优化、执行和返回结果。
 * 
 * @param sock_fd 客户端套接字文件描述符指针
 * @return void* 线程返回值（未使用）
 */
void *client_handler(void *sock_fd) {
    // 获取客户端套接字文件描述符
    int fd = *((int *)sock_fd);
    // 释放套接字互斥锁，允许其他线程处理新连接
    pthread_mutex_unlock(sockfd_mutex);

    // 网络通信相关变量
    int i_recvBytes;  // 接收到的字节数
    char data_recv[BUFFER_LENGTH];  // 接收客户端发送的请求缓冲区
    char *data_send = new char[BUFFER_LENGTH];  // 需要返回给客户端的结果缓冲区
    int offset = 0;  // 返回结果的长度偏移量
    
    // 事务管理
    txn_id_t txn_id = INVALID_TXN_ID;  // 记录客户端当前正在执行的事务ID

    // 输出客户端连接建立信息
    std::string output = "establish client connection, sockfd: " + std::to_string(fd) + "\n";
    std::cout << output;

    // ==================== 客户端请求处理主循环 ====================
    while (true) {
        // 清空接收缓冲区
        memset(data_recv, 0, BUFFER_LENGTH);

        // 从客户端读取请求数据
        i_recvBytes = read(fd, data_recv, BUFFER_LENGTH);

        // 检查连接状态
        if (i_recvBytes == 0) {
            // 客户端正常关闭连接
            std::cout << "Maybe the client has closed" << std::endl;
            break;
        }
        if (i_recvBytes == -1) {
            // 读取错误，可能是网络问题
            std::cout << "Client read error!" << std::endl;
            break;
        }

        // 处理特殊命令
        if (strcmp(data_recv, "exit") == 0) {
            // 客户端发送退出命令
            std::cout << "Client exit." << std::endl;
            break;
        }
        if (strcmp(data_recv, "crash") == 0) {
            // 测试用的崩溃命令，强制服务器退出
            std::cout << "Server crash" << std::endl;
            exit(1);
        }

        // 调试信息：显示从客户端读取的内容
        // std::cout << "Read from client " << fd << ": " << data_recv << std::endl;

        // 初始化响应缓冲区
        memset(data_send, '\0', BUFFER_LENGTH);
        offset = 0;

        // ==================== SQL处理准备阶段 ====================
        // 创建执行上下文，包含事务管理器、锁管理器、日志管理器等
        Context *context = new Context(lock_manager.get(), log_manager.get(), nullptr, data_send, &offset);
        // 设置或获取当前事务
        SetTransaction(&txn_id, context);

        // 词法分析缓冲区管理标志
        bool finish_analyze = false;  // 用于判断是否已经调用了yy_delete_buffer来删除buf
        
        // 获取缓冲区互斥锁，保护词法分析器的全局状态
        pthread_mutex_lock(buffer_mutex);
        // ==================== SQL解析阶段 ====================
        // 创建词法分析缓冲区，将SQL字符串转换为token流
        YY_BUFFER_STATE buf = yy_scan_string(data_recv);
        
        // 进行语法分析，构建抽象语法树(AST)
        if (yyparse() == 0) {
            // 语法分析成功，检查是否生成了AST
            if (ast::parse_tree != nullptr) {
                // ==================== EXPLAIN查询处理 ====================
                bool is_explain_query = false;
                // 检查是否为EXPLAIN查询
                if (auto select_ast = std::dynamic_pointer_cast<ast::SelectStmt>(ast::parse_tree)) {
                    if (select_ast->is_explain_) {
                        is_explain_query = true;
                        try {
                            // 生成执行计划解释
                            auto plan = planner->CreateExplainPlan(*select_ast);

                            if (plan) {
                                // 将执行计划转换为字符串
                                std::stringstream ss;
                                print_explain_plan(plan.get(), 0, ss);
                                std::string result_str = ss.str();

                                // 将结果复制到发送缓冲区
                                memcpy(data_send, result_str.c_str(), result_str.length());
                                offset = result_str.length();

                                // 将结果写入输出文件（用于测试验证）
                                std::fstream outfile;
                                outfile.open("output.txt", std::ios::out | std::ios::app);  // 以追加模式打开
                                outfile << result_str;
                                outfile.close();
                            }
                        } catch (const RMDBError &e) {
                            // EXPLAIN查询执行出错，返回错误信息
                            std::string error_msg = e.what();
                            memcpy(data_send, error_msg.c_str(), error_msg.length());
                            offset = error_msg.length();
                        }
                    }
                }
                // ==================== 普通SQL查询处理 ====================
                if (!is_explain_query) {
                    try {
                        // 语义分析：将AST转换为查询对象
                        std::shared_ptr<Query> query = analyze->do_analyze(ast::parse_tree);
                        
                        // 释放词法分析缓冲区
                        yy_delete_buffer(buf);
                        finish_analyze = true;
                        // 释放缓冲区互斥锁
                        pthread_mutex_unlock(buffer_mutex);

                        // 查询优化：生成优化后的执行计划
                        std::shared_ptr<Plan> plan = optimizer->plan_query(query, context);

                        // ==================== 查询执行阶段 ====================
                        // 创建查询门户，准备执行
                        std::shared_ptr<PortalStmt> portalStmt = portal->start(plan, context);

                        // 执行查询计划，结果会写入context的缓冲区
                        portal->run(portalStmt, ql_manager.get(), &txn_id, context);

                        // 清理查询门户资源
                        portal->drop();
                    } catch (TransactionAbortException &e) {
                        // ==================== 事务回滚异常处理 ====================
                        // 事务需要回滚，返回abort信息给客户端
                        std::string str = "abort\n";
                        memcpy(data_send, str.c_str(), str.length());
                        data_send[str.length()] = '\0';
                        offset = str.length();

                        // 执行事务回滚操作
                        txn_manager->abort(context->txn_, log_manager.get());
                        txn_id = INVALID_TXN_ID;  // 重置事务ID
                        
                        // 输出异常信息到控制台
                        std::cout << e.GetInfo() << std::endl;
                        
                        // 如果启用了输出文件记录，写入abort信息
                        if (write_position_output) {
                            std::fstream outfile;
                            outfile.open("output.txt", std::ios::out | std::ios::app);
                            outfile << str;
                            outfile.close();
                        }

                    } catch (RMDBError &e) {
                        // ==================== 一般数据库错误处理 ====================
                        // 输出错误信息到控制台
                        std::cerr << e.what() << std::endl;

                        // 将错误信息复制到发送缓冲区
                        memcpy(data_send, e.what(), e.get_msg_len());
                        data_send[e.get_msg_len()] = '\n';
                        data_send[e.get_msg_len() + 1] = '\0';
                        offset = e.get_msg_len() + 1;

                        // 如果启用了输出文件记录，写入failure标记
                        if (write_position_output) {
                            std::fstream outfile;
                            outfile.open("output.txt", std::ios::out | std::ios::app);
                            outfile << "failure\n";
                            outfile.close();
                        }
                    }
                }
            }
        } else {
            // ==================== SQL解析失败处理 ====================
            // 构造解析错误消息
            std::string error_msg = "Parser Error";
            memcpy(data_send, error_msg.c_str(), error_msg.length());
            data_send[error_msg.length()] = '\n';
            data_send[error_msg.length() + 1] = '\0';
            offset = error_msg.length() + 1;
            
            // 如果启用了输出文件记录，写入failure标记
            if (write_position_output) {
                std::fstream outfile;
                outfile.open("output.txt", std::ios::out | std::ios::app);
                outfile << "failure\n";
                outfile.close();
            }
        }

        // ==================== 清理资源 ====================
        // 如果语义分析未完成，需要清理词法分析缓冲区和释放互斥锁
        if (finish_analyze == false) {
            yy_delete_buffer(buf);
            pthread_mutex_unlock(buffer_mutex);
        }
        
        // ==================== 发送响应给客户端 ====================
        // TODO: 未来使用protobuf格式化结果
        if (write(fd, data_send, offset + 1) == -1) {
            break;  // 发送失败，退出客户端处理循环
        }
        
        // ==================== 自动事务提交 ====================
        // 如果是自动提交模式（单条语句事务），执行完当前语句后自动提交事务
        if (context->txn_->get_txn_mode() == false) {
            txn_manager->commit(context->txn_, context->log_mgr_);
            // 事务提交后，重置txn_id，下次SetTransaction会创建新事务
            txn_id = INVALID_TXN_ID;
        }
    }

    // ==================== 客户端连接清理 ====================
    std::cout << "Terminating current client_connection..." << std::endl;
    close(fd);           // 关闭客户端套接字文件描述符
    pthread_exit(NULL);  // 终止当前客户端处理线程
}

/**
 * 启动数据库服务器
 * 功能：初始化网络服务，监听客户端连接，为每个连接创建处理线程
 */
void start_server() {
    // ==================== 初始化互斥锁 ====================
    // 分配并初始化各种互斥锁，用于多线程同步
    buffer_mutex = (pthread_mutex_t *)malloc(sizeof(pthread_mutex_t));  // 缓冲区访问锁
    sockfd_mutex = (pthread_mutex_t *)malloc(sizeof(pthread_mutex_t));  // 套接字访问锁
    log_mutex = (pthread_mutex_t *)malloc(sizeof(pthread_mutex_t));     // 日志访问锁
    pthread_mutex_init(log_mutex, nullptr);
    pthread_mutex_init(buffer_mutex, nullptr);
    pthread_mutex_init(sockfd_mutex, nullptr);

    // ==================== 网络变量声明 ====================
    int sockfd_server;              // 服务器套接字文件描述符
    int fd_temp;                    // 临时文件描述符，用于函数返回值检查
    struct sockaddr_in s_addr_in{}; // 服务器地址结构

    // ==================== 创建服务器套接字 ====================
    sockfd_server = socket(AF_INET, SOCK_STREAM, 0);  // 创建IPv4 TCP套接字
    assert(sockfd_server != -1);  // 确保套接字创建成功
    
    // 设置套接字选项，允许地址重用（避免TIME_WAIT状态导致的绑定失败）
    int val = 1;
    setsockopt(sockfd_server, SOL_SOCKET, SO_REUSEADDR, &val, sizeof(val));

    // ==================== 配置服务器地址 ====================
    // 清零地址结构，避免未初始化的字段
    memset(&s_addr_in, 0, sizeof(s_addr_in));
    s_addr_in.sin_family = AF_INET;                    // 设置地址族为IPv4
    s_addr_in.sin_addr.s_addr = htonl(INADDR_ANY);     // 绑定到所有可用网络接口
    s_addr_in.sin_port = htons(SOCK_PORT);             // 设置监听端口（网络字节序）
    
    // ==================== 绑定地址到套接字 ====================
    fd_temp = bind(sockfd_server, (struct sockaddr *)(&s_addr_in), sizeof(s_addr_in));
    if (fd_temp == -1) {
        std::cout << "Bind error!" << std::endl;
        exit(1);  // 绑定失败，退出程序
    }

    // ==================== 开始监听连接 ====================
    fd_temp = listen(sockfd_server, MAX_CONN_LIMIT);  // 设置监听队列最大长度
    if (fd_temp == -1) {
        std::cout << "Listen error!" << std::endl;
        exit(1);  // 监听失败，退出程序
    }

    // ==================== 服务器主循环 ====================
    while (!should_exit) {
        std::cout << "Waiting for new connection..." << std::endl;
        
        // 声明线程和客户端地址相关变量
        pthread_t thread_id;                    // 新线程ID
        struct sockaddr_in s_addr_client{};     // 客户端地址结构
        int client_length = sizeof(s_addr_client); // 客户端地址结构长度

        // ==================== 信号处理检查点 ====================
        // 检查是否收到中断信号（如Ctrl+C），如果是则跳出循环
        if (setjmp(jmpbuf)) {
            std::cout << "Break from Server Listen Loop\n";
            break;
        }

        // ==================== 接受客户端连接 ====================
        // 加锁保护套接字操作（多线程安全）
        pthread_mutex_lock(sockfd_mutex);
        // 阻塞等待客户端连接
        int sockfd = accept(sockfd_server, (struct sockaddr *)(&s_addr_client), (socklen_t *)(&client_length));
        if (sockfd == -1) {
            std::cout << "Accept error!" << std::endl;
            continue;  // 忽略当前连接错误，继续等待下一个连接
        }

        // ==================== 创建客户端处理线程 ====================
        // 为每个客户端连接创建独立的处理线程
        if (pthread_create(&thread_id, nullptr, &client_handler, (void *)(&sockfd)) != 0) {
            std::cout << "Create thread fail!" << std::endl;
            break;  // 线程创建失败，退出主循环
        }
    }

    // ==================== 服务器清理工作 ====================
    std::cout << " Try to close all client-connection.\n";
    
    // 关闭服务器套接字的写端，停止接受新连接
    int ret = shutdown(sockfd_server, SHUT_WR);
    if (ret == -1) {
        printf("%s\n", strerror(errno));  // 输出错误信息
    }
    
    // 关闭数据库，释放所有资源
    sm_manager->close_db();
    std::cout << " DB has been closed.\n";
    std::cout << "Server shuts down." << std::endl;
}

/**
 * 主函数：程序入口点
 * 参数：argc - 命令行参数个数，argv - 命令行参数数组
 * 功能：初始化数据库系统，启动服务器
 */
int main(int argc, char **argv) {
    // ==================== 命令行参数检查 ====================
    if (argc != 2) {
        // 必须指定数据库名称作为参数
        std::cerr << "Usage: " << argv[0] << " <database>" << std::endl;
        exit(1);
    }

    // ==================== 信号处理设置 ====================
    signal(SIGINT, sigint_handler);  // 注册Ctrl+C信号处理函数
    try {
        // ==================== 显示欢迎信息 ====================
        std::cout << "\n"
                     "  _____  __  __ _____  ____  \n"
                     " |  __ \\|  \/  |  __ \\|  _ \\ \n"
                     " | |__) | \\  / | |  | | |_) |\n"
                     " |  _  /| |\/| | |  | |  _ < \n"
                     " | | \\ \\| |  | | |__| | |_) |\n"
                     " |_|  \_\_|  |_|_____/|____/ \n"
                     "\n"
                     "Welcome to RMDB!\n"
                     "Type 'help;' for help.\n"
                     "\n";
        
        // ==================== 数据库初始化 ====================
        // 从命令行参数获取数据库名称
        std::string db_name = argv[1];
        
        // 检查数据库是否存在，不存在则创建新数据库
        if (!sm_manager->is_dir(db_name)) {
            sm_manager->create_db(db_name);  // 创建新数据库
        }
        
        // 打开指定的数据库
        sm_manager->open_db(db_name);
        
        // ==================== 数据库恢复 ====================
        // 执行崩溃恢复的三个阶段：分析、重做、撤销
        recovery->analyze();  // 分析阶段：扫描日志，确定恢复起点
        recovery->redo();     // 重做阶段：重新执行已提交事务的操作
        recovery->undo();     // 撤销阶段：回滚未提交事务的操作

        // ==================== 启动服务器 ====================
        // 启动网络服务，开始监听和处理客户端连接
        start_server();
        
    } catch (RMDBError &e) {
        // ==================== 异常处理 ====================
        // 捕获数据库相关异常，输出错误信息并退出
        std::cout << "end" << std::endl;
        std::cerr << e.what() << std::endl;
        exit(1);
    }
    
    // ==================== 程序正常结束 ====================
    return 0;  // 返回成功状态码
}
