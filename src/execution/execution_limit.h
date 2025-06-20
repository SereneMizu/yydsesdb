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
        std::cout << "[DEBUG_LIMIT_EXEC] beginTuple called. Limit: " << limit_count_ << std::endl;
        prev_->beginTuple();
        current_emitted_count_ = 0; // 重置计数
    }

    void nextTuple() override {
        // LimitExecutor 每次 Next() 都会发出一条，所以 Next() 之后递增计数
        // 这里不需要调用 prev_->nextTuple()，因为 prev_->Next() 已经完成了
        // 确保 Next() 正确地调用 prev_->Next()
    }

    std::unique_ptr<RmRecord> Next() override {
        std::cout << "[DEBUG_LIMIT_EXEC] Next called. Emitted: " << current_emitted_count_ << "/" << limit_count_ << std::endl;
        if (is_end()) {
            std::cout << "[DEBUG_LIMIT_EXEC] is_end() is true, returning nullptr." << std::endl;
            return nullptr;
        }

        // 从上游获取下一条记录
        std::unique_ptr<RmRecord> record = prev_->Next();
        if (record != nullptr) {
            current_emitted_count_++; // 计数已发出的记录
            // 如果需要严格的 LIMIT behavior，Prev 可能需要 internalNext.
            // 否则，每次 Next() 完，外部会紧接着调用 nextTuple()，在那里操作 prev_ 的下一条。
            std::cout << "[DEBUG_LIMIT_EXEC] Emitted record, new count: " << current_emitted_count_ << std::endl;
        }
        else {
            std::cout << "[DEBUG_LIMIT_EXEC] prev_->Next() returned nullptr." << std::endl;
        }
        return record;
    }

    // `cols()` 直接返回上游的列元数据
    const std::vector<ColMeta>& cols() const override {
        return prev_->cols();
    }

    bool is_end() const override {
        // 如果上游已经结束，或者我们已经发出了限制数量的记录，就结束
        // 注意：这里需要确保 prev_ 总是向前推进的。
        // 一个常见模式是：在 Next() 内部调用 prev_->Next()
        // 然后 LimitExecutor 的 nextTuple() 实际上是空操作。
        bool result = prev_->is_end() || (limit_count_ != -1 && current_emitted_count_ >= limit_count_);
        std::cout << "[DEBUG_LIMIT_EXEC] is_end() check: prev_end=" << prev_->is_end() 
                  << ", emitted=" << current_emitted_count_ 
                  << ", limit=" << limit_count_ << " -> Result: " << result << std::endl;
        return prev_->is_end() || (limit_count_ != -1 && current_emitted_count_ >= limit_count_);
    }
    
    // rid() 通常直接返回上游的 rid
    Rid& rid() override {
        return prev_->rid();
    }
};