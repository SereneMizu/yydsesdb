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

#include <cerrno>
#include <cstring>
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
#include "execution/executor_semi_join.h"
#include "execution/executor_seq_scan.h"
#include "execution/executor_update.h"
#include "execution/executor_index_nestedloop_join.h"
#include "optimizer/plan.h"

typedef enum portalTag {
    PORTAL_Invalid_Query = 0,
    PORTAL_ONE_SELECT,
    PORTAL_DML_WITHOUT_SELECT,
    PORTAL_MULTI_QUERY,
    PORTAL_CMD_UTILITY
} portalTag;

struct PortalStmt {
    portalTag tag;

    std::vector<TabCol> sel_cols;
    std::unique_ptr<AbstractExecutor> root;
    std::shared_ptr<Plan> plan;

    PortalStmt(portalTag tag_, std::vector<TabCol> sel_cols_, std::unique_ptr<AbstractExecutor> root_, std::shared_ptr<Plan> plan_)
        : tag(tag_), sel_cols(std::move(sel_cols_)), root(std::move(root_)), plan(std::move(plan_)) {
    }
};

class Portal {
   private:
    SmManager *sm_manager_;

   public:
    Portal(SmManager *sm_manager)
        : sm_manager_(sm_manager) {
    }
    ~Portal() {
    }
    // 将查询执行计划转换成对应的算子树
    std::shared_ptr<PortalStmt> start(std::shared_ptr<Plan> plan, Context *context) {
        // 这里可以将select进行拆分，例如：一个select，带有return的select等
        if (auto x = std::dynamic_pointer_cast<OtherPlan>(plan)) {
            return std::make_shared<PortalStmt>(PORTAL_CMD_UTILITY, std::vector<TabCol>(), std::unique_ptr<AbstractExecutor>(), plan);
        } else if (auto x = std::dynamic_pointer_cast<SetKnobPlan>(plan)) {
            return std::make_shared<PortalStmt>(PORTAL_CMD_UTILITY, std::vector<TabCol>(), std::unique_ptr<AbstractExecutor>(), plan);
        } else if (auto x = std::dynamic_pointer_cast<DDLPlan>(plan)) {
            return std::make_shared<PortalStmt>(PORTAL_MULTI_QUERY, std::vector<TabCol>(), std::unique_ptr<AbstractExecutor>(), plan);
        } else if (auto x = std::dynamic_pointer_cast<DMLPlan>(plan)) {
            switch (x->tag) {
                case T_select: {
                    std::unique_ptr<AbstractExecutor> root = convert_plan_executor(x->subplan_, context);
                    std::vector<TabCol> final_sel_cols;
                    if (x->subplan_) {
                        std::shared_ptr<Plan> current_plan = x->subplan_;
                        while (current_plan && current_plan->tag != PlanTag::T_Projection) {
                            current_plan = current_plan->get_subplan();
                        }
                        if (current_plan && current_plan->tag == PlanTag::T_Projection) {
                            final_sel_cols = std::dynamic_pointer_cast<ProjectionPlan>(current_plan)->sel_cols_;
                        }
                    }
                    return std::make_shared<PortalStmt>(PORTAL_ONE_SELECT, std::move(final_sel_cols), std::move(root), plan);
                }

                case T_Update: {
                    std::unique_ptr<AbstractExecutor> scan = convert_plan_executor(x->subplan_, context);
                    std::vector<Rid> rids;
                    for (scan->beginTuple(); !scan->is_end(); scan->nextTuple()) {
                        rids.push_back(scan->rid());
                    }
                    // std::unique_ptr<AbstractExecutor> root = std::make_unique<UpdateExecutor>(sm_manager_,
                    //                                                                           x->tab_name_, x->set_clauses_, x->conds_, rids, context);
                    std::unique_ptr<AbstractExecutor> root = std::make_unique<UpdateExecutor>(sm_manager_, 
                                                                                              x->tab_name_, x->ast_set_clauses_,x->conds_, rids, context);
                    return std::make_shared<PortalStmt>(PORTAL_DML_WITHOUT_SELECT, std::vector<TabCol>(), std::move(root), plan);
                }
                case T_Delete: {
                    std::unique_ptr<AbstractExecutor> scan = convert_plan_executor(x->subplan_, context);
                    std::vector<Rid> rids;
                    for (scan->beginTuple(); !scan->is_end(); scan->nextTuple()) {
                        rids.push_back(scan->rid());
                    }

                    std::unique_ptr<AbstractExecutor> root =
                        std::make_unique<DeleteExecutor>(sm_manager_, x->tab_name_, x->conds_, rids, context);

                    return std::make_shared<PortalStmt>(PORTAL_DML_WITHOUT_SELECT, std::vector<TabCol>(), std::move(root), plan);
                }

                case T_Insert: {
                    std::unique_ptr<AbstractExecutor> root =
                        std::make_unique<InsertExecutor>(sm_manager_, x->tab_name_, x->values_, context);
                    return std::make_shared<PortalStmt>(PORTAL_DML_WITHOUT_SELECT, std::vector<TabCol>(), std::move(root), plan);
                }

                default:
                    throw InternalError("Unexpected field type");
                    break;
            }
        } else {
            throw InternalError("Unexpected field type");
        }
        return nullptr;
    }

    // 遍历算子树并执行算子生成执行结果
    void run(std::shared_ptr<PortalStmt> portal, QlManager *ql, txn_id_t *txn_id, Context *context) {
        switch (portal->tag) {
            case PORTAL_ONE_SELECT: {
                ql->select_from(std::move(portal->root), std::move(portal->sel_cols), context);
                break;
            }

            case PORTAL_DML_WITHOUT_SELECT: {
                ql->run_dml(std::move(portal->root));
                break;
            }
            case PORTAL_MULTI_QUERY: {
                ql->run_mutli_query(portal->plan, context);
                break;
            }
            case PORTAL_CMD_UTILITY: {
                ql->run_cmd_utility(portal->plan, txn_id, context);
                break;
            }
            default: {
                throw InternalError("Unexpected field type");
            }
        }
    }

    // 清空资源
    void drop() {
    }

    std::unique_ptr<AbstractExecutor> convert_plan_executor(std::shared_ptr<Plan> plan, Context *context) {
        if (plan == nullptr) {
            return nullptr;
        }
        if (auto x = std::dynamic_pointer_cast<ProjectionPlan>(plan)) 
        {

            return std::make_unique<ProjectionExecutor>(convert_plan_executor(x->subplan_, context),
                                                        x->sel_cols_, x->is_agg_);
        }
        else if (auto x = std::dynamic_pointer_cast<ScanPlan>(plan)) 
        {

            if (x->tag == T_SeqScan) 
            {

                return std::make_unique<SeqScanExecutor>(sm_manager_, x->tab_name_, x->conds_, context);
            } 
            else {

                return std::make_unique<IndexScanExecutor>(sm_manager_, x->tab_name_, x->conds_, x->index_col_names_, context);
            }
        } else if (auto x = std::dynamic_pointer_cast<JoinPlan>(plan)) 
        {
            // 检查Join类型
            switch (x->tag) {
                case T_NestLoop: {
                    auto left = convert_plan_executor(x->left_, context);
                    auto right = convert_plan_executor(x->right_, context);
                    return std::make_unique<NestedLoopJoinExecutor>(std::move(left), std::move(right), std::move(x->conds_));
                }
                case T_IndexNestLoop: {
                    auto left = convert_plan_executor(x->left_, context);
                    // 右边不是一个执行器，而是一个ScanPlan，我们从中提取表名
                    auto right_scan_plan = std::dynamic_pointer_cast<ScanPlan>(x->right_);
                    if (!right_scan_plan) {
                        throw InternalError("Right child of INLJ must be a ScanPlan");
                    }
                    return std::make_unique<IndexNestedLoopJoinExecutor>(std::move(left), right_scan_plan->tab_name_, std::move(x->conds_), sm_manager_, context);
                }
                case T_SemiJoin: {
                    auto left = convert_plan_executor(x->left_, context);
                    auto right = convert_plan_executor(x->right_, context);
                    return std::make_unique<SemiJoinExecutor>(std::move(left), std::move(right), std::move(x->conds_));
                }
                default:
                    throw InternalError("Unsupported join plan tag");
            }
        } 
        else if (auto x = std::dynamic_pointer_cast<SortPlan>(plan)) 
        {    

            return std::make_unique<SortExecutor>(convert_plan_executor(x->subplan_, context),
                                                  x->order_by_);
        }
        else if(auto x = std::dynamic_pointer_cast<AggPlan>(plan)) {

            return std::make_unique<AggExecutor>(convert_plan_executor(x->subplan_,context), x->agg_cols_, x->group_cols_, x->having_conds_,sm_manager_,context);
        }
        else if (auto x = std::dynamic_pointer_cast<LimitPlan>(plan)) { 
            std::unique_ptr<AbstractExecutor> prev_executor = convert_plan_executor(x->subplan_,context);
            // std::cout << "[DEBUG_PORTAL] Converting LimitPlan. Limit Count: " << x->limit_count_ << std::endl;
            return std::make_unique<LimitExecutor>(std::move(prev_executor), x->limit_count_);
        }
        else {
            return nullptr;
        }
    }
};