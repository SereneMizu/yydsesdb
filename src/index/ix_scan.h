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
 * @file ix_scan.h
 * @brief 索引扫描器头文件
 * @description: 定义了IxScan类，用于遍历B+树索引的叶子节点
 */

#pragma once

#include "ix_defs.h"
#include "ix_index_handle.h"

/**
 * @class IxScan
 * @brief 索引扫描器
 * @description: 用于直接遍历叶子结点，而不用findleafpage来得到叶子结点
 * @note TODO：对page遍历时，要加上读锁
 */
class IxScan : public RecScan {
    const IxIndexHandle *ih_;  ///< 索引句柄
    Iid iid_;                  ///< 当前位置（用于遍历的指针）
    Iid end_;                  ///< 结束位置
    BufferPoolManager *bpm_;   ///< 缓冲池管理器

   public:
    /**
     * @brief 构造函数
     * @param ih 索引句柄
     * @param lower 起始位置
     * @param upper 结束位置
     * @param bpm 缓冲池管理器
     */
    IxScan(const IxIndexHandle *ih, const Iid &lower, const Iid &upper, BufferPoolManager *bpm)
        : ih_(ih), iid_(lower), end_(upper), bpm_(bpm) {}

    /**
     * @brief 移动到下一个位置
     */
    void next() override;

    /**
     * @brief 检查是否到达结尾
     * @return 是否到达结尾
     */
    bool is_end() const override { return iid_ == end_; }

    /**
     * @brief 获取当前记录ID
     * @return 当前记录ID
     */
    Rid rid() const override;

    /**
     * @brief 获取当前索引ID
     * @return 当前索引ID
     */
    const Iid &iid() const { return iid_; }
};