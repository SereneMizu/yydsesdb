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
 * @file execution_manager.h
 * @brief 查询执行管理器头文件
 * @description: 定义了QlManager类，负责管理和执行SQL查询计划
 */

#pragma once

#include <cassert>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "execution_defs.h"
#include "record/rm.h"
#include "system/sm.h"
#include "common/context.h"
#include "common/common.h"
#include "optimizer/plan.h"
#include "executor_abstract.h"
#include "transaction/transaction_manager.h"
#include "optimizer/planner.h"

class Planner;

/**
 * @class QlManager
 * @brief 查询执行管理器
 * @description: 负责管理和执行SQL查询计划，包括DDL、DML、查询等操作
 */
class QlManager {
   private:
    SmManager *sm_manager_;        ///< 系统管理器，负责元数据管理
    TransactionManager *txn_mgr_;  ///< 事务管理器，负责事务控制
    Planner *planner_;             ///< 查询计划器，负责生成执行计划

   public:
    /**
     * @brief 构造函数
     * @param sm_manager 系统管理器指针
     * @param txn_mgr 事务管理器指针
     * @param planner 查询计划器指针
     */
    QlManager(SmManager *sm_manager, TransactionManager *txn_mgr, Planner *planner) 
        : sm_manager_(sm_manager),  txn_mgr_(txn_mgr), planner_(planner) {}

    /**
     * @brief 执行多种类型的查询
     * @param plan 查询计划
     * @param context 执行上下文
     */
    void run_mutli_query(std::shared_ptr<Plan> plan, Context *context);
    
    /**
     * @brief 执行工具命令
     * @param plan 查询计划
     * @param txn_id 事务ID指针
     * @param context 执行上下文
     */
    void run_cmd_utility(std::shared_ptr<Plan> plan, txn_id_t *txn_id, Context *context);
    
    /**
     * @brief 执行SELECT语句
     * @param executorTreeRoot 执行器树根节点
     * @param sel_cols 选择的列信息
     * @param context 执行上下文
     */
    void select_from(std::unique_ptr<AbstractExecutor> executorTreeRoot, std::vector<TabCol> sel_cols,
                        Context *context);

    /**
     * @brief 执行DML语句
     * @param exec 执行器
     */
    void run_dml(std::unique_ptr<AbstractExecutor> exec);
};
