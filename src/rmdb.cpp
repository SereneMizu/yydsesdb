/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include <netinet/in.h>
#include <readline/history.h>
#include <readline/readline.h>
#include <setjmp.h>
#include <signal.h>
#include <unistd.h>
#include <sstream>
#include <algorithm>
#include <atomic>
#include <strings.h>

#include "analyze/analyze.h"
#include "errors.h"
#include "optimizer/optimizer.h"
#include "optimizer/plan.h"
#include "optimizer/planner.h"
#include "portal.h"
#include "recovery/log_recovery.h"
#include "optimizer/explain_plan.h"
#include "storage/buffer_pool_manager.h"

#define SOCK_PORT 8765
#define MAX_CONN_LIMIT 8

// 用于控制是否输出到文件的全局原子标志
std::atomic<bool> g_enable_output{true};
std::atomic<bool> should_exit{false};

// 构建全局所需的管理器对象
auto disk_manager = std::make_unique<DiskManager>();
auto log_manager = std::make_unique<LogManager>(disk_manager.get());
// ======================修改======================
// auto buffer_pool_manager = std::make_unique<BufferPoolManager>(BUFFER_POOL_SIZE, disk_manager.get());
auto buffer_pool_manager = std::make_unique<BufferPoolManager>(BUFFER_POOL_SIZE, disk_manager.get(), log_manager.get());
// ===============================================
auto rm_manager = std::make_unique<RmManager>(disk_manager.get(), buffer_pool_manager.get());
auto ix_manager = std::make_unique<IxManager>(disk_manager.get(), buffer_pool_manager.get());
auto sm_manager = std::make_unique<SmManager>(disk_manager.get(), buffer_pool_manager.get(), rm_manager.get(), ix_manager.get());
auto lock_manager = std::make_unique<LockManager>();
// ======================修改======================
// auto txn_manager = std::make_unique<TransactionManager>(lock_manager.get(), sm_manager.get());
auto txn_manager = std::make_unique<TransactionManager>(lock_manager.get(), sm_manager.get(), buffer_pool_manager.get());
// ===============================================
auto planner = std::make_unique<Planner>(sm_manager.get());
auto optimizer = std::make_unique<Optimizer>(sm_manager.get(), planner.get());
auto ql_manager = std::make_unique<QlManager>(sm_manager.get(), txn_manager.get(), nullptr);
auto portal = std::make_unique<Portal>(sm_manager.get());
auto analyze = std::make_unique<Analyze>(sm_manager.get());
auto recovery = std::make_unique<RecoveryManager>(disk_manager.get(), buffer_pool_manager.get(), sm_manager.get());
pthread_mutex_t *buffer_mutex;
pthread_mutex_t *sockfd_mutex;
// pthread_mutex_t *log_mutex;      // <--- 添加这行声明

void print_explain_plan(const ExplainPlanNode* node, int indent, std::stringstream& ss) {
    if (!node) return;
    for (int i = 0; i < indent; ++i) { ss << "\t"; }
    ss << node->ToString() << std::endl;

    if (!node->children.empty()) {
        // 只对非Join节点的子节点进行排序
        if (node->type == ExplainPlanNode::Type::Join) {
            for (const auto& child : node->children) {
                print_explain_plan(child.get(), indent + 1, ss);
            }
        } else {
            std::vector<const ExplainPlanNode*> child_pointers;
            for (const auto& child : node->children) {
                child_pointers.push_back(child.get());
            }
            
            std::sort(child_pointers.begin(), child_pointers.end(), 
                [](const ExplainPlanNode* a, const ExplainPlanNode* b) {
                    return CompareExplainPlanNodes(a, b);
                });
            
            for (const auto* child_ptr : child_pointers) {
                print_explain_plan(child_ptr, indent + 1, ss);
            }
        }
    }
}

static jmp_buf jmpbuf;
void sigint_handler(int signo) {
    should_exit = true;
    // 【修改】直接移除对 flush_log_to_disk 的调用
    // 在程序退出时，LogManager 的析构函数会自动处理最后的刷盘
    // if (log_manager) { // 使用全局指针前先检查是否为空
    //     log_manager->flush_log_to_disk();
    // }
    std::cout << "The Server receive Crtl+C, will been closed\n";
    longjmp(jmpbuf, 1);
}

// 判断当前正在执行的是显式事务还是单条SQL语句的事务，并更新事务ID
void SetTransaction(txn_id_t *txn_id, Context *context) {
    context->txn_ = txn_manager->get_transaction(*txn_id);
    if (context->txn_ == nullptr || context->txn_->get_state() == TransactionState::COMMITTED ||
        context->txn_->get_state() == TransactionState::ABORTED) {
        context->txn_ = txn_manager->begin(nullptr, context->log_mgr_);
        *txn_id = context->txn_->get_transaction_id();
        context->txn_->set_txn_mode(false);
    }
}

void *client_handler(void *sock_fd) {
    int fd = *((int *)sock_fd);
    pthread_mutex_unlock(sockfd_mutex);

    int i_recvBytes;
    // 接收客户端发送的请求
    char data_recv[BUFFER_LENGTH];
    // 需要返回给客户端的结果
    char *data_send = new char[BUFFER_LENGTH];
    // 需要返回给客户端的结果的长度
    int offset = 0;
    // 记录客户端当前正在执行的事务ID
    txn_id_t txn_id = INVALID_TXN_ID;

    std::string output = "establish client connection, sockfd: " + std::to_string(fd) + "\n";
    std::cout << output;

    while (true) {
        std::cout << "Waiting for request..." << std::endl;
        memset(data_recv, 0, BUFFER_LENGTH);

        i_recvBytes = read(fd, data_recv, BUFFER_LENGTH);

        if (i_recvBytes == 0) {
            std::cout << "Maybe the client has closed" << std::endl;
            break;
        }
        if (i_recvBytes == -1) {
            std::cout << "Client read error!" << std::endl;
            break;
        }

        if(i_recvBytes > 0 && data_recv[i_recvBytes-1] == '\n') data_recv[i_recvBytes-1] = '\0';
        if(i_recvBytes > 1 && data_recv[i_recvBytes-2] == '\r') data_recv[i_recvBytes-2] = '\0';

        if (strcmp(data_recv, "set output_file off") == 0) {
            g_enable_output = false;
            std::cout << "Disabled writing to output.txt" << std::endl;
            const char* msg = "Output to file is off.\n";
            if (write(fd, msg, strlen(msg)) == -1) break;
            continue;
        }

        printf("data: %s\n", data_recv);
        
        if (strcasecmp(data_recv, "crash") == 0) {
            std::cout << "Server crash" << std::endl;
            // ======================修改======================
            std::cout << "Simulating a server crash..." << std::endl;
            // std::abort() 会立即异常终止程序，
            std::abort();
            // ===============================================
            // exit(1);
        }

        if (strcmp(data_recv, "exit") == 0) {
            std::cout << "Client exit." << std::endl;
            break;
        }
        std::cout << "Read from client " << fd << ": " << data_recv << std::endl;

        memset(data_send, '\0', BUFFER_LENGTH);
        offset = 0;

        // 开启事务，初始化系统所需的上下文信息（包括事务对象指针、锁管理器指针、日志管理器指针、存放结果的buffer、记录结果长度的变量）
        // Context *context = new Context(lock_manager.get(), log_manager.get(), nullptr, data_send, &offset);
        
        // ======================修改======================
        Context *context = new Context(txn_manager.get(), lock_manager.get(), log_manager.get(), nullptr, data_send, &offset);
        // ================================================
        
        SetTransaction(&txn_id, context);

        // 用于判断是否已经调用了yy_delete_buffer来删除buf
        bool finish_analyze = false;
        pthread_mutex_lock(buffer_mutex);
        //main：创建词法缓冲区
        YY_BUFFER_STATE buf = yy_scan_string(data_recv);
        if (yyparse() == 0) {
            if (ast::parse_tree != nullptr) {
                // 检查是否EXPLAIN
                bool is_explain_query = false;
                if (auto select_ast = std::dynamic_pointer_cast<ast::SelectStmt>(ast::parse_tree)) {
                    if (select_ast->is_explain_) {
                        is_explain_query = true;
                        try {
                            auto plan = planner->CreateExplainPlan(*select_ast);

                            if (plan) {
                                std::stringstream ss;
                                print_explain_plan(plan.get(), 0, ss);
                                std::string result_str = ss.str();
                                
                                // 发送缓冲区
                                memcpy(data_send, result_str.c_str(), result_str.length());
                                offset = result_str.length();

                                // 文件
                                if (g_enable_output) {
                                    std::fstream outfile;
                                    outfile.open("output.txt", std::ios::out | std::ios::app); // 以追加模式打开
                                    outfile << result_str;
                                    outfile.close();
                                }
                            }
                        } catch (const RMDBError &e) {
                            std::string error_msg = e.what();
                            memcpy(data_send, error_msg.c_str(), error_msg.length());
                            offset = error_msg.length();
                        }
                    }
                }
                // 不是EXPLAIN
                if (!is_explain_query) {
                    try {
                        printf("开始 try\n");
                        // analyze and rewrite
                        //main：构造语义树
                        std::shared_ptr<Query> query = analyze->do_analyze(ast::parse_tree);
                        yy_delete_buffer(buf);
                        finish_analyze = true;
                        pthread_mutex_unlock(buffer_mutex);
                        // 优化器
                        printf("开始 优化\n");
                        //main：优化器生成逻辑计划
                        std::shared_ptr<Plan> plan = optimizer->plan_query(query, context);
                        printf("结束 优化\n");
                        // portal
                        printf("开始 portal\n");
                        //main：执行
                        std::shared_ptr<PortalStmt> portalStmt = portal->start(plan, context);
                        //main：获取结果
                        std::cout << "开始 portal run" << std::endl;
                        portal->run(portalStmt, ql_manager.get(), &txn_id, context);
                        printf("开始 portal drop\n");
                        portal->drop();
                    } catch (TransactionAbortException &e) {
                        printf("开始 TransactionAbortException\n");
                        // 事务需要回滚，需要把abort信息返回给客户端并写入output.txt文件中
                        std::string str = "abort\n";
                        memcpy(data_send, str.c_str(), str.length());
                        data_send[str.length()] = '\0';
                        offset = str.length();

                        // 回滚事务
                        txn_manager->abort(context->txn_, log_manager.get());
                        std::cout << e.GetInfo() << std::endl;

                        if (g_enable_output) {
                            std::fstream outfile;
                            outfile.open("output.txt", std::ios::out | std::ios::app);
                            outfile << str;
                            outfile.close();
                        }
                    } catch (RMDBError &e) {
                        printf("开始 RMDBError\n");

                        // 遇到异常，需要打印failure到output.txt文件中，并发异常信息返回给客户端
                        std::cerr << e.what() << std::endl;

                        memcpy(data_send, e.what(), e.get_msg_len());
                        data_send[e.get_msg_len()] = '\n';
                        data_send[e.get_msg_len() + 1] = '\0';
                        offset = e.get_msg_len() + 1;

                        // 将报错信息写入output.txt
                        if (g_enable_output) {
                            std::fstream outfile;
                            outfile.open("output.txt", std::ios::out | std::ios::app);
                            outfile << "failure\n";
                            outfile.close();
                        }
                    }
                }
            }
        }
        else
        {
            // 解析失败，输出failure到output.txt文件中
            std::string error_msg = "Parser Error";
            memcpy(data_send, error_msg.c_str(), error_msg.length());
            data_send[error_msg.length()] = '\n';
            data_send[error_msg.length() + 1] = '\0';
            offset = error_msg.length() + 1;

            
            if (g_enable_output) {
                std::fstream outfile;
                outfile.open("output.txt", std::ios::out | std::ios::app);
                outfile << "failure\n";
                outfile.close();
            }
        }

        if (finish_analyze == false) {
            yy_delete_buffer(buf);
            pthread_mutex_unlock(buffer_mutex);
        }
        // future TODO: 格式化 sql_handler.result, 传给客户端
        // send result with fixed format, use protobuf in the future
        if (write(fd, data_send, offset + 1) == -1) {
            break;
        }
        // 如果是单挑语句，需要按照一个完整的事务来执行，所以执行完当前语句后，自动提交事务
        // 下面的部分写完事务后解开.
        //************************************************************************************************************************************************************ */
        if (context->txn_->get_txn_mode() == false) {
            // 对于单条语句的事务，提交后立即重置状态
            txn_manager->commit(context->txn_, context->log_mgr_);
            context->txn_ = nullptr; // 重要：指针已失效，立即置空
            txn_id = INVALID_TXN_ID;
        } else {
            // 对于多语句事务（在 BEGIN...COMMIT 块内），
            // 仅在状态变为 COMMITTED/ABORTED 后才重置 txn_id
            if (context->txn_->get_state() == TransactionState::COMMITTED ||
                context->txn_->get_state() == TransactionState::ABORTED) {
                txn_id = INVALID_TXN_ID;
            }
        }
    }

    // Clear
    std::cout << "Terminating current client_connection..." << std::endl;
    close(fd);           // close a file descriptor.
    delete[] data_send;
    pthread_exit(NULL);  // terminate calling thread!
}

void start_server() {
    // init mutex
    buffer_mutex = (pthread_mutex_t *)malloc(sizeof(pthread_mutex_t));
    sockfd_mutex = (pthread_mutex_t *)malloc(sizeof(pthread_mutex_t));

    pthread_mutex_init(buffer_mutex, nullptr);
    pthread_mutex_init(sockfd_mutex, nullptr);

    int sockfd_server;
    int fd_temp;
    struct sockaddr_in s_addr_in {};

    // 初始化连接
    sockfd_server = socket(AF_INET, SOCK_STREAM, 0);  // ipv4,TCP
    assert(sockfd_server != -1);
    int val = 1;
    setsockopt(sockfd_server, SOL_SOCKET, SO_REUSEADDR, &val, sizeof(val));

    // before bind(), set the attr of structure sockaddr.
    memset(&s_addr_in, 0, sizeof(s_addr_in));
    s_addr_in.sin_family = AF_INET;
    s_addr_in.sin_addr.s_addr = htonl(INADDR_ANY);
    s_addr_in.sin_port = htons(SOCK_PORT);
    fd_temp = bind(sockfd_server, (struct sockaddr *)(&s_addr_in), sizeof(s_addr_in));
    if (fd_temp == -1) {
        std::cout << "Bind error!" << std::endl;
        exit(1);
    }

    fd_temp = listen(sockfd_server, MAX_CONN_LIMIT);
    if (fd_temp == -1) {
        std::cout << "Listen error!" << std::endl;
        exit(1);
    }

    while (!should_exit) {
        std::cout << "Waiting for new connection..." << std::endl;
        pthread_t thread_id;
        struct sockaddr_in s_addr_client {};
        int client_length = sizeof(s_addr_client);

        if (setjmp(jmpbuf)) {
            std::cout << "Break from Server Listen Loop\n";
            break;
        }

        // Block here. Until server accepts a new connection.
        pthread_mutex_lock(sockfd_mutex);
        int sockfd = accept(sockfd_server, (struct sockaddr *)(&s_addr_client), (socklen_t *)(&client_length));
        if (sockfd == -1) {
            std::cout << "Accept error!" << std::endl;
            continue;  // ignore current socket ,continue while loop.
        }

        // 和客户端建立连接，并开启一个线程负责处理客户端请求
        if (pthread_create(&thread_id, nullptr, &client_handler, (void *)(&sockfd)) != 0) {
            std::cout << "Create thread fail!" << std::endl;
            break;  // break while loop
        }
    }

    // Clear
    std::cout << " Try to close all client-connection.\n";
    int ret = shutdown(sockfd_server, SHUT_WR);  // shut down the all or part of a full-duplex connection.
    if (ret == -1) {
        printf("%s\n", strerror(errno));
    }
    //    assert(ret != -1);
    sm_manager->close_db();
    std::cout << " DB has been closed.\n";
    std::cout << "Server shuts down." << std::endl;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        // 需要指定数据库名称
        std::cerr << "Usage: " << argv[0] << " <database>" << std::endl;
        exit(1);
    }

    // ======================修改======================
    // log_mutex = (pthread_mutex_t *)malloc(sizeof(pthread_mutex_t));
    // pthread_mutex_init(log_mutex, nullptr);
    // ===============================================

    signal(SIGINT, sigint_handler);
    try {
        std::cout << "\n"
                     "  _____  __  __ _____  ____  \n"
                     " |  __ \\|  \\/  |  __ \\|  _ \\ \n"
                     " | |__) | \\  / | |  | | |_) |\n"
                     " |  _  /| |\\/| | |  | |  _ < \n"
                     " | | \\ \\| |  | | |__| | |_) |\n"
                     " |_|  \\_\\_|  |_|_____/|____/ \n"
                     "\n"
                     "Welcome to RMDB!\n"
                     "Type 'help;' for help.\n"
                     "\n";
        // Database name is passed by args
        std::string db_name = argv[1];
        if (!sm_manager->is_dir(db_name)) {
            // Database not found, create a new one
            sm_manager->create_db(db_name);
        }
        // Open database
        sm_manager->open_db(db_name);

        // ======================修改======================
        // 3. 执行恢复流程，并将log_manager和txn_manager的指针作为参数传入
        recovery->Recover(log_manager.get(), txn_manager.get());
        // ------------------
        // ===============================================

        // recovery database
        // recovery->analyze();
        // recovery->redo();
        // recovery->undo();

        // 开启服务端，开始接受客户端连接
        start_server();
    } catch (RMDBError &e) {
        std::cout << "end" << std::endl;
        std::cerr << e.what() << std::endl;
        exit(1);
    }
    return 0;
}
