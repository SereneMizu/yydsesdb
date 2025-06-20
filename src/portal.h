/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#pragma once


#include <string>
#include "common/common.h"
#include "execution/execution_agg.h"
#include "execution/execution_sort.h"
#include "execution/executor_abstract.h"
#include "execution/executor_delete.h"
#include "execution/executor_index_scan.h"
#include "execution/executor_insert.h"
#include "execution/executor_nestedloop_join.h"
#include "execution/executor_projection.h"
#include "execution/executor_seq_scan.h"
#include "execution/executor_update.h"
#include "optimizer/plan.h"

typedef enum portalTag
{
    PORTAL_Invalid_Query = 0,
    PORTAL_ONE_SELECT,
    PORTAL_DML_WITHOUT_SELECT,
    PORTAL_MULTI_QUERY,
    PORTAL_CMD_UTILITY
} portalTag;

struct PortalStmt
{
    portalTag tag;

    std::vector<TabCol> sel_cols;
    std::unique_ptr<AbstractExecutor> root;
    std::shared_ptr<Plan> plan;

    PortalStmt(portalTag tag_, std::vector<TabCol> sel_cols_, std::unique_ptr<AbstractExecutor> root_, std::shared_ptr<Plan> plan_) : tag(tag_), sel_cols(std::move(sel_cols_)), root(std::move(root_)), plan(std::move(plan_)) {}
};

class Portal
{
private:
    SmManager *sm_manager_;

public:
    Portal(SmManager *sm_manager) : sm_manager_(sm_manager) {}
    ~Portal() {}
    // 将查询执行计划转换成对应的算子树
    std::shared_ptr<PortalStmt> start(std::shared_ptr<Plan> plan, Context *context)
    {
        // 这里可以将select进行拆分，例如：一个select，带有return的select等
        std::cout << "开始 获取算子" << std::endl;
        if (auto x = std::dynamic_pointer_cast<OtherPlan>(plan))
        {
            std::cout << "开始 dynamic_pointer_cast OtherPlan" << std::endl;
            return std::make_shared<PortalStmt>(PORTAL_CMD_UTILITY, std::vector<TabCol>(), std::unique_ptr<AbstractExecutor>(), plan);
        }
        else if (auto x = std::dynamic_pointer_cast<SetKnobPlan>(plan))
        {
            std::cout << "开始 dynamic_pointer_cast SetKnobPlan" << std::endl;
            return std::make_shared<PortalStmt>(PORTAL_CMD_UTILITY, std::vector<TabCol>(), std::unique_ptr<AbstractExecutor>(), plan);
        }
        else if (auto x = std::dynamic_pointer_cast<DDLPlan>(plan))
        {
            std::cout << "开始 dynamic_pointer_cast DDLPlan" << std::endl;
            return std::make_shared<PortalStmt>(PORTAL_MULTI_QUERY, std::vector<TabCol>(), std::unique_ptr<AbstractExecutor>(), plan);
        }
        else if (auto x = std::dynamic_pointer_cast<DMLPlan>(plan))
        {
            std::cout << "开始 dynamic_pointer_cast DMLPlan" << std::endl;
            switch (x->tag)
            {
            case T_select:
            {
                std::cout << "开始 T_select" << std::endl;
                std::cout << "开始 dynamic_pointer_cast" << std::endl;
                std::shared_ptr<ProjectionPlan> p = std::dynamic_pointer_cast<ProjectionPlan>(x->subplan_);
                std::cout << "开始 convert_plan_executor" << std::endl;
                std::unique_ptr<AbstractExecutor> root = convert_plan_executor(p, context);
                std::cout << "开始 make_shared" << std::endl;
                return std::make_shared<PortalStmt>(PORTAL_ONE_SELECT, std::move(p->sel_cols_), std::move(root), plan);
            }

            case T_Update:
            {
                std::unique_ptr<AbstractExecutor> scan = convert_plan_executor(x->subplan_, context);
                std::vector<Rid> rids;
                for (scan->beginTuple(); !scan->is_end(); scan->nextTuple())
                {
                    rids.push_back(scan->rid());
                }
                std::unique_ptr<AbstractExecutor> root = std::make_unique<UpdateExecutor>(sm_manager_,
                                                                                          x->tab_name_, x->set_clauses_, x->conds_, rids, context);
                return std::make_shared<PortalStmt>(PORTAL_DML_WITHOUT_SELECT, std::vector<TabCol>(), std::move(root), plan);
            }
            case T_Delete:
            {
                std::unique_ptr<AbstractExecutor> scan = convert_plan_executor(x->subplan_, context);
                std::vector<Rid> rids;
                for (scan->beginTuple(); !scan->is_end(); scan->nextTuple())
                {
                    rids.push_back(scan->rid());
                }

                std::unique_ptr<AbstractExecutor> root =
                    std::make_unique<DeleteExecutor>(sm_manager_, x->tab_name_, x->conds_, rids, context);

                return std::make_shared<PortalStmt>(PORTAL_DML_WITHOUT_SELECT, std::vector<TabCol>(), std::move(root), plan);
            }

            case T_Insert:
            {
                std::cout << "开始 make_unique" << std::endl;
                std::unique_ptr<AbstractExecutor> root =
                    std::make_unique<InsertExecutor>(sm_manager_, x->tab_name_, x->values_, context);
                std::cout << "开始 make_shared" << std::endl;
                return std::make_shared<PortalStmt>(PORTAL_DML_WITHOUT_SELECT, std::vector<TabCol>(), std::move(root), plan);
            }

            default:
                throw InternalError("Unexpected field type");
                break;
            }
        }
        else
        {
            throw InternalError("Unexpected field type");
        }
        return nullptr;
    }

    // 遍历算子树并执行算子生成执行结果
    void run(std::shared_ptr<PortalStmt> portal, QlManager *ql, txn_id_t *txn_id, Context *context)
    {
        printf("开始 run\n");
        switch (portal->tag)
        {
        case PORTAL_ONE_SELECT:
        {
            printf("开始 PORTAL_ONE_SELECT\n");
            ql->select_from(std::move(portal->root), std::move(portal->sel_cols), context);
            printf("结束 PORTAL_ONE_SELECT\n");
            break;
        }

        case PORTAL_DML_WITHOUT_SELECT:
        {
            printf("开始 PORTAL_DML_WITHOUT_SELECT\n");
            ql->run_dml(std::move(portal->root));
            printf("结束 PORTAL_DML_WITHOUT_SELECT\n");
            break;
        }
        case PORTAL_MULTI_QUERY:
        {
            printf("开始 PORTAL_MULTI_QUERY\n");
            ql->run_mutli_query(portal->plan, context);
            printf("结束 PORTAL_MULTI_QUERY\n");

            break;
        }
        case PORTAL_CMD_UTILITY:
        {
            printf("开始 PORTAL_CMD_UTILITY\n");
            ql->run_cmd_utility(portal->plan, txn_id, context);
            printf("结束 PORTAL_CMD_UTILITY\n");
            break;
        }
        default:
        {
            throw InternalError("Unexpected field type");
        }
        }
        printf("结束 run\n");
    }

    // 清空资源
    void drop() {}

    std::unique_ptr<AbstractExecutor> convert_plan_executor(std::shared_ptr<Plan> plan, Context *context)
    {
        if (auto x = std::dynamic_pointer_cast<ProjectionPlan>(plan))
        {
            std::cout << "开始 ProjectionPlan" << std::endl;
            return std::make_unique<ProjectionExecutor>(convert_plan_executor(x->subplan_, context),
                                                        x->sel_cols_, x->is_agg_);
        }
        else if (auto x = std::dynamic_pointer_cast<ScanPlan>(plan))
        {
            std::cout << "开始 ScanPlan" << std::endl;
            //子查询计划转化为算子
            for(auto& cond:x->conds_) {
                cond.exec = convert_plan_executor(cond.plan, context);
            }
            if (x->tag == T_SeqScan)
            {
                std::cout << "结束 ScanPlan T_SeqScan" << std::endl;
                return std::make_unique<SeqScanExecutor>(sm_manager_, x->tab_name_, x->conds_, context);
            }
            else
            {
                std::cout << "结束 ScanPlan 其他" << std::endl;
                return std::make_unique<IndexScanExecutor>(sm_manager_, x->tab_name_, x->conds_, x->index_col_names_, context);
            }
        }
        else if (auto x = std::dynamic_pointer_cast<JoinPlan>(plan))
        {
            std::cout << "开始 JoinPlan" << std::endl;
            std::unique_ptr<AbstractExecutor> left = convert_plan_executor(x->left_, context);
            std::unique_ptr<AbstractExecutor> right = convert_plan_executor(x->right_, context);
            std::unique_ptr<AbstractExecutor> join = std::make_unique<NestedLoopJoinExecutor>(
                std::move(left),
                std::move(right), std::move(x->conds_));
            return join;
        }
        else if (auto x = std::dynamic_pointer_cast<SortPlan>(plan))
        {
            std::cout << "开始 SortPlan" << std::endl;
            // return std::make_unique<SortExecutor>(convert_plan_executor(x->subplan_, context),
                                                //   x->sel_col_, x->is_desc_);
            return std::make_unique<SortExecutor>(convert_plan_executor(x->subplan_, context),
                                                  x->order_by_);
        }
        else if(auto x = std::dynamic_pointer_cast<AggPlan>(plan)) {
            return std::make_unique<AggExecutor>(convert_plan_executor(x->plan_,context), x->agg_cols_, x->group_cols_, x->having_conds_,sm_manager_,context);
        }
        return nullptr;
    }
};