/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "transaction/watermark.h"

auto Watermark::AddTxn(timestamp_t begin_ts) -> void {
    std::lock_guard<std::mutex> lock(latch_);
    // 添加事务的开始时间戳到跟踪映射中
    current_reads_[begin_ts]++;
    if (current_reads_.empty()) {
        watermark_ = commit_ts_;
    } else {
        watermark_ = std::min(watermark_, current_reads_.begin()->first);
    }
}

auto Watermark::RemoveTxn(timestamp_t begin_ts) -> void {
    std::lock_guard<std::mutex> lock(latch_);

    auto iter = current_reads_.find(begin_ts);
    if (iter != current_reads_.end()) {
        iter->second--;
        if (iter->second == 0) {
            current_reads_.erase(iter);
        }
    }

    // 更新水位线
    if (current_reads_.empty()) {
        watermark_ = commit_ts_;
    } else {
        watermark_ = current_reads_.begin()->first;
    }
}

void Watermark::UpdateCommitTs(timestamp_t commit_ts) {
    std::lock_guard<std::mutex> lock(latch_);

    commit_ts_ = commit_ts;
    // 如果没有活跃的事务，水位线更新为最新的提交时间戳
    if (current_reads_.empty()) {
        watermark_ = commit_ts_;
    }
}

timestamp_t Watermark::GetWatermark() {
    return watermark_;
}