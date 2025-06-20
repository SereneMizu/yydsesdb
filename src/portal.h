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
#include "execution/execution_limit.h"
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
                // std::cout << "开始 T_select" << std::endl;
                // std::cout << "开始 dynamic_pointer_cast" << std::endl;
                // std::shared_ptr<ProjectionPlan> p = std::dynamic_pointer_cast<ProjectionPlan>(x->subplan_);
                // std::cout << "开始 convert_plan_executor" << std::endl;
                // std::unique_ptr<AbstractExecutor> root = convert_plan_executor(p, context);
                // std::cout << "开始 make_shared" << std::endl;
                // return std::make_shared<PortalStmt>(PORTAL_ONE_SELECT, std::move(p->sel_cols_), std::move(root), plan);
                std::cout << "开始 DMLPlan (T_select) 处理" << std::endl;
                // 核心修正：直接将 DMLPlan 内部的 plan_ 成员（SELECT 查询的实际根节点）
                // 传递给 convert_plan_executor
                std::unique_ptr<AbstractExecutor> root_executor = convert_plan_executor(x->subplan_, context); // <-- **关键修改！**

                // 获取 SELECT 列表的列信息，这通常在 ProjectionPlan 中
                // 你需要一种方法从 `root_executor` 或原始 `x->plan_` (现在是 Limit/Sort/Agg/Projection) 提取 `sel_cols`。
                // 最好的方式是 `Query` 对象在分析阶段就存储了最终的 `sel_cols`。
                // 或者，如果 `root_executor` 是 ProjectionExecutor，你可以通过它访问 cols()。
                // 这里为了保持与原始 `p->sel_cols_` 的行为一致，我们假设 `x->plan_` (在 Planner 中)
                // 最终会是一个 ProjectionPlan 的 subplan。
                // 考虑到这是最复杂的情况，直接从 `Query` 对象获取 `sel_cols` 可能更简单、更健壮。
                // 假设 `Query` 对象的 `cols` 成员在 Analyze 阶段就包含了最终的投影列。
                // 否则，你需要在 `Planner` 确保 `x->plan_` 的根是 `ProjectionPlan`。
                
                // 为了安全，我们从原始的 Plan 中找到 ProjectionPlan 并获取 sel_cols
                std::vector<TabCol> final_sel_cols;
                if (x->subplan_) { // x->plan_ 可能是 LimitPlan, SortPlan, AggPlan, ProjectionPlan
                    // 遍历 Plan 树，找到 ProjectionPlan
                    std::shared_ptr<Plan> current_plan = x->subplan_;
                    while (current_plan && current_plan->tag != PlanTag::T_Projection) {
                        current_plan = current_plan->get_subplan(); // 沿着子计划链向下
                    }
                    if (current_plan && current_plan->tag == PlanTag::T_Projection) {
                        final_sel_cols = std::dynamic_pointer_cast<ProjectionPlan>(current_plan)->sel_cols_;
                    }
                }

                return std::make_shared<PortalStmt>(PORTAL_ONE_SELECT, std::move(final_sel_cols), std::move(root_executor), plan);
            }

            case T_Update:
            {
                // std::unique_ptr<AbstractExecutor> scan = convert_plan_executor(x->subplan_, context);
                // std::vector<Rid> rids;
                // for (scan->beginTuple(); !scan->is_end(); scan->nextTuple())
                // {
                //     rids.push_back(scan->rid());
                // }
                // std::unique_ptr<AbstractExecutor> root = std::make_unique<UpdateExecutor>(sm_manager_,
                //                                                                           x->tab_name_, x->set_clauses_, x->conds_, rids, context);
                // return std::make_shared<PortalStmt>(PORTAL_DML_WITHOUT_SELECT, std::vector<TabCol>(), std::move(root), plan);
                std::cout << "开始 DMLPlan (T_Update) 处理" << std::endl;
                // x->plan_ 是 DMLPlan 内部的上游扫描/过滤计划
                std::unique_ptr<AbstractExecutor> scan_executor = convert_plan_executor(x->subplan_, context); 
                // 在这里，你仍然需要 rids 列表，因为 UpdateExecutor 构造函数期望它
                // 但是，我们的 UpdateExecutor 已经修改为 **接收 prev_executor**，而不是 rids 列表。
                // 所以，这里不需要手动收集 rids。

                // 修正：UpdateExecutor 构造函数不再需要 rids
                std::unique_ptr<AbstractExecutor> root_executor = std::make_unique<UpdateExecutor>(
                    std::move(scan_executor), sm_manager_, x->tab_name_, x->set_clauses_, x->conds_, context
                );
                return std::make_shared<PortalStmt>(PORTAL_DML_WITHOUT_SELECT, std::vector<TabCol>(), std::move(root_executor), plan);
            }
            case T_Delete:
            {
                // std::unique_ptr<AbstractExecutor> scan = convert_plan_executor(x->subplan_, context);
                // std::vector<Rid> rids;
                // for (scan->beginTuple(); !scan->is_end(); scan->nextTuple())
                // {
                //     rids.push_back(scan->rid());
                // }

                // std::unique_ptr<AbstractExecutor> root =
                //     std::make_unique<DeleteExecutor>(sm_manager_, x->tab_name_, x->conds_, rids, context);

                // return std::make_shared<PortalStmt>(PORTAL_DML_WITHOUT_SELECT, std::vector<TabCol>(), std::move(root), plan);
                std::cout << "开始 DMLPlan (T_Delete) 处理" << std::endl;
                // 类似 UpdateExecutor，DeleteExecutor 现在接收 prev_executor
                std::unique_ptr<AbstractExecutor> scan_executor = convert_plan_executor(x->subplan_, context);
                std::unique_ptr<AbstractExecutor> root_executor = std::make_unique<DeleteExecutor>(
                    std::move(scan_executor), sm_manager_, x->tab_name_, x->conds_, context
                );
                return std::make_shared<PortalStmt>(PORTAL_DML_WITHOUT_SELECT, std::vector<TabCol>(), std::move(root_executor), plan);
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
                throw InternalError("Unexpected DMLPlan Tag in Portal::start");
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
        if (plan == nullptr) {
            return nullptr;
        }
        //  // --- 核心修改：处理 DMLPlan (特别是 T_select 类型) ---
        // if (auto x = std::dynamic_pointer_cast<DMLPlan>(plan)) {
        //     if (x->tag == PlanTag::T_select) { // 这是 SELECT 语句顶层的 DMLPlan
        //         std::cout << "开始 DMLPlan (T_select)" << std::endl;
        //         // 递归地转换 DMLPlan 内部的 projection 子计划
        //         // 这是整个 SELECT 查询的根执行器
        //         return convert_plan_executor(x->subplan_, context); // <-- x->plan_ 是 DMLPlan 包装的子计划
        //     }
        //     else if (x->tag == PlanTag::T_Delete || x->tag == PlanTag::T_Insert || x->tag == PlanTag::T_Update) {
        //         // 对于其他 DML (INSERT, DELETE, UPDATE)，它们可能也有 prev_executor
        //         // 这部分的构造函数需要根据你的 DMLExecutor 类型来调整
        //         // 假设 DELETE/UPDATE/INSERT Executor 的构造函数接收的参数类似
        //         std::unique_ptr<AbstractExecutor> prev_executor = nullptr;
        //         if (x->subplan_) { // DMLPlan 的 plan_ 成员对于 DELETE/UPDATE 是其扫描执行器
        //             prev_executor = convert_plan_executor(x->subplan_, context);
        //         }
        //         if (x->tag == PlanTag::T_Delete) {
        //             return std::make_unique<DeleteExecutor>(std::move(prev_executor), sm_manager_, x->tab_name_, x->conds_, context);
        //         } else if (x->tag == PlanTag::T_Insert) {
        //             return std::make_unique<InsertExecutor>(sm_manager_, x->tab_name_, x->values_, context);
        //         } else if (x->tag == PlanTag::T_Update) {
        //             return std::make_unique<UpdateExecutor>(std::move(prev_executor), sm_manager_, x->tab_name_, x->conds_, x->set_clauses_, context);
        //         }
        //     }
        // }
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
            std::cout << "开始 AggPlan" << std::endl;
            return std::make_unique<AggExecutor>(convert_plan_executor(x->subplan_,context), x->agg_cols_, x->group_cols_, x->having_conds_,sm_manager_,context);
        }
        else if (auto x = std::dynamic_pointer_cast<LimitPlan>(plan)) { 
            std::cout << "开始 LimitPlan" << std::endl;
            std::unique_ptr<AbstractExecutor> prev_executor = convert_plan_executor(x->subplan_,context);
            // 新增调试输出
            std::cout << "[DEBUG_PORTAL] Converting LimitPlan. Limit Count: " << x->limit_count_ << std::endl;
            return std::make_unique<LimitExecutor>(std::move(prev_executor), x->limit_count_);
        }
        else { // 如果所有已知的 Plan 类型都没匹配上
            std::cerr << "Error: Unknown Plan type encountered in Portal::convert_plan_executor!" << std::endl;
            return nullptr;
        }
        // return nullptr;
    }
};