#pragma once

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "optimizer/planner.h"
#include "optimizer/plan.h"

class ExplainPlanNode;

bool CompareExplainPlanNodes(const std::unique_ptr<ExplainPlanNode>& a, const std::unique_ptr<ExplainPlanNode>& b);

class ExplainPlanNode {
public:
    enum class Type { Filter, Join, Project, Scan };
    Type type;
    std::vector<std::unique_ptr<ExplainPlanNode>> children;

    ExplainPlanNode(Type t) : type(t) {}
    virtual ~ExplainPlanNode() = default;
    virtual std::string ToString() const = 0;
    virtual std::string GetSortKey() const = 0;
};

class ExplainScanNode : public ExplainPlanNode {
public:
    std::string table_name;
    explicit ExplainScanNode(const std::string& name) : ExplainPlanNode(Type::Scan), table_name(name) {}
    std::string ToString() const override { return "Scan(table=" + table_name + ")"; }
    std::string GetSortKey() const override { return table_name; }
};

class ExplainFilterNode : public ExplainPlanNode {
public:
    std::vector<std::string> conditions;
    explicit ExplainFilterNode(const std::vector<std::string>& conds) : ExplainPlanNode(Type::Filter), conditions(conds) {
        std::sort(conditions.begin(), conditions.end());
    }
    std::string ToString() const override {
        std::string out = "Filter(condition=[";
        for (size_t i = 0; i < conditions.size(); ++i) { out += conditions[i] + (i == conditions.size() - 1 ? "" : ","); }
        out += "])";
        return out;
    }

    std::string GetSortKey() const override { 
        if (conditions.empty()) {
            return children.empty() ? "" : children[0]->GetSortKey();
        }
        return conditions[0];
    }
};

class ExplainProjectNode : public ExplainPlanNode {
public:
    std::vector<std::string> columns;
    explicit ExplainProjectNode(const std::vector<std::string>& cols) : ExplainPlanNode(Type::Project), columns(cols) {
        if (!(columns.size() == 1 && columns[0] == "*")) { std::sort(columns.begin(), columns.end()); }
    }
    std::string ToString() const override {
        std::string out = "Project(columns=[";
        for (size_t i = 0; i < columns.size(); ++i) { out += columns[i] + (i == columns.size() - 1 ? "" : ","); }
        out += "])";
        return out;
    }

    std::string GetSortKey() const override { 
        if (columns.empty() || (columns.size() == 1 && columns[0] == "*")) {
           
            return children.empty() ? "" : children[0]->GetSortKey();
        }
        return columns[0];
    }
};

class ExplainJoinNode : public ExplainPlanNode {
public:
    // 调试: 用于存储连接算法的字符串，如 "Hash" 或 "NestedLoop"
    // std::string join_type_str;
    std::vector<std::string> table_names;
    std::vector<std::string> conditions;

    // 调试: 构造函数增加 join_type_str 参数
    // ExplainJoinNode(const std::string& type, const std::vector<std::string>& tables, const std::vector<std::string>& conds)
    //     : ExplainPlanNode(Type::Join), join_type_str(type), table_names(tables), conditions(conds) {
    //     std::sort(table_names.begin(), table_names.end());
    //     std::sort(conditions.begin(), conditions.end());
    // }

    ExplainJoinNode(const std::vector<std::string>& tables, const std::vector<std::string>& conds)
        : ExplainPlanNode(Type::Join), table_names(tables), conditions(conds) {
        std::sort(table_names.begin(), table_names.end());
        std::sort(conditions.begin(), conditions.end());
    }
    
    std::string ToString() const override {
        // 调试: 在输出中加入连接算法类型
        // std::string out = join_type_str + "Join(tables=[";

        std::string out = "Join(tables=[";
        for (size_t i = 0; i < table_names.size(); ++i) { out += table_names[i] + (i == table_names.size() - 1 ? "" : ","); }
        out += "],condition=[";
        for (size_t i = 0; i < conditions.size(); ++i) { out += conditions[i] + (i == conditions.size() - 1 ? "" : ","); }
        out += "])";
        return out;
    }
    std::string GetSortKey() const override {
        std::string key;
        for(const auto& t : table_names) key += t;
        return key;
    }
};


inline bool CompareExplainPlanNodes(const ExplainPlanNode* a, const ExplainPlanNode* b) {
    if (!a || !b) return a < b;
    if (a->type != b->type) { return a->type < b->type; }
    return a->GetSortKey() < b->GetSortKey();
}