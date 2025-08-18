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
 * @file rm_scan.h
 * @brief 记录扫描器头文件
 * @description: 定义了记录扫描器类，用于遍历表中的记录
 */

#pragma once

#include "rm_defs.h"

class RmFileHandle;

/**
 * @class RmScan
 * @brief 记录扫描器
 * @description: 用于遍历表中的记录，继承自RecScan
 */
class RmScan : public RecScan {
    const RmFileHandle *file_handle_;  ///< 文件句柄指针
    Rid rid_;                          ///< 当前记录标识符
public:
    /**
     * @brief 构造函数
     * @param file_handle 文件句柄指针
     */
    RmScan(const RmFileHandle *file_handle);

    /**
     * @brief 移动到下一条记录
     */
    void next() override;

    /**
     * @brief 判断是否到达扫描结束
     * @return 是否结束
     */
    bool is_end() const override;

    /**
     * @brief 获取当前记录标识符
     * @return 记录标识符
     */
    Rid rid() const override;
};
