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

#include <memory>
#include <string>
#include <vector>

enum JoinType {
    INNER_JOIN,
    LEFT_JOIN,
    RIGHT_JOIN,
    FULL_JOIN,
    SEMI_JOIN
};
namespace ast {

struct SelectStmt;

enum class AggType {
    SUM,
    COUNT,
    COUNT_ALL,
    AVG,
    MIN,
    MAX,
    NONE
};

enum SvType {
    SV_TYPE_INT,
    SV_TYPE_FLOAT,
    SV_TYPE_STRING,
    SV_TYPE_BOOL,
    SV_TYPE_DATETIME
};

enum SvCompOp {
    SV_OP_EQ,
    SV_OP_NE,
    SV_OP_LT,
    SV_OP_GT,
    SV_OP_LE,
    SV_OP_GE
};

enum OrderByDir {
    OrderBy_DEFAULT,
    OrderBy_ASC,
    OrderBy_DESC
};

enum SetKnobType {
    EnableNestLoop,
    EnableSortMerge
};

enum ArithOp {
    OP_PLUS,
    OP_MINUS,
    OP_MULTIPLY,
    OP_DIVIDE
};

// Base class for tree nodes
struct TreeNode {
    virtual ~TreeNode() = default;  // enable polymorphism
};

struct Help : public TreeNode {
};

struct ShowTables : public TreeNode {
};

struct TxnBegin : public TreeNode {
};

struct TxnCommit : public TreeNode {
};

struct TxnAbort : public TreeNode {
};

struct TxnRollback : public TreeNode {
};
struct Output : public TreeNode {
    Output(std::string type) {
        if ("off" == type) {
            type_ = false;
        } else if ("on" == type) {
            type_ = true;
        }
    }

    bool type_;
};

class Load : public TreeNode {
   public:
    Load(const std::string &file, const std::string &table)
        : file_(file), table_(table) {
    }

    std::string file() const {
        return file_;
    }
    std::string table() const {
        return table_;
    }

   private:
    std::string file_;
    std::string table_;
};

struct TypeLen : public TreeNode {
    SvType type;
    int len;

    TypeLen(SvType type_, int len_)
        : type(type_), len(len_) {
    }
};

struct Field : public TreeNode {
};

struct ColDef : public Field {
    std::string col_name;
    std::shared_ptr<TypeLen> type_len;

    ColDef(std::string col_name_, std::shared_ptr<TypeLen> type_len_)
        : col_name(std::move(col_name_)), type_len(std::move(type_len_)) {
    }
};

struct CreateTable : public TreeNode {
    std::string tab_name;
    std::vector<std::shared_ptr<Field>> fields;

    CreateTable(std::string tab_name_, std::vector<std::shared_ptr<Field>> fields_)
        : tab_name(std::move(tab_name_)), fields(std::move(fields_)) {
    }
};

struct DropTable : public TreeNode {
    std::string tab_name;

    DropTable(std::string tab_name_)
        : tab_name(std::move(tab_name_)) {
    }
};

struct DescTable : public TreeNode {
    std::string tab_name;

    DescTable(std::string tab_name_)
        : tab_name(std::move(tab_name_)) {
    }
};

struct CreateIndex : public TreeNode {
    std::string tab_name;
    std::vector<std::string> col_names;

    CreateIndex(std::string tab_name_, std::vector<std::string> col_names_)
        : tab_name(std::move(tab_name_)), col_names(std::move(col_names_)) {
    }
};
struct ShowIndex : public TreeNode {
    std::string tab_name;
    ShowIndex(std::string tab_name_) : tab_name(std::move(tab_name_)) {
    }
};
struct DropIndex : public TreeNode {
    std::string tab_name;
    std::vector<std::string> col_names;

    DropIndex(std::string tab_name_, std::vector<std::string> col_names_)
        : tab_name(std::move(tab_name_)), col_names(std::move(col_names_)) {
    }
};

struct Expr : public TreeNode {
    bool is_agg = false;
};

struct ArithExpr : public Expr {
    std::shared_ptr<Expr> left;   // 左操作数 (可以是列名 Col 或其他表达式)
    std::shared_ptr<Expr> right;  // 右操作数 (可以是常量 Value 或其他表达式)
    ArithOp op;                   // 运算符

    ArithExpr(std::shared_ptr<Expr> left_, std::shared_ptr<Expr> right_, ArithOp op_)
        : left(std::move(left_)), right(std::move(right_)), op(op_) {}
};

struct Value : public Expr {
};

struct IntLit : public Value {
    int val;

    IntLit(int val_)
        : val(val_) {
    }
};

struct FloatLit : public Value {
    float val;

    FloatLit(float val_)
        : val(val_) {
    }
};

struct StringLit : public Value {
    std::string val;

    StringLit(std::string val_)
        : val(std::move(val_)) {
    }
};

struct BoolLit : public Value {
    bool val;

    BoolLit(bool val_)
        : val(val_) {
    }
};

struct Col : public Expr {
    std::string tab_name;
    std::string col_name;
    // 聚合
    AggType agg_type;
    // 别名
    std::string alias;

    Col(std::string tab_name_, std::string col_name_)
        : tab_name(std::move(tab_name_)), col_name(std::move(col_name_)), agg_type(AggType::NONE) {
        is_agg = false;
    }
};

// struct SetClause : public TreeNode {
//     std::string col_name;
//     std::shared_ptr<Value> val;

//     SetClause(std::string col_name_, std::shared_ptr<Value> val_)
//         : col_name(std::move(col_name_)), val(std::move(val_)) {
//     }
// };
struct SetClause : public TreeNode {
    std::string col_name;
    std::shared_ptr<Value> val;
    bool isColomn;

    SetClause(std::string col_name_, std::shared_ptr<Value> val_,bool it)
        : col_name(std::move(col_name_)), val(std::move(val_)) {
        isColomn = std::move(it);
    }
};


struct BinaryExpr : public TreeNode {
    std::shared_ptr<Col> lhs;
    SvCompOp op;
    std::shared_ptr<Expr> rhs;
    std::shared_ptr<SelectStmt> query;
    bool is_in = false;
    std::vector<std::shared_ptr<Value>> r_list;

    BinaryExpr(std::shared_ptr<Col> lhs_, SvCompOp op_, std::shared_ptr<Expr> rhs_)
        : lhs(std::move(lhs_)), op(op_), rhs(std::move(rhs_)) {
        query = nullptr;
    }
    BinaryExpr(std::shared_ptr<Col> lhs_, SvCompOp op_, std::shared_ptr<SelectStmt> subquery_) : lhs(std::move(lhs_)), op(op_), query(std::move(subquery_)) {
        rhs = nullptr;
    }
    BinaryExpr(std::shared_ptr<Col> lhs_, std::shared_ptr<SelectStmt> subquery_) : lhs(std::move(lhs_)), query(std::move(subquery_)) {
        is_in = true;
    }
    BinaryExpr(std::shared_ptr<Col> lhs_, std::vector<std::shared_ptr<Value>> rlist_) : lhs(std::move(lhs_)), r_list(std::move(rlist_)) {
        query = nullptr;
        is_in = true;
        op = SV_OP_EQ;
    }
};

struct OrderByItem : public TreeNode {
    std::shared_ptr<Col> col;
    OrderByDir direction;

    OrderByItem(
        std::shared_ptr<Col> cols_,
        OrderByDir direction_) : col(std::move(cols_)), direction(std::move(direction_)) {
    }
};

struct OrderBy : public TreeNode {
    std::shared_ptr<Col> cols;
    OrderByDir orderby_dir;
    std::vector<std::shared_ptr<OrderByItem>> items;
    OrderBy(std::vector<std::shared_ptr<OrderByItem>> items_) : items(std::move(items_)) {
    }

    OrderBy() = default;

    OrderBy(std::shared_ptr<Col> cols_, OrderByDir orderby_dir_)
        : cols(std::move(cols_)), orderby_dir(std::move(orderby_dir_)) {
    }
};

struct LimitClause : public TreeNode {
    int limit_count;

    LimitClause(int count) : limit_count(count) {
    }
};

struct GroupBy : public TreeNode {
    std::vector<std::shared_ptr<Col>> cols;
    std::vector<std::shared_ptr<BinaryExpr>> conds;

    GroupBy(std::vector<std::shared_ptr<Col>> cols_) : cols(std::move(cols_)) {
    }

    GroupBy(std::vector<std::shared_ptr<Col>> cols_, std::vector<std::shared_ptr<BinaryExpr>> conds_) : cols(std::move(cols_)), conds(std::move(conds_)) {
    }
};

struct InsertStmt : public TreeNode {
    std::string tab_name;
    std::vector<std::shared_ptr<Value>> vals;

    InsertStmt(std::string tab_name_, std::vector<std::shared_ptr<Value>> vals_)
        : tab_name(std::move(tab_name_)), vals(std::move(vals_)) {
    }
};

struct DeleteStmt : public TreeNode {
    std::string tab_name;
    std::vector<std::shared_ptr<BinaryExpr>> conds;

    DeleteStmt(std::string tab_name_, std::vector<std::shared_ptr<BinaryExpr>> conds_)
        : tab_name(std::move(tab_name_)), conds(std::move(conds_)) {
    }
};

struct UpdateStmt : public TreeNode {
    std::string tab_name;
    std::vector<std::shared_ptr<SetClause>> set_clauses;
    std::vector<std::shared_ptr<BinaryExpr>> conds;

    UpdateStmt(std::string tab_name_,
               std::vector<std::shared_ptr<SetClause>> set_clauses_,
               std::vector<std::shared_ptr<BinaryExpr>> conds_)
        : tab_name(std::move(tab_name_)), set_clauses(std::move(set_clauses_)), conds(std::move(conds_)) {
    }
};
struct JoinExpr : public TreeNode {
    std::string left;
    std::string right;
    std::vector<std::shared_ptr<BinaryExpr>> conds;
    JoinType type;

    JoinExpr(std::string left_, std::string right_,
             std::vector<std::shared_ptr<BinaryExpr>> conds_, JoinType type_)
        : left(std::move(left_)), right(std::move(right_)), conds(std::move(conds_)), type(type_) {
    }
};

struct TabRef : public TreeNode {
    std::string tab_name;
    std::string alias;

    TabRef(const std::string &name, const std::string &alias_) : tab_name(name), alias(alias_) {
    }

    const std::string &get_name() const {
        return alias.empty() ? tab_name : alias;
    }
};

struct SelectStmt : public TreeNode {
    std::vector<std::shared_ptr<Col>> cols;
    std::vector<std::string> tabs;
    std::vector<std::shared_ptr<TabRef>> from;
    std::vector<std::shared_ptr<BinaryExpr>> conds;
    std::vector<std::shared_ptr<JoinExpr>> jointree;

    bool has_sort;
    std::shared_ptr<OrderBy> order;

    bool is_group;
    std::shared_ptr<GroupBy> group_by;

    std::shared_ptr<LimitClause> limit_clause;

    bool is_explain_ = false;

    SelectStmt(std::vector<std::shared_ptr<Col>> cols_,
               std::vector<std::string> tabs_,
               std::vector<std::shared_ptr<JoinExpr>> jointree_,
               std::vector<std::shared_ptr<BinaryExpr>> conds_,
               std::shared_ptr<OrderBy> order_,
               std::shared_ptr<GroupBy> group_by_,
               std::shared_ptr<LimitClause> limit_clause_) : cols(std::move(cols_)),
                                                             tabs(std::move(tabs_)),
                                                             jointree(std::move(jointree_)),
                                                             conds(std::move(conds_)),
                                                             order(std::move(order_)),
                                                             group_by(std::move(group_by_)),
                                                             limit_clause(std::move(limit_clause_)) {
        has_sort = (bool)order;
        is_group = (bool)group_by;
    }

    SelectStmt(std::vector<std::shared_ptr<Col>> cols_,
               std::vector<std::shared_ptr<TabRef>> from_,
               std::vector<std::shared_ptr<JoinExpr>> jointree_,
               std::vector<std::shared_ptr<BinaryExpr>> conds_,
               std::shared_ptr<OrderBy> order_) : cols(std::move(cols_)),
                                                  from(from_),
                                                  jointree(std::move(jointree_)),
                                                  conds(std::move(conds_)),
                                                  order(std::move(order_)) {
        has_sort = (bool)order;
    }

    bool is_agg() {
        for (auto col : cols) {
            if (col->is_agg) {
                return true;
            }
        }
        return false;
    }
};

// set enable_nestloop
struct SetStmt : public TreeNode {
    SetKnobType set_knob_type_;
    bool bool_val_;

    SetStmt(SetKnobType &type, bool bool_value)
        : set_knob_type_(type), bool_val_(bool_value) {
    }
};

// Semantic value
struct SemValue {
    int sv_int;
    float sv_float;
    std::string sv_str;
    bool sv_bool;
    std::string sv_path;
    OrderByDir sv_orderby_dir;
    std::vector<std::string> sv_strs;

    std::shared_ptr<TreeNode> sv_node;

    SvCompOp sv_comp_op;

    std::shared_ptr<TypeLen> sv_type_len;

    std::shared_ptr<Field> sv_field;
    std::vector<std::shared_ptr<Field>> sv_fields;

    std::shared_ptr<Expr> sv_expr;

    std::shared_ptr<Value> sv_val;
    std::vector<std::shared_ptr<Value>> sv_vals;

    std::shared_ptr<Col> sv_col;
    std::vector<std::shared_ptr<Col>> sv_cols;

    std::shared_ptr<SetClause> sv_set_clause;
    std::vector<std::shared_ptr<SetClause>> sv_set_clauses;

    std::shared_ptr<BinaryExpr> sv_cond;
    std::vector<std::shared_ptr<BinaryExpr>> sv_conds;

    std::shared_ptr<OrderBy> sv_orderby;

    SetKnobType sv_setKnobType;

    AggType sv_aggType;
    std::shared_ptr<OrderBy> orderby_clause_ptr;
    std::shared_ptr<OrderByItem> orderby_item_ptr;
    std::shared_ptr<std::vector<std::shared_ptr<ast::OrderByItem>>> orderby_item_vec_ptr;
    std::shared_ptr<GroupBy> sv_groupBy;
    std::shared_ptr<LimitClause> sv_limit;

    std::shared_ptr<TabRef> sv_tab_ref;
    std::vector<std::shared_ptr<TabRef>> sv_tab_refs;
};

extern std::shared_ptr<ast::TreeNode> parse_tree;

}  // namespace ast

#define YYSTYPE ast::SemValue
