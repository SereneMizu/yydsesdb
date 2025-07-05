%{
#include "ast.h"
#include "errors.h"
#include "yacc.tab.h"
#include <iostream>
#include <memory>

int yylex(YYSTYPE *yylval, YYLTYPE *yylloc);

void yyerror(YYLTYPE *locp, const char* s) {
    std::cerr << "Parser Error at line " << locp->first_line << " column " << locp->first_column << ": " << s << std::endl;
    // std::string error_message = "Parser Error at line " + 
    //                             std::to_string(locp->first_line) + 
    //                             " column " + 
    //                             std::to_string(locp->first_column) + 
    //                             ": " + s;
    // std::cerr << error_message << std::endl; 
    // throw RMDBError(error_message); 
}

using namespace ast;
%}

// request a pure (reentrant) parser
%define api.pure full
// enable location in error handler
%locations
// enable verbose syntax error message
%define parse.error verbose

// keywords
%token SHOW TABLES CREATE TABLE DROP DESC INSERT INTO VALUES DELETE FROM ASC ORDER BY
WHERE UPDATE SET SELECT INT CHAR FLOAT INDEX AND JOIN EXIT HELP TXN_BEGIN TXN_COMMIT TXN_ABORT TXN_ROLLBACK ORDER_BY ENABLE_NESTLOOP ENABLE_SORTMERGE
// non-keywords
%token LEQ NEQ GEQ T_EOF

%token AVG SUM COUNT MAX MIN AS GROUP HAVING IN LIMIT

// type-specific tokens
%token <sv_str> IDENTIFIER VALUE_STRING
%token <sv_int> VALUE_INT
%token <sv_float> VALUE_FLOAT
%token <sv_bool> VALUE_BOOL

// specify types for non-terminal symbol
%type <sv_node> stmt dbStmt ddl dml txnStmt setStmt
%type <sv_field> field
%type <sv_fields> fieldList
%type <sv_type_len> type
%type <sv_comp_op> op
%type <sv_expr> expr
%type <sv_val> value
%type <sv_vals> valueList
%type <sv_str> tbName colName
%type <sv_strs> tableList colNameList
%type <sv_col> col
%type <sv_cols> colList selector group_col_list
%type <sv_set_clause> setClause
%type <sv_set_clauses> setClauses
%type <sv_cond> condition
%type <sv_conds> whereClause  optWhereClause having_clause
%type <sv_orderby_dir> opt_asc_desc
%type <sv_setKnobType> set_knob_type
%type <sv_aggType> agg_type
%type <sv_groupBy> opt_group_clause
%type <sv_selectStmt> select_stmt
%type <orderby_clause_ptr> opt_order_clause
%type <orderby_item_ptr> order_single_item
%type <orderby_item_vec_ptr> order_item_list 
%type <sv_limit> limit_clause limit_clause_opt

%%
start:
        stmt ';'
    {
        parse_tree = $1;
        YYACCEPT;
    }
    |   HELP
    {
        parse_tree = std::make_shared<Help>();
        YYACCEPT;
    }
    |   EXIT
    {
        parse_tree = nullptr;
        YYACCEPT;
    }
    |   T_EOF
    {
        parse_tree = nullptr;
        YYACCEPT;
    }
    ;

select_stmt:
        SELECT selector FROM tableList optWhereClause opt_order_clause opt_group_clause limit_clause_opt
    {
        $$ = std::make_shared<SelectStmt>(
            std::move($2),
            std::move($4),
            std::move($5),
            std::move($6),
            std::move($7),
            std::move($8)
        );
    }
    ;

limit_clause_opt:
        limit_clause
    |   /* empty */
    {
        $$ = nullptr;
    }
    ;


limit_clause:
    LIMIT VALUE_INT
    {
        $$ = std::make_shared<ast::LimitClause>($2);
    }
    ;


agg_type:
    SUM
    {
        $$ = AggType::SUM;
    }
    | COUNT
    {
        $$ = AggType::COUNT;
    }
    | MIN
    {
        $$ = AggType::MIN;
    }
    | MAX
    {
        $$ = AggType::MAX;
    }
    | AVG
    {
        $$ = AggType::AVG;
    }
    ;

opt_group_clause:
    /* epsilon */ { /* ignore*/ }
    |
    GROUP BY group_col_list
    {
       $$ =  std::make_shared<GroupBy>($3);
    }
    |
    GROUP BY group_col_list having_clause
    {
        $$ = std::make_shared<GroupBy>($3, $4);
    }
    ;

group_col_list:
    col
    {
        $$ = std::vector<std::shared_ptr<Col>>{$1};
    }
    | group_col_list ',' col
    {
        $$.push_back($3);
    }
    ;

having_clause:
    HAVING condition
    {
        $$ = std::vector<std::shared_ptr<BinaryExpr>>{$2};
    }
    |
    having_clause AND condition
    {
        $$.push_back($3);
    }
    ;

stmt:
        dbStmt
    |   ddl
    |   dml
    |   txnStmt
    |   setStmt
    ;

txnStmt:
        TXN_BEGIN
    {
        $$ = std::make_shared<TxnBegin>();
    }
    |   TXN_COMMIT
    {
        $$ = std::make_shared<TxnCommit>();
    }
    |   TXN_ABORT
    {
        $$ = std::make_shared<TxnAbort>();
    }
    | TXN_ROLLBACK
    {
        $$ = std::make_shared<TxnRollback>();
    }
    ;

dbStmt:
        SHOW TABLES
    {
        $$ = std::make_shared<ShowTables>();
    }
    /* |   SHOW INDEX FROM tbName
    {
        $$ = std::make_shared<ShowIndex>($4);
    } */
    ;

setStmt:
        SET set_knob_type '=' VALUE_BOOL
    {
        $$ = std::make_shared<SetStmt>($2, $4);
    }
    ;

ddl:
        CREATE TABLE tbName '(' fieldList ')'
    {
        $$ = std::make_shared<CreateTable>($3, $5);
    }
    |   DROP TABLE tbName
    {
        $$ = std::make_shared<DropTable>($3);
    }
    |   DESC tbName
    {
        $$ = std::make_shared<DescTable>($2);
    }
    |   CREATE INDEX tbName '(' colNameList ')'
    {
        $$ = std::make_shared<CreateIndex>($3, $5);
    }
    |   DROP INDEX tbName '(' colNameList ')'
    {
        $$ = std::make_shared<DropIndex>($3, $5);
    }
    ;

dml:
        INSERT INTO tbName VALUES '(' valueList ')'
    {
        $$ = std::make_shared<InsertStmt>($3, $6);
    }
    |   DELETE FROM tbName optWhereClause
    {
        $$ = std::make_shared<DeleteStmt>($3, $4);
    }
    |   UPDATE tbName SET setClauses optWhereClause
    {
        $$ = std::make_shared<UpdateStmt>($2, $4, $5);
    }
    /* |   SELECT selector FROM tableList optWhereClause opt_order_clause opt_group_clause
    {
        $$ = std::make_shared<SelectStmt>($2, $4, $5, $6, $7);
    } */
    |   SELECT selector FROM tableList optWhereClause opt_order_clause opt_group_clause limit_clause_opt
    {
        $$ = std::make_shared<SelectStmt>(
            std::move($2),
            std::move($4),
            std::move($5),
            std::move($6),
            std::move($7),
            std::move($8) 
        );
        }
    ;

fieldList:
        field
    {
        $$ = std::vector<std::shared_ptr<Field>>{$1};
    }
    |   fieldList ',' field
    {
        $$.push_back($3);
    }
    ;

colNameList:
        colName
    {
        $$ = std::vector<std::string>{$1};
    }
    | colNameList ',' colName
    {
        $$.push_back($3);
    }
    ;

field:
        colName type
    {
        $$ = std::make_shared<ColDef>($1, $2);
    }
    ;

type:
        INT
    {
        $$ = std::make_shared<TypeLen>(SV_TYPE_INT, sizeof(int));
    }
    |   CHAR '(' VALUE_INT ')'
    {
        $$ = std::make_shared<TypeLen>(SV_TYPE_STRING, $3);
    }
    |   FLOAT
    {
        $$ = std::make_shared<TypeLen>(SV_TYPE_FLOAT, sizeof(float));
    }
    ;

valueList:
        value
    {
        $$ = std::vector<std::shared_ptr<Value>>{$1};
    }
    |   valueList ',' value
    {
        $$.push_back($3);
    }
    ;

value:
        VALUE_INT
    {
        $$ = std::make_shared<IntLit>($1);
    }
    |   VALUE_FLOAT
    {
        $$ = std::make_shared<FloatLit>($1);
    }
    |   VALUE_STRING
    {
        $$ = std::make_shared<StringLit>($1);
    }
    |   VALUE_BOOL
    {
        $$ = std::make_shared<BoolLit>($1);
    }
    ;

condition:
        col op expr
    {
        $$ = std::make_shared<BinaryExpr>($1, $2, $3);
    }
    /* |   col op '(' select_stmt ')'
    {
        $$ = std::make_shared<BinaryExpr>($1, $2, $4);
    }
    |   col IN '(' select_stmt ')'
    {
        $$ = std::make_shared<BinaryExpr>($1, $4);
    } */
    |   col IN '(' valueList ')'
    {
        $$ = std::make_shared<BinaryExpr>($1, $4);
    }
    ;

optWhereClause:
        /* epsilon */ { /* ignore*/ }
    |   WHERE whereClause
    {
        $$ = $2;
    }
    ;

whereClause:
        condition 
    {
        $$ = std::vector<std::shared_ptr<BinaryExpr>>{$1};
    }
    |   whereClause AND condition
    {
        $$.push_back($3);
    }
    ;

col:
        tbName '.' colName
    {
        $$ = std::make_shared<Col>($1, $3);
    }
    |   colName
    {
        $$ = std::make_shared<Col>("", $1);
    }
    |   agg_type '(' colName ')'
    {
        // $$ = std::make_shared<Col>("", $3, $1);
        $$ = std::make_shared<Col>("", $3);
        $$->is_agg = true;
        $$->agg_type = $1;
    }
    |   agg_type '(' tbName '.' colName ')'
    {
        // $$ = std::make_shared<Col>("", $5, $1);
        $$ = std::make_shared<Col>($3, $5);
        $$->is_agg = true;
        $$->agg_type = $1;
    }
    |   agg_type '(' '*' ')'
    {
        // $$ = std::make_shared<Col>("", "*", $1);
        $$ = std::make_shared<Col>("", "*");
        $$->is_agg = true;
        $$->agg_type = ast::AggType::COUNT_ALL;
    }
    ;

colList:
        col
    {
        $$ = std::vector<std::shared_ptr<Col>>{$1};
    }
    |   colList ',' col
    {
        $$.push_back($3);
    }
    | col AS colName
    {
        $1->alias = $3;
        $$ = std::vector<std::shared_ptr<Col>>{$1};
    }
    |  colList ',' col AS colName
    {
        $3->alias = $5;
        $$.push_back($3);
    }
    ;

op:
        '='
    {
        $$ = SV_OP_EQ;
    }
    |   '<'
    {
        $$ = SV_OP_LT;
    }
    |   '>'
    {
        $$ = SV_OP_GT;
    }
    |   NEQ
    {
        $$ = SV_OP_NE;
    }
    |   LEQ
    {
        $$ = SV_OP_LE;
    }
    |   GEQ
    {
        $$ = SV_OP_GE;
    }
    ;

expr:
        value
    {
        $$ = std::static_pointer_cast<Expr>($1);
    }
    |   col
    {
        $$ = std::static_pointer_cast<Expr>($1);
        $$->is_agg = $1->is_agg;
    }
    ;

setClauses:
        setClause
    {
        $$ = std::vector<std::shared_ptr<SetClause>>{$1};
    }
    |   setClauses ',' setClause
    {
        $$.push_back($3);
    }
    ;

setClause:
        colName '=' value
    {
        $$ = std::make_shared<SetClause>($1, $3);
    }
    ;

selector:
        '*'
    {
        $$ = std::vector<std::shared_ptr<Col>>();
    }
    |   colList
    {
        $$ = $1;
    }
    ;

tableList:
        tbName
    {
        $$ = std::vector<std::string>{$1};
    }
    |   tableList ',' tbName
    {
        $$.push_back($3);
    }
    |   tableList JOIN tbName
    {
        $$.push_back($3);
    }
    ;

opt_order_clause:
    ORDER BY order_item_list
    { 
        $$ = std::make_shared<OrderBy>(std::move(*$3)); 
    }
    |   /* epsilon */ 
    { 
        /* ignore*/ 
        $$ = nullptr;
    }
    ;

order_item_list:
    order_single_item
    {
        $$ = std::make_shared<std::vector<std::shared_ptr<OrderByItem>>>(
            std::vector<std::shared_ptr<OrderByItem>>{ $1 }
        ); 
    }
    |   order_item_list ',' order_single_item
    {
        $1->push_back($3); 
        $$ = $1;
    }
    ;

order_single_item:
      col  opt_asc_desc 
    { 
        $$ = std::make_shared<OrderByItem>($1, $2);
    }
    ;   

opt_asc_desc:
    ASC          { $$ = OrderBy_ASC;     }
    |  DESC      { $$ = OrderBy_DESC;    }
    |       { $$ = OrderBy_DEFAULT; }
    ;    

set_knob_type:
    ENABLE_NESTLOOP { $$ = EnableNestLoop; }
    |   ENABLE_SORTMERGE { $$ = EnableSortMerge; }
    ;

tbName: IDENTIFIER;

colName: IDENTIFIER;
%%
