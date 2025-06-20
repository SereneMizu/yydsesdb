#pragma once
#include "executor_abstract.h" // 确保包含基类

class LimitExecutor : public AbstractExecutor {
private:
    std::unique_ptr<AbstractExecutor> prev_; // 上游执行器
    int limit_count_;                        // 限制的行数
    int current_emitted_count_;              // 当前已发出的行数

public:
    LimitExecutor(std::unique_ptr<AbstractExecutor> prev, int limit_count)
        : prev_(std::move(prev)), limit_count_(limit_count), current_emitted_count_(0) {}

    void beginTuple() override {
        // std::cout << "[DEBUG_LIMIT_EXEC] beginTuple called. Limit: " << limit_count_ << std::endl;
        prev_->beginTuple();
        current_emitted_count_ = 0; // 重置计数
    }

    void nextTuple() override {}

    std::unique_ptr<RmRecord> Next() override {
        std::cout << "[DEBUG_LIMIT_EXEC] Next called. Emitted: " << current_emitted_count_ << "/" << limit_count_ << std::endl;
        if (is_end()) {
            std::cout << "[DEBUG_LIMIT_EXEC] is_end() is true, returning nullptr." << std::endl;
            return nullptr;
        }

        std::unique_ptr<RmRecord> record = prev_->Next();
        if (record != nullptr) {
            current_emitted_count_++;
            // std::cout << "[DEBUG_LIMIT_EXEC] Emitted record, new count: " << current_emitted_count_ << std::endl;
        }
        else {
            // std::cout << "[DEBUG_LIMIT_EXEC] prev_->Next() returned nullptr." << std::endl;
        }
        return record;
    }

    const std::vector<ColMeta>& cols() const override {
        return prev_->cols();
    }

    bool is_end() const override {
        bool result = prev_->is_end() || (limit_count_ != -1 && current_emitted_count_ >= limit_count_);
        // std::cout << "[DEBUG_LIMIT_EXEC] is_end() check: prev_end=" << prev_->is_end() 
        //           << ", emitted=" << current_emitted_count_ 
        //           << ", limit=" << limit_count_ << " -> Result: " << result << std::endl;
        return prev_->is_end() || (limit_count_ != -1 && current_emitted_count_ >= limit_count_);
    }
    Rid& rid() override {
        return prev_->rid();
    }
};