/* A Bison parser, made by GNU Bison 3.8.2.  */

/* Bison implementation for Yacc-like parsers in C

   Copyright (C) 1984, 1989-1990, 2000-2015, 2018-2021 Free Software Foundation,
   Inc.

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <https://www.gnu.org/licenses/>.  */

/* As a special exception, you may create a larger work that contains
   part or all of the Bison parser skeleton and distribute that work
   under terms of your choice, so long as that work isn't itself a
   parser generator using the skeleton or a modified version thereof
   as a parser skeleton.  Alternatively, if you modify or redistribute
   the parser skeleton itself, you may (at your option) remove this
   special exception, which will cause the skeleton and the resulting
   Bison output files to be licensed under the GNU General Public
   License without this special exception.

   This special exception was added by the Free Software Foundation in
   version 2.2 of Bison.  */

/* C LALR(1) parser skeleton written by Richard Stallman, by
   simplifying the original so-called "semantic" parser.  */

/* DO NOT RELY ON FEATURES THAT ARE NOT DOCUMENTED in the manual,
   especially those whose name start with YY_ or yy_.  They are
   private implementation details that can be changed or removed.  */

/* All symbols defined below should begin with yy or YY, to avoid
   infringing on user name space.  This should be done even for local
   variables, as they might otherwise be expanded by user macros.
   There are some unavoidable exceptions within include files to
   define necessary library symbols; they are noted "INFRINGES ON
   USER NAME SPACE" below.  */

/* Identify Bison output, and Bison version.  */
#define YYBISON 30802

/* Bison version string.  */
#define YYBISON_VERSION "3.8.2"

/* Skeleton name.  */
#define YYSKELETON_NAME "yacc.c"

/* Pure parsers.  */
#define YYPURE 2

/* Push parsers.  */
#define YYPUSH 0

/* Pull parsers.  */
#define YYPULL 1




/* First part of user prologue.  */
#line 1 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"

#include "ast.h"
#include "yacc.tab.h"
#include <iostream>
#include <memory>

int yylex(YYSTYPE *yylval, YYLTYPE *yylloc);

void yyerror(YYLTYPE *locp, const char* s) {
    std::cerr << "Parser Error at line " << locp->first_line << " column " << locp->first_column << ": " << s << std::endl;
}

static std::vector<std::shared_ptr<ast::JoinExpr>> current_jointree;

using namespace ast;

#line 88 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"

# ifndef YY_CAST
#  ifdef __cplusplus
#   define YY_CAST(Type, Val) static_cast<Type> (Val)
#   define YY_REINTERPRET_CAST(Type, Val) reinterpret_cast<Type> (Val)
#  else
#   define YY_CAST(Type, Val) ((Type) (Val))
#   define YY_REINTERPRET_CAST(Type, Val) ((Type) (Val))
#  endif
# endif
# ifndef YY_NULLPTR
#  if defined __cplusplus
#   if 201103L <= __cplusplus
#    define YY_NULLPTR nullptr
#   else
#    define YY_NULLPTR 0
#   endif
#  else
#   define YY_NULLPTR ((void*)0)
#  endif
# endif

#include "yacc.tab.h"
/* Symbol kind.  */
enum yysymbol_kind_t
{
  YYSYMBOL_YYEMPTY = -2,
  YYSYMBOL_YYEOF = 0,                      /* "end of file"  */
  YYSYMBOL_YYerror = 1,                    /* error  */
  YYSYMBOL_YYUNDEF = 2,                    /* "invalid token"  */
  YYSYMBOL_SHOW = 3,                       /* SHOW  */
  YYSYMBOL_TABLES = 4,                     /* TABLES  */
  YYSYMBOL_CREATE = 5,                     /* CREATE  */
  YYSYMBOL_TABLE = 6,                      /* TABLE  */
  YYSYMBOL_DROP = 7,                       /* DROP  */
  YYSYMBOL_DESC = 8,                       /* DESC  */
  YYSYMBOL_INSERT = 9,                     /* INSERT  */
  YYSYMBOL_INTO = 10,                      /* INTO  */
  YYSYMBOL_VALUES = 11,                    /* VALUES  */
  YYSYMBOL_DELETE = 12,                    /* DELETE  */
  YYSYMBOL_FROM = 13,                      /* FROM  */
  YYSYMBOL_ASC = 14,                       /* ASC  */
  YYSYMBOL_ORDER = 15,                     /* ORDER  */
  YYSYMBOL_BY = 16,                        /* BY  */
  YYSYMBOL_STATIC_CHECKPOINT = 17,         /* STATIC_CHECKPOINT  */
  YYSYMBOL_WHERE = 18,                     /* WHERE  */
  YYSYMBOL_UPDATE = 19,                    /* UPDATE  */
  YYSYMBOL_SET = 20,                       /* SET  */
  YYSYMBOL_SELECT = 21,                    /* SELECT  */
  YYSYMBOL_INT = 22,                       /* INT  */
  YYSYMBOL_CHAR = 23,                      /* CHAR  */
  YYSYMBOL_FLOAT = 24,                     /* FLOAT  */
  YYSYMBOL_INDEX = 25,                     /* INDEX  */
  YYSYMBOL_AND = 26,                       /* AND  */
  YYSYMBOL_SEMI = 27,                      /* SEMI  */
  YYSYMBOL_JOIN = 28,                      /* JOIN  */
  YYSYMBOL_ON = 29,                        /* ON  */
  YYSYMBOL_EXIT = 30,                      /* EXIT  */
  YYSYMBOL_HELP = 31,                      /* HELP  */
  YYSYMBOL_TXN_BEGIN = 32,                 /* TXN_BEGIN  */
  YYSYMBOL_TXN_COMMIT = 33,                /* TXN_COMMIT  */
  YYSYMBOL_TXN_ABORT = 34,                 /* TXN_ABORT  */
  YYSYMBOL_TXN_ROLLBACK = 35,              /* TXN_ROLLBACK  */
  YYSYMBOL_ORDER_BY = 36,                  /* ORDER_BY  */
  YYSYMBOL_ENABLE_NESTLOOP = 37,           /* ENABLE_NESTLOOP  */
  YYSYMBOL_ENABLE_SORTMERGE = 38,          /* ENABLE_SORTMERGE  */
  YYSYMBOL_LEQ = 39,                       /* LEQ  */
  YYSYMBOL_NEQ = 40,                       /* NEQ  */
  YYSYMBOL_GEQ = 41,                       /* GEQ  */
  YYSYMBOL_T_EOF = 42,                     /* T_EOF  */
  YYSYMBOL_AVG = 43,                       /* AVG  */
  YYSYMBOL_SUM = 44,                       /* SUM  */
  YYSYMBOL_COUNT = 45,                     /* COUNT  */
  YYSYMBOL_MAX = 46,                       /* MAX  */
  YYSYMBOL_MIN = 47,                       /* MIN  */
  YYSYMBOL_AS = 48,                        /* AS  */
  YYSYMBOL_GROUP = 49,                     /* GROUP  */
  YYSYMBOL_HAVING = 50,                    /* HAVING  */
  YYSYMBOL_LIMIT = 51,                     /* LIMIT  */
  YYSYMBOL_EXPLAIN = 52,                   /* EXPLAIN  */
  YYSYMBOL_IDENTIFIER = 53,                /* IDENTIFIER  */
  YYSYMBOL_VALUE_STRING = 54,              /* VALUE_STRING  */
  YYSYMBOL_VALUE_INT = 55,                 /* VALUE_INT  */
  YYSYMBOL_VALUE_FLOAT = 56,               /* VALUE_FLOAT  */
  YYSYMBOL_VALUE_BOOL = 57,                /* VALUE_BOOL  */
  YYSYMBOL_58_ = 58,                       /* ';'  */
  YYSYMBOL_59_ = 59,                       /* ','  */
  YYSYMBOL_60_ = 60,                       /* '='  */
  YYSYMBOL_61_ = 61,                       /* '('  */
  YYSYMBOL_62_ = 62,                       /* ')'  */
  YYSYMBOL_63_ = 63,                       /* '.'  */
  YYSYMBOL_64_ = 64,                       /* '*'  */
  YYSYMBOL_65_ = 65,                       /* '<'  */
  YYSYMBOL_66_ = 66,                       /* '>'  */
  YYSYMBOL_YYACCEPT = 67,                  /* $accept  */
  YYSYMBOL_start = 68,                     /* start  */
  YYSYMBOL_limit_clause_opt = 69,          /* limit_clause_opt  */
  YYSYMBOL_limit_clause = 70,              /* limit_clause  */
  YYSYMBOL_agg_type = 71,                  /* agg_type  */
  YYSYMBOL_opt_group_clause = 72,          /* opt_group_clause  */
  YYSYMBOL_group_col_list = 73,            /* group_col_list  */
  YYSYMBOL_having_clause = 74,             /* having_clause  */
  YYSYMBOL_stmt = 75,                      /* stmt  */
  YYSYMBOL_txnStmt = 76,                   /* txnStmt  */
  YYSYMBOL_dbStmt = 77,                    /* dbStmt  */
  YYSYMBOL_setStmt = 78,                   /* setStmt  */
  YYSYMBOL_ddl = 79,                       /* ddl  */
  YYSYMBOL_dml = 80,                       /* dml  */
  YYSYMBOL_fieldList = 81,                 /* fieldList  */
  YYSYMBOL_colNameList = 82,               /* colNameList  */
  YYSYMBOL_field = 83,                     /* field  */
  YYSYMBOL_type = 84,                      /* type  */
  YYSYMBOL_valueList = 85,                 /* valueList  */
  YYSYMBOL_value = 86,                     /* value  */
  YYSYMBOL_condition = 87,                 /* condition  */
  YYSYMBOL_optWhereClause = 88,            /* optWhereClause  */
  YYSYMBOL_whereClause = 89,               /* whereClause  */
  YYSYMBOL_col = 90,                       /* col  */
  YYSYMBOL_colList = 91,                   /* colList  */
  YYSYMBOL_op = 92,                        /* op  */
  YYSYMBOL_expr = 93,                      /* expr  */
  YYSYMBOL_setClauses = 94,                /* setClauses  */
  YYSYMBOL_setClause = 95,                 /* setClause  */
  YYSYMBOL_selector = 96,                  /* selector  */
  YYSYMBOL_table_ref = 97,                 /* table_ref  */
  YYSYMBOL_from_clause = 98,               /* from_clause  */
  YYSYMBOL_tableList = 99,                 /* tableList  */
  YYSYMBOL_opt_on_clause = 100,            /* opt_on_clause  */
  YYSYMBOL_opt_order_clause = 101,         /* opt_order_clause  */
  YYSYMBOL_order_single_item = 102,        /* order_single_item  */
  YYSYMBOL_order_item_list = 103,          /* order_item_list  */
  YYSYMBOL_opt_asc_desc = 104,             /* opt_asc_desc  */
  YYSYMBOL_set_knob_type = 105,            /* set_knob_type  */
  YYSYMBOL_tbName = 106,                   /* tbName  */
  YYSYMBOL_colName = 107                   /* colName  */
};
typedef enum yysymbol_kind_t yysymbol_kind_t;




#ifdef short
# undef short
#endif

/* On compilers that do not define __PTRDIFF_MAX__ etc., make sure
   <limits.h> and (if available) <stdint.h> are included
   so that the code can choose integer types of a good width.  */

#ifndef __PTRDIFF_MAX__
# include <limits.h> /* INFRINGES ON USER NAME SPACE */
# if defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stdint.h> /* INFRINGES ON USER NAME SPACE */
#  define YY_STDINT_H
# endif
#endif

/* Narrow types that promote to a signed type and that can represent a
   signed or unsigned integer of at least N bits.  In tables they can
   save space and decrease cache pressure.  Promoting to a signed type
   helps avoid bugs in integer arithmetic.  */

#ifdef __INT_LEAST8_MAX__
typedef __INT_LEAST8_TYPE__ yytype_int8;
#elif defined YY_STDINT_H
typedef int_least8_t yytype_int8;
#else
typedef signed char yytype_int8;
#endif

#ifdef __INT_LEAST16_MAX__
typedef __INT_LEAST16_TYPE__ yytype_int16;
#elif defined YY_STDINT_H
typedef int_least16_t yytype_int16;
#else
typedef short yytype_int16;
#endif

/* Work around bug in HP-UX 11.23, which defines these macros
   incorrectly for preprocessor constants.  This workaround can likely
   be removed in 2023, as HPE has promised support for HP-UX 11.23
   (aka HP-UX 11i v2) only through the end of 2022; see Table 2 of
   <https://h20195.www2.hpe.com/V2/getpdf.aspx/4AA4-7673ENW.pdf>.  */
#ifdef __hpux
# undef UINT_LEAST8_MAX
# undef UINT_LEAST16_MAX
# define UINT_LEAST8_MAX 255
# define UINT_LEAST16_MAX 65535
#endif

#if defined __UINT_LEAST8_MAX__ && __UINT_LEAST8_MAX__ <= __INT_MAX__
typedef __UINT_LEAST8_TYPE__ yytype_uint8;
#elif (!defined __UINT_LEAST8_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST8_MAX <= INT_MAX)
typedef uint_least8_t yytype_uint8;
#elif !defined __UINT_LEAST8_MAX__ && UCHAR_MAX <= INT_MAX
typedef unsigned char yytype_uint8;
#else
typedef short yytype_uint8;
#endif

#if defined __UINT_LEAST16_MAX__ && __UINT_LEAST16_MAX__ <= __INT_MAX__
typedef __UINT_LEAST16_TYPE__ yytype_uint16;
#elif (!defined __UINT_LEAST16_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST16_MAX <= INT_MAX)
typedef uint_least16_t yytype_uint16;
#elif !defined __UINT_LEAST16_MAX__ && USHRT_MAX <= INT_MAX
typedef unsigned short yytype_uint16;
#else
typedef int yytype_uint16;
#endif

#ifndef YYPTRDIFF_T
# if defined __PTRDIFF_TYPE__ && defined __PTRDIFF_MAX__
#  define YYPTRDIFF_T __PTRDIFF_TYPE__
#  define YYPTRDIFF_MAXIMUM __PTRDIFF_MAX__
# elif defined PTRDIFF_MAX
#  ifndef ptrdiff_t
#   include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  endif
#  define YYPTRDIFF_T ptrdiff_t
#  define YYPTRDIFF_MAXIMUM PTRDIFF_MAX
# else
#  define YYPTRDIFF_T long
#  define YYPTRDIFF_MAXIMUM LONG_MAX
# endif
#endif

#ifndef YYSIZE_T
# ifdef __SIZE_TYPE__
#  define YYSIZE_T __SIZE_TYPE__
# elif defined size_t
#  define YYSIZE_T size_t
# elif defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  define YYSIZE_T size_t
# else
#  define YYSIZE_T unsigned
# endif
#endif

#define YYSIZE_MAXIMUM                                  \
  YY_CAST (YYPTRDIFF_T,                                 \
           (YYPTRDIFF_MAXIMUM < YY_CAST (YYSIZE_T, -1)  \
            ? YYPTRDIFF_MAXIMUM                         \
            : YY_CAST (YYSIZE_T, -1)))

#define YYSIZEOF(X) YY_CAST (YYPTRDIFF_T, sizeof (X))


/* Stored state numbers (used for stacks). */
typedef yytype_uint8 yy_state_t;

/* State numbers in computations.  */
typedef int yy_state_fast_t;

#ifndef YY_
# if defined YYENABLE_NLS && YYENABLE_NLS
#  if ENABLE_NLS
#   include <libintl.h> /* INFRINGES ON USER NAME SPACE */
#   define YY_(Msgid) dgettext ("bison-runtime", Msgid)
#  endif
# endif
# ifndef YY_
#  define YY_(Msgid) Msgid
# endif
#endif


#ifndef YY_ATTRIBUTE_PURE
# if defined __GNUC__ && 2 < __GNUC__ + (96 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_PURE __attribute__ ((__pure__))
# else
#  define YY_ATTRIBUTE_PURE
# endif
#endif

#ifndef YY_ATTRIBUTE_UNUSED
# if defined __GNUC__ && 2 < __GNUC__ + (7 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_UNUSED __attribute__ ((__unused__))
# else
#  define YY_ATTRIBUTE_UNUSED
# endif
#endif

/* Suppress unused-variable warnings by "using" E.  */
#if ! defined lint || defined __GNUC__
# define YY_USE(E) ((void) (E))
#else
# define YY_USE(E) /* empty */
#endif

/* Suppress an incorrect diagnostic about yylval being uninitialized.  */
#if defined __GNUC__ && ! defined __ICC && 406 <= __GNUC__ * 100 + __GNUC_MINOR__
# if __GNUC__ * 100 + __GNUC_MINOR__ < 407
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")
# else
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")              \
    _Pragma ("GCC diagnostic ignored \"-Wmaybe-uninitialized\"")
# endif
# define YY_IGNORE_MAYBE_UNINITIALIZED_END      \
    _Pragma ("GCC diagnostic pop")
#else
# define YY_INITIAL_VALUE(Value) Value
#endif
#ifndef YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_END
#endif
#ifndef YY_INITIAL_VALUE
# define YY_INITIAL_VALUE(Value) /* Nothing. */
#endif

#if defined __cplusplus && defined __GNUC__ && ! defined __ICC && 6 <= __GNUC__
# define YY_IGNORE_USELESS_CAST_BEGIN                          \
    _Pragma ("GCC diagnostic push")                            \
    _Pragma ("GCC diagnostic ignored \"-Wuseless-cast\"")
# define YY_IGNORE_USELESS_CAST_END            \
    _Pragma ("GCC diagnostic pop")
#endif
#ifndef YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_END
#endif


#define YY_ASSERT(E) ((void) (0 && (E)))

#if 1

/* The parser invokes alloca or malloc; define the necessary symbols.  */

# ifdef YYSTACK_USE_ALLOCA
#  if YYSTACK_USE_ALLOCA
#   ifdef __GNUC__
#    define YYSTACK_ALLOC __builtin_alloca
#   elif defined __BUILTIN_VA_ARG_INCR
#    include <alloca.h> /* INFRINGES ON USER NAME SPACE */
#   elif defined _AIX
#    define YYSTACK_ALLOC __alloca
#   elif defined _MSC_VER
#    include <malloc.h> /* INFRINGES ON USER NAME SPACE */
#    define alloca _alloca
#   else
#    define YYSTACK_ALLOC alloca
#    if ! defined _ALLOCA_H && ! defined EXIT_SUCCESS
#     include <stdlib.h> /* INFRINGES ON USER NAME SPACE */
      /* Use EXIT_SUCCESS as a witness for stdlib.h.  */
#     ifndef EXIT_SUCCESS
#      define EXIT_SUCCESS 0
#     endif
#    endif
#   endif
#  endif
# endif

# ifdef YYSTACK_ALLOC
   /* Pacify GCC's 'empty if-body' warning.  */
#  define YYSTACK_FREE(Ptr) do { /* empty */; } while (0)
#  ifndef YYSTACK_ALLOC_MAXIMUM
    /* The OS might guarantee only one guard page at the bottom of the stack,
       and a page size can be as small as 4096 bytes.  So we cannot safely
       invoke alloca (N) if N exceeds 4096.  Use a slightly smaller number
       to allow for a few compiler-allocated temporary stack slots.  */
#   define YYSTACK_ALLOC_MAXIMUM 4032 /* reasonable circa 2006 */
#  endif
# else
#  define YYSTACK_ALLOC YYMALLOC
#  define YYSTACK_FREE YYFREE
#  ifndef YYSTACK_ALLOC_MAXIMUM
#   define YYSTACK_ALLOC_MAXIMUM YYSIZE_MAXIMUM
#  endif
#  if (defined __cplusplus && ! defined EXIT_SUCCESS \
       && ! ((defined YYMALLOC || defined malloc) \
             && (defined YYFREE || defined free)))
#   include <stdlib.h> /* INFRINGES ON USER NAME SPACE */
#   ifndef EXIT_SUCCESS
#    define EXIT_SUCCESS 0
#   endif
#  endif
#  ifndef YYMALLOC
#   define YYMALLOC malloc
#   if ! defined malloc && ! defined EXIT_SUCCESS
void *malloc (YYSIZE_T); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
#  ifndef YYFREE
#   define YYFREE free
#   if ! defined free && ! defined EXIT_SUCCESS
void free (void *); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
# endif
#endif /* 1 */

#if (! defined yyoverflow \
     && (! defined __cplusplus \
         || (defined YYLTYPE_IS_TRIVIAL && YYLTYPE_IS_TRIVIAL \
             && defined YYSTYPE_IS_TRIVIAL && YYSTYPE_IS_TRIVIAL)))

/* A type that is properly aligned for any stack member.  */
union yyalloc
{
  yy_state_t yyss_alloc;
  YYSTYPE yyvs_alloc;
  YYLTYPE yyls_alloc;
};

/* The size of the maximum gap between one aligned stack and the next.  */
# define YYSTACK_GAP_MAXIMUM (YYSIZEOF (union yyalloc) - 1)

/* The size of an array large to enough to hold all stacks, each with
   N elements.  */
# define YYSTACK_BYTES(N) \
     ((N) * (YYSIZEOF (yy_state_t) + YYSIZEOF (YYSTYPE) \
             + YYSIZEOF (YYLTYPE)) \
      + 2 * YYSTACK_GAP_MAXIMUM)

# define YYCOPY_NEEDED 1

/* Relocate STACK from its old location to the new one.  The
   local variables YYSIZE and YYSTACKSIZE give the old and new number of
   elements in the stack, and YYPTR gives the new location of the
   stack.  Advance YYPTR to a properly aligned location for the next
   stack.  */
# define YYSTACK_RELOCATE(Stack_alloc, Stack)                           \
    do                                                                  \
      {                                                                 \
        YYPTRDIFF_T yynewbytes;                                         \
        YYCOPY (&yyptr->Stack_alloc, Stack, yysize);                    \
        Stack = &yyptr->Stack_alloc;                                    \
        yynewbytes = yystacksize * YYSIZEOF (*Stack) + YYSTACK_GAP_MAXIMUM; \
        yyptr += yynewbytes / YYSIZEOF (*yyptr);                        \
      }                                                                 \
    while (0)

#endif

#if defined YYCOPY_NEEDED && YYCOPY_NEEDED
/* Copy COUNT objects from SRC to DST.  The source and destination do
   not overlap.  */
# ifndef YYCOPY
#  if defined __GNUC__ && 1 < __GNUC__
#   define YYCOPY(Dst, Src, Count) \
      __builtin_memcpy (Dst, Src, YY_CAST (YYSIZE_T, (Count)) * sizeof (*(Src)))
#  else
#   define YYCOPY(Dst, Src, Count)              \
      do                                        \
        {                                       \
          YYPTRDIFF_T yyi;                      \
          for (yyi = 0; yyi < (Count); yyi++)   \
            (Dst)[yyi] = (Src)[yyi];            \
        }                                       \
      while (0)
#  endif
# endif
#endif /* !YYCOPY_NEEDED */

/* YYFINAL -- State number of the termination state.  */
#define YYFINAL  54
/* YYLAST -- Last index in YYTABLE.  */
#define YYLAST   201

/* YYNTOKENS -- Number of terminals.  */
#define YYNTOKENS  67
/* YYNNTS -- Number of nonterminals.  */
#define YYNNTS  41
/* YYNRULES -- Number of rules.  */
#define YYNRULES  110
/* YYNSTATES -- Number of states.  */
#define YYNSTATES  207

/* YYMAXUTOK -- Last valid token kind.  */
#define YYMAXUTOK   312


/* YYTRANSLATE(TOKEN-NUM) -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex, with out-of-bounds checking.  */
#define YYTRANSLATE(YYX)                                \
  (0 <= (YYX) && (YYX) <= YYMAXUTOK                     \
   ? YY_CAST (yysymbol_kind_t, yytranslate[YYX])        \
   : YYSYMBOL_YYUNDEF)

/* YYTRANSLATE[TOKEN-NUM] -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex.  */
static const yytype_int8 yytranslate[] =
{
       0,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
      61,    62,    64,     2,    59,     2,    63,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,    58,
      65,    60,    66,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     1,     2,     3,     4,
       5,     6,     7,     8,     9,    10,    11,    12,    13,    14,
      15,    16,    17,    18,    19,    20,    21,    22,    23,    24,
      25,    26,    27,    28,    29,    30,    31,    32,    33,    34,
      35,    36,    37,    38,    39,    40,    41,    42,    43,    44,
      45,    46,    47,    48,    49,    50,    51,    52,    53,    54,
      55,    56,    57
};

#if YYDEBUG
/* YYRLINE[YYN] -- Source line where rule number YYN was defined.  */
static const yytype_int16 yyrline[] =
{
       0,    70,    70,    75,    80,    85,    93,    95,   101,   108,
     112,   116,   120,   124,   131,   133,   138,   145,   149,   156,
     161,   168,   169,   170,   171,   172,   176,   180,   184,   188,
     192,   199,   206,   213,   217,   221,   225,   229,   233,   240,
     244,   248,   252,   264,   273,   277,   284,   288,   295,   302,
     306,   310,   317,   321,   328,   332,   336,   340,   347,   354,
     355,   362,   366,   373,   377,   381,   387,   393,   402,   406,
     410,   415,   423,   427,   431,   435,   439,   443,   450,   454,
     462,   466,   473,   478,   485,   489,   496,   500,   504,   511,
     516,   524,   531,   541,   546,   553,   560,   571,   572,   579,
     584,   591,   598,   604,   619,   620,   621,   625,   626,   629,
     631
};
#endif

/** Accessing symbol of state STATE.  */
#define YY_ACCESSING_SYMBOL(State) YY_CAST (yysymbol_kind_t, yystos[State])

#if 1
/* The user-facing name of the symbol whose (internal) number is
   YYSYMBOL.  No bounds checking.  */
static const char *yysymbol_name (yysymbol_kind_t yysymbol) YY_ATTRIBUTE_UNUSED;

/* YYTNAME[SYMBOL-NUM] -- String name of the symbol SYMBOL-NUM.
   First, the terminals, then, starting at YYNTOKENS, nonterminals.  */
static const char *const yytname[] =
{
  "\"end of file\"", "error", "\"invalid token\"", "SHOW", "TABLES",
  "CREATE", "TABLE", "DROP", "DESC", "INSERT", "INTO", "VALUES", "DELETE",
  "FROM", "ASC", "ORDER", "BY", "STATIC_CHECKPOINT", "WHERE", "UPDATE",
  "SET", "SELECT", "INT", "CHAR", "FLOAT", "INDEX", "AND", "SEMI", "JOIN",
  "ON", "EXIT", "HELP", "TXN_BEGIN", "TXN_COMMIT", "TXN_ABORT",
  "TXN_ROLLBACK", "ORDER_BY", "ENABLE_NESTLOOP", "ENABLE_SORTMERGE", "LEQ",
  "NEQ", "GEQ", "T_EOF", "AVG", "SUM", "COUNT", "MAX", "MIN", "AS",
  "GROUP", "HAVING", "LIMIT", "EXPLAIN", "IDENTIFIER", "VALUE_STRING",
  "VALUE_INT", "VALUE_FLOAT", "VALUE_BOOL", "';'", "','", "'='", "'('",
  "')'", "'.'", "'*'", "'<'", "'>'", "$accept", "start",
  "limit_clause_opt", "limit_clause", "agg_type", "opt_group_clause",
  "group_col_list", "having_clause", "stmt", "txnStmt", "dbStmt",
  "setStmt", "ddl", "dml", "fieldList", "colNameList", "field", "type",
  "valueList", "value", "condition", "optWhereClause", "whereClause",
  "col", "colList", "op", "expr", "setClauses", "setClause", "selector",
  "table_ref", "from_clause", "tableList", "opt_on_clause",
  "opt_order_clause", "order_single_item", "order_item_list",
  "opt_asc_desc", "set_knob_type", "tbName", "colName", YY_NULLPTR
};

static const char *
yysymbol_name (yysymbol_kind_t yysymbol)
{
  return yytname[yysymbol];
}
#endif

#define YYPACT_NINF (-130)

#define yypact_value_is_default(Yyn) \
  ((Yyn) == YYPACT_NINF)

#define YYTABLE_NINF (-110)

#define yytable_value_is_error(Yyn) \
  0

/* YYPACT[STATE-NUM] -- Index in YYTABLE of the portion describing
   STATE-NUM.  */
static const yytype_int16 yypact[] =
{
      70,    11,    81,    13,   -28,    41,    28,   -28,    72,    80,
    -130,  -130,  -130,  -130,  -130,  -130,  -130,    34,    68,    23,
    -130,  -130,  -130,  -130,  -130,  -130,    71,   -28,  -130,   -28,
     -28,   -28,  -130,  -130,   -28,   -28,    66,  -130,  -130,    39,
    -130,  -130,  -130,  -130,  -130,    48,  -130,    59,    82,    62,
     115,    69,  -130,    80,  -130,  -130,   -28,    79,    85,  -130,
      88,   120,   116,    89,    86,   -42,    89,    92,   -28,    89,
     137,  -130,    89,    89,    89,    95,    92,  -130,  -130,   -12,
    -130,    97,  -130,    96,   103,   105,  -130,   111,     2,  -130,
    -130,   -28,   -54,  -130,    73,     5,  -130,    10,    60,  -130,
     142,    53,    89,  -130,   117,  -130,    89,  -130,    89,   148,
     -28,   -28,   162,  -130,    15,     6,    89,  -130,  -130,   118,
    -130,  -130,    89,  -130,  -130,  -130,  -130,  -130,  -130,    21,
    -130,    92,  -130,  -130,  -130,  -130,  -130,  -130,   108,  -130,
    -130,    60,   119,  -130,   -28,   149,  -130,   164,   133,   155,
     -28,   -28,   162,   131,  -130,  -130,   132,  -130,    60,  -130,
    -130,  -130,  -130,  -130,  -130,  -130,   149,    92,  -130,    92,
     170,   138,   -28,   149,  -130,  -130,  -130,   126,  -130,  -130,
     142,    31,  -130,   134,    92,   135,  -130,  -130,   149,  -130,
    -130,  -130,  -130,  -130,    92,   -38,  -130,  -130,  -130,  -130,
      92,    92,   165,  -130,  -130,    92,  -130
};

/* YYDEFACT[STATE-NUM] -- Default reduction number in state STATE-NUM.
   Performed when YYTABLE does not specify something else to do.  Zero
   means the default is an error.  */
static const yytype_int8 yydefact[] =
{
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       4,     3,    26,    27,    28,    30,     5,     0,     0,     0,
      24,    21,    25,    22,    23,    31,     0,     0,    29,     0,
       0,     0,   109,    35,     0,     0,     0,   107,   108,     0,
      13,     9,    10,    12,    11,   110,    84,     0,    68,    85,
       0,     0,    64,     0,     1,     2,     0,     0,     0,    34,
       0,     0,    59,     0,     0,     0,     0,     0,     0,     0,
       0,    37,     0,     0,     0,     0,     0,    40,   110,    59,
      80,     0,    32,     0,     0,     0,    70,    69,    59,    93,
      63,     0,     0,    44,     0,     0,    46,     0,     0,    61,
      60,     0,     0,    41,     0,    67,     0,    65,     0,     0,
       0,     0,   100,    89,    59,    86,     0,    33,    49,     0,
      51,    48,     0,    36,    38,    56,    54,    55,    57,     0,
      52,     0,    76,    75,    77,    72,    73,    74,     0,    81,
      82,     0,     0,    71,     0,    97,    94,     0,    14,     0,
       0,     0,   100,     0,    88,    45,     0,    47,     0,    39,
      62,    78,    79,    58,    83,    66,    97,     0,    95,     0,
       0,     7,     0,    97,    90,    43,    87,     0,    53,    96,
      98,   106,   102,    99,     0,     0,    42,     6,    97,    91,
      50,   105,   104,   101,     0,    15,    17,     8,    92,   103,
       0,     0,    16,    19,    18,     0,    20
};

/* YYPGOTO[NTERM-NUM].  */
static const yytype_int16 yypgoto[] =
{
    -130,  -130,  -130,  -130,  -130,  -130,  -130,  -130,  -130,  -130,
    -130,  -130,  -130,  -130,  -130,   121,    78,  -130,  -130,  -101,
    -129,   -65,    29,    -9,  -130,  -130,  -130,  -130,    98,   144,
    -116,  -130,  -130,  -103,    46,     7,  -130,  -130,  -130,    -3,
     -56
};

/* YYDEFGOTO[NTERM-NUM].  */
static const yytype_uint8 yydefgoto[] =
{
       0,    18,   186,   187,    47,   171,   195,   202,    19,    20,
      21,    22,    23,    24,    92,    95,    93,   121,   129,   130,
      99,    77,   100,   101,    49,   138,   163,    79,    80,    50,
     113,   114,    88,   168,   148,   182,   183,   193,    39,    51,
      52
};

/* YYTABLE[YYPACT[STATE-NUM]] -- What to do in state STATE-NUM.  If
   positive, shift that token.  If negative, reduce the rule whose
   number is the opposite.  If YYTABLE_NINF, syntax error.  */
static const yytype_int16 yytable[] =
{
      48,    33,   160,   140,    36,   116,    76,    81,   117,    85,
      86,    45,   200,    90,   103,    25,    94,    96,    96,    30,
      76,   201,    83,   112,    57,    32,    58,    59,    60,   109,
     110,    61,    62,    76,   173,   174,    26,   161,    31,   191,
     164,    35,   149,   150,    48,   192,    81,   102,   141,   152,
     142,    34,   143,    71,   153,    53,   188,   178,    87,   154,
      94,   111,    84,   179,   122,    89,   157,   123,    54,   122,
     189,   203,   124,     1,   151,     2,   206,     3,     4,     5,
     158,    55,     6,   159,    56,   198,    63,    27,   115,     7,
       8,     9,   132,   133,   134,   118,   119,   120,    28,    64,
      10,    11,    12,    13,    14,    15,    29,   145,   146,    37,
      38,  -109,    16,   135,   125,   126,   127,   128,   136,   137,
      65,    67,    17,    40,    41,    42,    43,    44,    68,   162,
      66,    75,    69,    45,    76,    40,    41,    42,    43,    44,
      72,   166,    78,    82,    46,    45,    73,   115,   115,    74,
      91,    40,    41,    42,    43,    44,    98,   104,   105,   108,
     181,    45,   125,   126,   127,   128,   106,   107,   131,   115,
      78,   125,   126,   127,   128,   196,   144,   147,   167,   156,
     169,   165,   170,   172,   176,   181,   184,   177,   190,   185,
     197,   205,   204,   194,   155,    97,   180,    70,   175,     0,
     139,   199
};

static const yytype_int16 yycheck[] =
{
       9,     4,   131,   104,     7,    59,    18,    63,    62,    65,
      66,    53,    50,    69,    79,     4,    72,    73,    74,     6,
      18,    59,    64,    88,    27,    53,    29,    30,    31,    27,
      28,    34,    35,    18,   150,   151,    25,   138,    25,     8,
     141,    13,    27,    28,    53,    14,   102,    59,   104,   114,
     106,    10,   108,    56,    48,    21,   172,   158,    67,    53,
     116,    59,    65,   166,    59,    68,   122,    62,     0,    59,
     173,   200,    62,     3,    59,     5,   205,     7,     8,     9,
      59,    58,    12,    62,    13,   188,    20,     6,    91,    19,
      20,    21,    39,    40,    41,    22,    23,    24,    17,    60,
      30,    31,    32,    33,    34,    35,    25,   110,   111,    37,
      38,    63,    42,    60,    54,    55,    56,    57,    65,    66,
      61,    59,    52,    43,    44,    45,    46,    47,    13,   138,
      48,    11,    63,    53,    18,    43,    44,    45,    46,    47,
      61,   144,    53,    57,    64,    53,    61,   150,   151,    61,
      13,    43,    44,    45,    46,    47,    61,    60,    62,    48,
     169,    53,    54,    55,    56,    57,    63,    62,    26,   172,
      53,    54,    55,    56,    57,   184,    28,    15,    29,    61,
      16,    62,    49,    28,    53,   194,    16,    55,    62,    51,
      55,    26,   201,    59,   116,    74,   167,    53,   152,    -1,
     102,   194
};

/* YYSTOS[STATE-NUM] -- The symbol kind of the accessing symbol of
   state STATE-NUM.  */
static const yytype_int8 yystos[] =
{
       0,     3,     5,     7,     8,     9,    12,    19,    20,    21,
      30,    31,    32,    33,    34,    35,    42,    52,    68,    75,
      76,    77,    78,    79,    80,     4,    25,     6,    17,    25,
       6,    25,    53,   106,    10,    13,   106,    37,    38,   105,
      43,    44,    45,    46,    47,    53,    64,    71,    90,    91,
      96,   106,   107,    21,     0,    58,    13,   106,   106,   106,
     106,   106,   106,    20,    60,    61,    48,    59,    13,    63,
      96,   106,    61,    61,    61,    11,    18,    88,    53,    94,
      95,   107,    57,    64,   106,   107,   107,    90,    99,   106,
     107,    13,    81,    83,   107,    82,   107,    82,    61,    87,
      89,    90,    59,    88,    60,    62,    63,    62,    48,    27,
      28,    59,    88,    97,    98,   106,    59,    62,    22,    23,
      24,    84,    59,    62,    62,    54,    55,    56,    57,    85,
      86,    26,    39,    40,    41,    60,    65,    66,    92,    95,
      86,   107,   107,   107,    28,   106,   106,    15,   101,    27,
      28,    59,    88,    48,    53,    83,    61,   107,    59,    62,
      87,    86,    90,    93,    86,    62,   106,    29,   100,    16,
      49,    72,    28,    97,    97,   101,    53,    55,    86,   100,
      89,    90,   102,   103,    16,    51,    69,    70,    97,   100,
      62,     8,    14,   104,    59,    73,    90,    55,   100,   102,
      50,    59,    74,    87,    90,    26,    87
};

/* YYR1[RULE-NUM] -- Symbol kind of the left-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr1[] =
{
       0,    67,    68,    68,    68,    68,    69,    69,    70,    71,
      71,    71,    71,    71,    72,    72,    72,    73,    73,    74,
      74,    75,    75,    75,    75,    75,    76,    76,    76,    76,
      76,    77,    78,    79,    79,    79,    79,    79,    79,    80,
      80,    80,    80,    80,    81,    81,    82,    82,    83,    84,
      84,    84,    85,    85,    86,    86,    86,    86,    87,    88,
      88,    89,    89,    90,    90,    90,    90,    90,    91,    91,
      91,    91,    92,    92,    92,    92,    92,    92,    93,    93,
      94,    94,    95,    95,    96,    96,    97,    97,    97,    98,
      98,    98,    98,    99,    99,    99,    99,   100,   100,   101,
     101,   102,   103,   103,   104,   104,   104,   105,   105,   106,
     107
};

/* YYR2[RULE-NUM] -- Number of symbols on the right-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr2[] =
{
       0,     2,     2,     1,     1,     1,     1,     0,     2,     1,
       1,     1,     1,     1,     0,     3,     4,     1,     3,     2,
       3,     1,     1,     1,     1,     1,     1,     1,     1,     2,
       1,     2,     4,     6,     3,     2,     6,     4,     6,     7,
       4,     5,     8,     7,     1,     3,     1,     3,     2,     1,
       4,     1,     1,     3,     1,     1,     1,     1,     3,     0,
       2,     1,     3,     3,     1,     4,     6,     4,     1,     3,
       3,     5,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     3,     3,     4,     1,     1,     1,     3,     2,     1,
       3,     4,     5,     1,     3,     4,     5,     0,     2,     3,
       0,     2,     1,     3,     1,     1,     0,     1,     1,     1,
       1
};


enum { YYENOMEM = -2 };

#define yyerrok         (yyerrstatus = 0)
#define yyclearin       (yychar = YYEMPTY)

#define YYACCEPT        goto yyacceptlab
#define YYABORT         goto yyabortlab
#define YYERROR         goto yyerrorlab
#define YYNOMEM         goto yyexhaustedlab


#define YYRECOVERING()  (!!yyerrstatus)

#define YYBACKUP(Token, Value)                                    \
  do                                                              \
    if (yychar == YYEMPTY)                                        \
      {                                                           \
        yychar = (Token);                                         \
        yylval = (Value);                                         \
        YYPOPSTACK (yylen);                                       \
        yystate = *yyssp;                                         \
        goto yybackup;                                            \
      }                                                           \
    else                                                          \
      {                                                           \
        yyerror (&yylloc, YY_("syntax error: cannot back up")); \
        YYERROR;                                                  \
      }                                                           \
  while (0)

/* Backward compatibility with an undocumented macro.
   Use YYerror or YYUNDEF. */
#define YYERRCODE YYUNDEF

/* YYLLOC_DEFAULT -- Set CURRENT to span from RHS[1] to RHS[N].
   If N is 0, then set CURRENT to the empty location which ends
   the previous symbol: RHS[0] (always defined).  */

#ifndef YYLLOC_DEFAULT
# define YYLLOC_DEFAULT(Current, Rhs, N)                                \
    do                                                                  \
      if (N)                                                            \
        {                                                               \
          (Current).first_line   = YYRHSLOC (Rhs, 1).first_line;        \
          (Current).first_column = YYRHSLOC (Rhs, 1).first_column;      \
          (Current).last_line    = YYRHSLOC (Rhs, N).last_line;         \
          (Current).last_column  = YYRHSLOC (Rhs, N).last_column;       \
        }                                                               \
      else                                                              \
        {                                                               \
          (Current).first_line   = (Current).last_line   =              \
            YYRHSLOC (Rhs, 0).last_line;                                \
          (Current).first_column = (Current).last_column =              \
            YYRHSLOC (Rhs, 0).last_column;                              \
        }                                                               \
    while (0)
#endif

#define YYRHSLOC(Rhs, K) ((Rhs)[K])


/* Enable debugging if requested.  */
#if YYDEBUG

# ifndef YYFPRINTF
#  include <stdio.h> /* INFRINGES ON USER NAME SPACE */
#  define YYFPRINTF fprintf
# endif

# define YYDPRINTF(Args)                        \
do {                                            \
  if (yydebug)                                  \
    YYFPRINTF Args;                             \
} while (0)


/* YYLOCATION_PRINT -- Print the location on the stream.
   This macro was not mandated originally: define only if we know
   we won't break user code: when these are the locations we know.  */

# ifndef YYLOCATION_PRINT

#  if defined YY_LOCATION_PRINT

   /* Temporary convenience wrapper in case some people defined the
      undocumented and private YY_LOCATION_PRINT macros.  */
#   define YYLOCATION_PRINT(File, Loc)  YY_LOCATION_PRINT(File, *(Loc))

#  elif defined YYLTYPE_IS_TRIVIAL && YYLTYPE_IS_TRIVIAL

/* Print *YYLOCP on YYO.  Private, do not rely on its existence. */

YY_ATTRIBUTE_UNUSED
static int
yy_location_print_ (FILE *yyo, YYLTYPE const * const yylocp)
{
  int res = 0;
  int end_col = 0 != yylocp->last_column ? yylocp->last_column - 1 : 0;
  if (0 <= yylocp->first_line)
    {
      res += YYFPRINTF (yyo, "%d", yylocp->first_line);
      if (0 <= yylocp->first_column)
        res += YYFPRINTF (yyo, ".%d", yylocp->first_column);
    }
  if (0 <= yylocp->last_line)
    {
      if (yylocp->first_line < yylocp->last_line)
        {
          res += YYFPRINTF (yyo, "-%d", yylocp->last_line);
          if (0 <= end_col)
            res += YYFPRINTF (yyo, ".%d", end_col);
        }
      else if (0 <= end_col && yylocp->first_column < end_col)
        res += YYFPRINTF (yyo, "-%d", end_col);
    }
  return res;
}

#   define YYLOCATION_PRINT  yy_location_print_

    /* Temporary convenience wrapper in case some people defined the
       undocumented and private YY_LOCATION_PRINT macros.  */
#   define YY_LOCATION_PRINT(File, Loc)  YYLOCATION_PRINT(File, &(Loc))

#  else

#   define YYLOCATION_PRINT(File, Loc) ((void) 0)
    /* Temporary convenience wrapper in case some people defined the
       undocumented and private YY_LOCATION_PRINT macros.  */
#   define YY_LOCATION_PRINT  YYLOCATION_PRINT

#  endif
# endif /* !defined YYLOCATION_PRINT */


# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)                    \
do {                                                                      \
  if (yydebug)                                                            \
    {                                                                     \
      YYFPRINTF (stderr, "%s ", Title);                                   \
      yy_symbol_print (stderr,                                            \
                  Kind, Value, Location); \
      YYFPRINTF (stderr, "\n");                                           \
    }                                                                     \
} while (0)


/*-----------------------------------.
| Print this symbol's value on YYO.  |
`-----------------------------------*/

static void
yy_symbol_value_print (FILE *yyo,
                       yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep, YYLTYPE const * const yylocationp)
{
  FILE *yyoutput = yyo;
  YY_USE (yyoutput);
  YY_USE (yylocationp);
  if (!yyvaluep)
    return;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}


/*---------------------------.
| Print this symbol on YYO.  |
`---------------------------*/

static void
yy_symbol_print (FILE *yyo,
                 yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep, YYLTYPE const * const yylocationp)
{
  YYFPRINTF (yyo, "%s %s (",
             yykind < YYNTOKENS ? "token" : "nterm", yysymbol_name (yykind));

  YYLOCATION_PRINT (yyo, yylocationp);
  YYFPRINTF (yyo, ": ");
  yy_symbol_value_print (yyo, yykind, yyvaluep, yylocationp);
  YYFPRINTF (yyo, ")");
}

/*------------------------------------------------------------------.
| yy_stack_print -- Print the state stack from its BOTTOM up to its |
| TOP (included).                                                   |
`------------------------------------------------------------------*/

static void
yy_stack_print (yy_state_t *yybottom, yy_state_t *yytop)
{
  YYFPRINTF (stderr, "Stack now");
  for (; yybottom <= yytop; yybottom++)
    {
      int yybot = *yybottom;
      YYFPRINTF (stderr, " %d", yybot);
    }
  YYFPRINTF (stderr, "\n");
}

# define YY_STACK_PRINT(Bottom, Top)                            \
do {                                                            \
  if (yydebug)                                                  \
    yy_stack_print ((Bottom), (Top));                           \
} while (0)


/*------------------------------------------------.
| Report that the YYRULE is going to be reduced.  |
`------------------------------------------------*/

static void
yy_reduce_print (yy_state_t *yyssp, YYSTYPE *yyvsp, YYLTYPE *yylsp,
                 int yyrule)
{
  int yylno = yyrline[yyrule];
  int yynrhs = yyr2[yyrule];
  int yyi;
  YYFPRINTF (stderr, "Reducing stack by rule %d (line %d):\n",
             yyrule - 1, yylno);
  /* The symbols being reduced.  */
  for (yyi = 0; yyi < yynrhs; yyi++)
    {
      YYFPRINTF (stderr, "   $%d = ", yyi + 1);
      yy_symbol_print (stderr,
                       YY_ACCESSING_SYMBOL (+yyssp[yyi + 1 - yynrhs]),
                       &yyvsp[(yyi + 1) - (yynrhs)],
                       &(yylsp[(yyi + 1) - (yynrhs)]));
      YYFPRINTF (stderr, "\n");
    }
}

# define YY_REDUCE_PRINT(Rule)          \
do {                                    \
  if (yydebug)                          \
    yy_reduce_print (yyssp, yyvsp, yylsp, Rule); \
} while (0)

/* Nonzero means print parse trace.  It is left uninitialized so that
   multiple parsers can coexist.  */
int yydebug;
#else /* !YYDEBUG */
# define YYDPRINTF(Args) ((void) 0)
# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)
# define YY_STACK_PRINT(Bottom, Top)
# define YY_REDUCE_PRINT(Rule)
#endif /* !YYDEBUG */


/* YYINITDEPTH -- initial size of the parser's stacks.  */
#ifndef YYINITDEPTH
# define YYINITDEPTH 200
#endif

/* YYMAXDEPTH -- maximum size the stacks can grow to (effective only
   if the built-in stack extension method is used).

   Do not make this value too large; the results are undefined if
   YYSTACK_ALLOC_MAXIMUM < YYSTACK_BYTES (YYMAXDEPTH)
   evaluated with infinite-precision integer arithmetic.  */

#ifndef YYMAXDEPTH
# define YYMAXDEPTH 10000
#endif


/* Context of a parse error.  */
typedef struct
{
  yy_state_t *yyssp;
  yysymbol_kind_t yytoken;
  YYLTYPE *yylloc;
} yypcontext_t;

/* Put in YYARG at most YYARGN of the expected tokens given the
   current YYCTX, and return the number of tokens stored in YYARG.  If
   YYARG is null, return the number of expected tokens (guaranteed to
   be less than YYNTOKENS).  Return YYENOMEM on memory exhaustion.
   Return 0 if there are more than YYARGN expected tokens, yet fill
   YYARG up to YYARGN. */
static int
yypcontext_expected_tokens (const yypcontext_t *yyctx,
                            yysymbol_kind_t yyarg[], int yyargn)
{
  /* Actual size of YYARG. */
  int yycount = 0;
  int yyn = yypact[+*yyctx->yyssp];
  if (!yypact_value_is_default (yyn))
    {
      /* Start YYX at -YYN if negative to avoid negative indexes in
         YYCHECK.  In other words, skip the first -YYN actions for
         this state because they are default actions.  */
      int yyxbegin = yyn < 0 ? -yyn : 0;
      /* Stay within bounds of both yycheck and yytname.  */
      int yychecklim = YYLAST - yyn + 1;
      int yyxend = yychecklim < YYNTOKENS ? yychecklim : YYNTOKENS;
      int yyx;
      for (yyx = yyxbegin; yyx < yyxend; ++yyx)
        if (yycheck[yyx + yyn] == yyx && yyx != YYSYMBOL_YYerror
            && !yytable_value_is_error (yytable[yyx + yyn]))
          {
            if (!yyarg)
              ++yycount;
            else if (yycount == yyargn)
              return 0;
            else
              yyarg[yycount++] = YY_CAST (yysymbol_kind_t, yyx);
          }
    }
  if (yyarg && yycount == 0 && 0 < yyargn)
    yyarg[0] = YYSYMBOL_YYEMPTY;
  return yycount;
}




#ifndef yystrlen
# if defined __GLIBC__ && defined _STRING_H
#  define yystrlen(S) (YY_CAST (YYPTRDIFF_T, strlen (S)))
# else
/* Return the length of YYSTR.  */
static YYPTRDIFF_T
yystrlen (const char *yystr)
{
  YYPTRDIFF_T yylen;
  for (yylen = 0; yystr[yylen]; yylen++)
    continue;
  return yylen;
}
# endif
#endif

#ifndef yystpcpy
# if defined __GLIBC__ && defined _STRING_H && defined _GNU_SOURCE
#  define yystpcpy stpcpy
# else
/* Copy YYSRC to YYDEST, returning the address of the terminating '\0' in
   YYDEST.  */
static char *
yystpcpy (char *yydest, const char *yysrc)
{
  char *yyd = yydest;
  const char *yys = yysrc;

  while ((*yyd++ = *yys++) != '\0')
    continue;

  return yyd - 1;
}
# endif
#endif

#ifndef yytnamerr
/* Copy to YYRES the contents of YYSTR after stripping away unnecessary
   quotes and backslashes, so that it's suitable for yyerror.  The
   heuristic is that double-quoting is unnecessary unless the string
   contains an apostrophe, a comma, or backslash (other than
   backslash-backslash).  YYSTR is taken from yytname.  If YYRES is
   null, do not copy; instead, return the length of what the result
   would have been.  */
static YYPTRDIFF_T
yytnamerr (char *yyres, const char *yystr)
{
  if (*yystr == '"')
    {
      YYPTRDIFF_T yyn = 0;
      char const *yyp = yystr;
      for (;;)
        switch (*++yyp)
          {
          case '\'':
          case ',':
            goto do_not_strip_quotes;

          case '\\':
            if (*++yyp != '\\')
              goto do_not_strip_quotes;
            else
              goto append;

          append:
          default:
            if (yyres)
              yyres[yyn] = *yyp;
            yyn++;
            break;

          case '"':
            if (yyres)
              yyres[yyn] = '\0';
            return yyn;
          }
    do_not_strip_quotes: ;
    }

  if (yyres)
    return yystpcpy (yyres, yystr) - yyres;
  else
    return yystrlen (yystr);
}
#endif


static int
yy_syntax_error_arguments (const yypcontext_t *yyctx,
                           yysymbol_kind_t yyarg[], int yyargn)
{
  /* Actual size of YYARG. */
  int yycount = 0;
  /* There are many possibilities here to consider:
     - If this state is a consistent state with a default action, then
       the only way this function was invoked is if the default action
       is an error action.  In that case, don't check for expected
       tokens because there are none.
     - The only way there can be no lookahead present (in yychar) is if
       this state is a consistent state with a default action.  Thus,
       detecting the absence of a lookahead is sufficient to determine
       that there is no unexpected or expected token to report.  In that
       case, just report a simple "syntax error".
     - Don't assume there isn't a lookahead just because this state is a
       consistent state with a default action.  There might have been a
       previous inconsistent state, consistent state with a non-default
       action, or user semantic action that manipulated yychar.
     - Of course, the expected token list depends on states to have
       correct lookahead information, and it depends on the parser not
       to perform extra reductions after fetching a lookahead from the
       scanner and before detecting a syntax error.  Thus, state merging
       (from LALR or IELR) and default reductions corrupt the expected
       token list.  However, the list is correct for canonical LR with
       one exception: it will still contain any token that will not be
       accepted due to an error action in a later state.
  */
  if (yyctx->yytoken != YYSYMBOL_YYEMPTY)
    {
      int yyn;
      if (yyarg)
        yyarg[yycount] = yyctx->yytoken;
      ++yycount;
      yyn = yypcontext_expected_tokens (yyctx,
                                        yyarg ? yyarg + 1 : yyarg, yyargn - 1);
      if (yyn == YYENOMEM)
        return YYENOMEM;
      else
        yycount += yyn;
    }
  return yycount;
}

/* Copy into *YYMSG, which is of size *YYMSG_ALLOC, an error message
   about the unexpected token YYTOKEN for the state stack whose top is
   YYSSP.

   Return 0 if *YYMSG was successfully written.  Return -1 if *YYMSG is
   not large enough to hold the message.  In that case, also set
   *YYMSG_ALLOC to the required number of bytes.  Return YYENOMEM if the
   required number of bytes is too large to store.  */
static int
yysyntax_error (YYPTRDIFF_T *yymsg_alloc, char **yymsg,
                const yypcontext_t *yyctx)
{
  enum { YYARGS_MAX = 5 };
  /* Internationalized format string. */
  const char *yyformat = YY_NULLPTR;
  /* Arguments of yyformat: reported tokens (one for the "unexpected",
     one per "expected"). */
  yysymbol_kind_t yyarg[YYARGS_MAX];
  /* Cumulated lengths of YYARG.  */
  YYPTRDIFF_T yysize = 0;

  /* Actual size of YYARG. */
  int yycount = yy_syntax_error_arguments (yyctx, yyarg, YYARGS_MAX);
  if (yycount == YYENOMEM)
    return YYENOMEM;

  switch (yycount)
    {
#define YYCASE_(N, S)                       \
      case N:                               \
        yyformat = S;                       \
        break
    default: /* Avoid compiler warnings. */
      YYCASE_(0, YY_("syntax error"));
      YYCASE_(1, YY_("syntax error, unexpected %s"));
      YYCASE_(2, YY_("syntax error, unexpected %s, expecting %s"));
      YYCASE_(3, YY_("syntax error, unexpected %s, expecting %s or %s"));
      YYCASE_(4, YY_("syntax error, unexpected %s, expecting %s or %s or %s"));
      YYCASE_(5, YY_("syntax error, unexpected %s, expecting %s or %s or %s or %s"));
#undef YYCASE_
    }

  /* Compute error message size.  Don't count the "%s"s, but reserve
     room for the terminator.  */
  yysize = yystrlen (yyformat) - 2 * yycount + 1;
  {
    int yyi;
    for (yyi = 0; yyi < yycount; ++yyi)
      {
        YYPTRDIFF_T yysize1
          = yysize + yytnamerr (YY_NULLPTR, yytname[yyarg[yyi]]);
        if (yysize <= yysize1 && yysize1 <= YYSTACK_ALLOC_MAXIMUM)
          yysize = yysize1;
        else
          return YYENOMEM;
      }
  }

  if (*yymsg_alloc < yysize)
    {
      *yymsg_alloc = 2 * yysize;
      if (! (yysize <= *yymsg_alloc
             && *yymsg_alloc <= YYSTACK_ALLOC_MAXIMUM))
        *yymsg_alloc = YYSTACK_ALLOC_MAXIMUM;
      return -1;
    }

  /* Avoid sprintf, as that infringes on the user's name space.
     Don't have undefined behavior even if the translation
     produced a string with the wrong number of "%s"s.  */
  {
    char *yyp = *yymsg;
    int yyi = 0;
    while ((*yyp = *yyformat) != '\0')
      if (*yyp == '%' && yyformat[1] == 's' && yyi < yycount)
        {
          yyp += yytnamerr (yyp, yytname[yyarg[yyi++]]);
          yyformat += 2;
        }
      else
        {
          ++yyp;
          ++yyformat;
        }
  }
  return 0;
}


/*-----------------------------------------------.
| Release the memory associated to this symbol.  |
`-----------------------------------------------*/

static void
yydestruct (const char *yymsg,
            yysymbol_kind_t yykind, YYSTYPE *yyvaluep, YYLTYPE *yylocationp)
{
  YY_USE (yyvaluep);
  YY_USE (yylocationp);
  if (!yymsg)
    yymsg = "Deleting";
  YY_SYMBOL_PRINT (yymsg, yykind, yyvaluep, yylocationp);

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}






/*----------.
| yyparse.  |
`----------*/

int
yyparse (void)
{
/* Lookahead token kind.  */
int yychar;


/* The semantic value of the lookahead symbol.  */
/* Default value used for initialization, for pacifying older GCCs
   or non-GCC compilers.  */
YY_INITIAL_VALUE (static YYSTYPE yyval_default;)
YYSTYPE yylval YY_INITIAL_VALUE (= yyval_default);

/* Location data for the lookahead symbol.  */
static YYLTYPE yyloc_default
# if defined YYLTYPE_IS_TRIVIAL && YYLTYPE_IS_TRIVIAL
  = { 1, 1, 1, 1 }
# endif
;
YYLTYPE yylloc = yyloc_default;

    /* Number of syntax errors so far.  */
    int yynerrs = 0;

    yy_state_fast_t yystate = 0;
    /* Number of tokens to shift before error messages enabled.  */
    int yyerrstatus = 0;

    /* Refer to the stacks through separate pointers, to allow yyoverflow
       to reallocate them elsewhere.  */

    /* Their size.  */
    YYPTRDIFF_T yystacksize = YYINITDEPTH;

    /* The state stack: array, bottom, top.  */
    yy_state_t yyssa[YYINITDEPTH];
    yy_state_t *yyss = yyssa;
    yy_state_t *yyssp = yyss;

    /* The semantic value stack: array, bottom, top.  */
    YYSTYPE yyvsa[YYINITDEPTH];
    YYSTYPE *yyvs = yyvsa;
    YYSTYPE *yyvsp = yyvs;

    /* The location stack: array, bottom, top.  */
    YYLTYPE yylsa[YYINITDEPTH];
    YYLTYPE *yyls = yylsa;
    YYLTYPE *yylsp = yyls;

  int yyn;
  /* The return value of yyparse.  */
  int yyresult;
  /* Lookahead symbol kind.  */
  yysymbol_kind_t yytoken = YYSYMBOL_YYEMPTY;
  /* The variables used to return semantic value and location from the
     action routines.  */
  YYSTYPE yyval;
  YYLTYPE yyloc;

  /* The locations where the error started and ended.  */
  YYLTYPE yyerror_range[3];

  /* Buffer for error messages, and its allocated size.  */
  char yymsgbuf[128];
  char *yymsg = yymsgbuf;
  YYPTRDIFF_T yymsg_alloc = sizeof yymsgbuf;

#define YYPOPSTACK(N)   (yyvsp -= (N), yyssp -= (N), yylsp -= (N))

  /* The number of symbols on the RHS of the reduced rule.
     Keep to zero when no symbol should be popped.  */
  int yylen = 0;

  YYDPRINTF ((stderr, "Starting parse\n"));

  yychar = YYEMPTY; /* Cause a token to be read.  */

  yylsp[0] = yylloc;
  goto yysetstate;


/*------------------------------------------------------------.
| yynewstate -- push a new state, which is found in yystate.  |
`------------------------------------------------------------*/
yynewstate:
  /* In all cases, when you get here, the value and location stacks
     have just been pushed.  So pushing a state here evens the stacks.  */
  yyssp++;


/*--------------------------------------------------------------------.
| yysetstate -- set current state (the top of the stack) to yystate.  |
`--------------------------------------------------------------------*/
yysetstate:
  YYDPRINTF ((stderr, "Entering state %d\n", yystate));
  YY_ASSERT (0 <= yystate && yystate < YYNSTATES);
  YY_IGNORE_USELESS_CAST_BEGIN
  *yyssp = YY_CAST (yy_state_t, yystate);
  YY_IGNORE_USELESS_CAST_END
  YY_STACK_PRINT (yyss, yyssp);

  if (yyss + yystacksize - 1 <= yyssp)
#if !defined yyoverflow && !defined YYSTACK_RELOCATE
    YYNOMEM;
#else
    {
      /* Get the current used size of the three stacks, in elements.  */
      YYPTRDIFF_T yysize = yyssp - yyss + 1;

# if defined yyoverflow
      {
        /* Give user a chance to reallocate the stack.  Use copies of
           these so that the &'s don't force the real ones into
           memory.  */
        yy_state_t *yyss1 = yyss;
        YYSTYPE *yyvs1 = yyvs;
        YYLTYPE *yyls1 = yyls;

        /* Each stack pointer address is followed by the size of the
           data in use in that stack, in bytes.  This used to be a
           conditional around just the two extra args, but that might
           be undefined if yyoverflow is a macro.  */
        yyoverflow (YY_("memory exhausted"),
                    &yyss1, yysize * YYSIZEOF (*yyssp),
                    &yyvs1, yysize * YYSIZEOF (*yyvsp),
                    &yyls1, yysize * YYSIZEOF (*yylsp),
                    &yystacksize);
        yyss = yyss1;
        yyvs = yyvs1;
        yyls = yyls1;
      }
# else /* defined YYSTACK_RELOCATE */
      /* Extend the stack our own way.  */
      if (YYMAXDEPTH <= yystacksize)
        YYNOMEM;
      yystacksize *= 2;
      if (YYMAXDEPTH < yystacksize)
        yystacksize = YYMAXDEPTH;

      {
        yy_state_t *yyss1 = yyss;
        union yyalloc *yyptr =
          YY_CAST (union yyalloc *,
                   YYSTACK_ALLOC (YY_CAST (YYSIZE_T, YYSTACK_BYTES (yystacksize))));
        if (! yyptr)
          YYNOMEM;
        YYSTACK_RELOCATE (yyss_alloc, yyss);
        YYSTACK_RELOCATE (yyvs_alloc, yyvs);
        YYSTACK_RELOCATE (yyls_alloc, yyls);
#  undef YYSTACK_RELOCATE
        if (yyss1 != yyssa)
          YYSTACK_FREE (yyss1);
      }
# endif

      yyssp = yyss + yysize - 1;
      yyvsp = yyvs + yysize - 1;
      yylsp = yyls + yysize - 1;

      YY_IGNORE_USELESS_CAST_BEGIN
      YYDPRINTF ((stderr, "Stack size increased to %ld\n",
                  YY_CAST (long, yystacksize)));
      YY_IGNORE_USELESS_CAST_END

      if (yyss + yystacksize - 1 <= yyssp)
        YYABORT;
    }
#endif /* !defined yyoverflow && !defined YYSTACK_RELOCATE */


  if (yystate == YYFINAL)
    YYACCEPT;

  goto yybackup;


/*-----------.
| yybackup.  |
`-----------*/
yybackup:
  /* Do appropriate processing given the current state.  Read a
     lookahead token if we need one and don't already have one.  */

  /* First try to decide what to do without reference to lookahead token.  */
  yyn = yypact[yystate];
  if (yypact_value_is_default (yyn))
    goto yydefault;

  /* Not known => get a lookahead token if don't already have one.  */

  /* YYCHAR is either empty, or end-of-input, or a valid lookahead.  */
  if (yychar == YYEMPTY)
    {
      YYDPRINTF ((stderr, "Reading a token\n"));
      yychar = yylex (&yylval, &yylloc);
    }

  if (yychar <= YYEOF)
    {
      yychar = YYEOF;
      yytoken = YYSYMBOL_YYEOF;
      YYDPRINTF ((stderr, "Now at end of input.\n"));
    }
  else if (yychar == YYerror)
    {
      /* The scanner already issued an error message, process directly
         to error recovery.  But do not keep the error token as
         lookahead, it is too special and may lead us to an endless
         loop in error recovery. */
      yychar = YYUNDEF;
      yytoken = YYSYMBOL_YYerror;
      yyerror_range[1] = yylloc;
      goto yyerrlab1;
    }
  else
    {
      yytoken = YYTRANSLATE (yychar);
      YY_SYMBOL_PRINT ("Next token is", yytoken, &yylval, &yylloc);
    }

  /* If the proper action on seeing token YYTOKEN is to reduce or to
     detect an error, take that action.  */
  yyn += yytoken;
  if (yyn < 0 || YYLAST < yyn || yycheck[yyn] != yytoken)
    goto yydefault;
  yyn = yytable[yyn];
  if (yyn <= 0)
    {
      if (yytable_value_is_error (yyn))
        goto yyerrlab;
      yyn = -yyn;
      goto yyreduce;
    }

  /* Count tokens shifted since error; after three, turn off error
     status.  */
  if (yyerrstatus)
    yyerrstatus--;

  /* Shift the lookahead token.  */
  YY_SYMBOL_PRINT ("Shifting", yytoken, &yylval, &yylloc);
  yystate = yyn;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END
  *++yylsp = yylloc;

  /* Discard the shifted token.  */
  yychar = YYEMPTY;
  goto yynewstate;


/*-----------------------------------------------------------.
| yydefault -- do the default action for the current state.  |
`-----------------------------------------------------------*/
yydefault:
  yyn = yydefact[yystate];
  if (yyn == 0)
    goto yyerrlab;
  goto yyreduce;


/*-----------------------------.
| yyreduce -- do a reduction.  |
`-----------------------------*/
yyreduce:
  /* yyn is the number of a rule to reduce with.  */
  yylen = yyr2[yyn];

  /* If YYLEN is nonzero, implement the default value of the action:
     '$$ = $1'.

     Otherwise, the following line sets YYVAL to garbage.
     This behavior is undocumented and Bison
     users should not rely upon it.  Assigning to YYVAL
     unconditionally makes the parser a bit smaller, and it avoids a
     GCC warning that YYVAL may be used uninitialized.  */
  yyval = yyvsp[1-yylen];

  /* Default location. */
  YYLLOC_DEFAULT (yyloc, (yylsp - yylen), yylen);
  yyerror_range[1] = yyloc;
  YY_REDUCE_PRINT (yyn);
  switch (yyn)
    {
  case 2: /* start: stmt ';'  */
#line 71 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        parse_tree = (yyvsp[-1].sv_node);
        YYACCEPT;
    }
#line 1729 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 3: /* start: HELP  */
#line 76 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        parse_tree = std::make_shared<Help>();
        YYACCEPT;
    }
#line 1738 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 4: /* start: EXIT  */
#line 81 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        parse_tree = nullptr;
        YYACCEPT;
    }
#line 1747 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 5: /* start: T_EOF  */
#line 86 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        parse_tree = nullptr;
        YYACCEPT;
    }
#line 1756 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 7: /* limit_clause_opt: %empty  */
#line 95 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_limit) = nullptr;
    }
#line 1764 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 8: /* limit_clause: LIMIT VALUE_INT  */
#line 102 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_limit) = std::make_shared<ast::LimitClause>((yyvsp[0].sv_int));
    }
#line 1772 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 9: /* agg_type: SUM  */
#line 109 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_aggType) = AggType::SUM;
    }
#line 1780 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 10: /* agg_type: COUNT  */
#line 113 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_aggType) = AggType::COUNT;
    }
#line 1788 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 11: /* agg_type: MIN  */
#line 117 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_aggType) = AggType::MIN;
    }
#line 1796 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 12: /* agg_type: MAX  */
#line 121 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_aggType) = AggType::MAX;
    }
#line 1804 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 13: /* agg_type: AVG  */
#line 125 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_aggType) = AggType::AVG;
    }
#line 1812 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 14: /* opt_group_clause: %empty  */
#line 131 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
                  { /* ignore*/ }
#line 1818 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 15: /* opt_group_clause: GROUP BY group_col_list  */
#line 134 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
       (yyval.sv_groupBy) =  std::make_shared<GroupBy>((yyvsp[0].sv_cols));
    }
#line 1826 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 16: /* opt_group_clause: GROUP BY group_col_list having_clause  */
#line 139 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_groupBy) = std::make_shared<GroupBy>((yyvsp[-1].sv_cols), (yyvsp[0].sv_conds));
    }
#line 1834 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 17: /* group_col_list: col  */
#line 146 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cols) = std::vector<std::shared_ptr<Col>>{(yyvsp[0].sv_col)};
    }
#line 1842 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 18: /* group_col_list: group_col_list ',' col  */
#line 150 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cols).push_back((yyvsp[0].sv_col));
    }
#line 1850 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 19: /* having_clause: HAVING condition  */
#line 157 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_conds) = std::vector<std::shared_ptr<BinaryExpr>>{(yyvsp[0].sv_cond)};
    }
#line 1858 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 20: /* having_clause: having_clause AND condition  */
#line 162 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_conds).push_back((yyvsp[0].sv_cond));
    }
#line 1866 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 26: /* txnStmt: TXN_BEGIN  */
#line 177 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<TxnBegin>();
    }
#line 1874 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 27: /* txnStmt: TXN_COMMIT  */
#line 181 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<TxnCommit>();
    }
#line 1882 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 28: /* txnStmt: TXN_ABORT  */
#line 185 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<TxnAbort>();
    }
#line 1890 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 29: /* txnStmt: CREATE STATIC_CHECKPOINT  */
#line 189 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<StaticCheckpoint>();
    }
#line 1898 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 30: /* txnStmt: TXN_ROLLBACK  */
#line 193 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<TxnRollback>();
    }
#line 1906 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 31: /* dbStmt: SHOW TABLES  */
#line 200 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<ShowTables>();
    }
#line 1914 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 32: /* setStmt: SET set_knob_type '=' VALUE_BOOL  */
#line 207 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<SetStmt>((yyvsp[-2].sv_setKnobType), (yyvsp[0].sv_bool));
    }
#line 1922 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 33: /* ddl: CREATE TABLE tbName '(' fieldList ')'  */
#line 214 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<CreateTable>((yyvsp[-3].sv_str), (yyvsp[-1].sv_fields));
    }
#line 1930 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 34: /* ddl: DROP TABLE tbName  */
#line 218 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<DropTable>((yyvsp[0].sv_str));
    }
#line 1938 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 35: /* ddl: DESC tbName  */
#line 222 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<DescTable>((yyvsp[0].sv_str));
    }
#line 1946 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 36: /* ddl: CREATE INDEX tbName '(' colNameList ')'  */
#line 226 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<CreateIndex>((yyvsp[-3].sv_str), (yyvsp[-1].sv_strs));
    }
#line 1954 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 37: /* ddl: SHOW INDEX FROM tbName  */
#line 230 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<ShowIndex>((yyvsp[0].sv_str));
    }
#line 1962 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 38: /* ddl: DROP INDEX tbName '(' colNameList ')'  */
#line 234 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<DropIndex>((yyvsp[-3].sv_str), (yyvsp[-1].sv_strs));
    }
#line 1970 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 39: /* dml: INSERT INTO tbName VALUES '(' valueList ')'  */
#line 241 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<InsertStmt>((yyvsp[-4].sv_str), (yyvsp[-1].sv_vals));
    }
#line 1978 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 40: /* dml: DELETE FROM tbName optWhereClause  */
#line 245 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<DeleteStmt>((yyvsp[-1].sv_str), (yyvsp[0].sv_conds));
    }
#line 1986 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 41: /* dml: UPDATE tbName SET setClauses optWhereClause  */
#line 249 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<UpdateStmt>((yyvsp[-3].sv_str), (yyvsp[-1].sv_set_clauses), (yyvsp[0].sv_conds));
    }
#line 1994 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 42: /* dml: SELECT selector FROM tableList optWhereClause opt_order_clause opt_group_clause limit_clause_opt  */
#line 253 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<SelectStmt>(
            std::move((yyvsp[-6].sv_cols)),
            std::move((yyvsp[-4].sv_strs)),
            current_jointree,
            std::move((yyvsp[-3].sv_conds)),
            std::move((yyvsp[-2].orderby_clause_ptr)),
            std::move((yyvsp[-1].sv_groupBy)),
            std::move((yyvsp[0].sv_limit))
        );
    }
#line 2010 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 43: /* dml: EXPLAIN SELECT selector FROM from_clause optWhereClause opt_order_clause  */
#line 265 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        auto select_ast = std::make_shared<SelectStmt>((yyvsp[-4].sv_cols), (yyvsp[-2].sv_tab_refs), current_jointree, (yyvsp[-1].sv_conds), (yyvsp[0].orderby_clause_ptr)); 
        select_ast->is_explain_ = true;
        (yyval.sv_node) = select_ast;
    }
#line 2020 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 44: /* fieldList: field  */
#line 274 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_fields) = std::vector<std::shared_ptr<Field>>{(yyvsp[0].sv_field)};
    }
#line 2028 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 45: /* fieldList: fieldList ',' field  */
#line 278 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_fields).push_back((yyvsp[0].sv_field));
    }
#line 2036 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 46: /* colNameList: colName  */
#line 285 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_strs) = std::vector<std::string>{(yyvsp[0].sv_str)};
    }
#line 2044 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 47: /* colNameList: colNameList ',' colName  */
#line 289 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_strs).push_back((yyvsp[0].sv_str));
    }
#line 2052 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 48: /* field: colName type  */
#line 296 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_field) = std::make_shared<ColDef>((yyvsp[-1].sv_str), (yyvsp[0].sv_type_len));
    }
#line 2060 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 49: /* type: INT  */
#line 303 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_type_len) = std::make_shared<TypeLen>(SV_TYPE_INT, sizeof(int));
    }
#line 2068 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 50: /* type: CHAR '(' VALUE_INT ')'  */
#line 307 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_type_len) = std::make_shared<TypeLen>(SV_TYPE_STRING, (yyvsp[-1].sv_int));
    }
#line 2076 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 51: /* type: FLOAT  */
#line 311 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_type_len) = std::make_shared<TypeLen>(SV_TYPE_FLOAT, sizeof(float));
    }
#line 2084 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 52: /* valueList: value  */
#line 318 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_vals) = std::vector<std::shared_ptr<Value>>{(yyvsp[0].sv_val)};
    }
#line 2092 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 53: /* valueList: valueList ',' value  */
#line 322 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_vals).push_back((yyvsp[0].sv_val));
    }
#line 2100 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 54: /* value: VALUE_INT  */
#line 329 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_val) = std::make_shared<IntLit>((yyvsp[0].sv_int));
    }
#line 2108 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 55: /* value: VALUE_FLOAT  */
#line 333 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_val) = std::make_shared<FloatLit>((yyvsp[0].sv_float));
    }
#line 2116 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 56: /* value: VALUE_STRING  */
#line 337 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_val) = std::make_shared<StringLit>((yyvsp[0].sv_str));
    }
#line 2124 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 57: /* value: VALUE_BOOL  */
#line 341 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_val) = std::make_shared<BoolLit>((yyvsp[0].sv_bool));
    }
#line 2132 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 58: /* condition: col op expr  */
#line 348 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cond) = std::make_shared<BinaryExpr>((yyvsp[-2].sv_col), (yyvsp[-1].sv_comp_op), (yyvsp[0].sv_expr));
    }
#line 2140 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 59: /* optWhereClause: %empty  */
#line 354 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
                      { /* ignore*/ }
#line 2146 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 60: /* optWhereClause: WHERE whereClause  */
#line 356 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_conds) = (yyvsp[0].sv_conds);
    }
#line 2154 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 61: /* whereClause: condition  */
#line 363 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_conds) = std::vector<std::shared_ptr<BinaryExpr>>{(yyvsp[0].sv_cond)};
    }
#line 2162 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 62: /* whereClause: whereClause AND condition  */
#line 367 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_conds).push_back((yyvsp[0].sv_cond));
    }
#line 2170 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 63: /* col: tbName '.' colName  */
#line 374 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_col) = std::make_shared<Col>((yyvsp[-2].sv_str), (yyvsp[0].sv_str));
    }
#line 2178 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 64: /* col: colName  */
#line 378 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_col) = std::make_shared<Col>("", (yyvsp[0].sv_str));
    }
#line 2186 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 65: /* col: agg_type '(' colName ')'  */
#line 382 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_col) = std::make_shared<Col>("", (yyvsp[-1].sv_str));
        (yyval.sv_col)->is_agg = true;
        (yyval.sv_col)->agg_type = (yyvsp[-3].sv_aggType);
    }
#line 2196 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 66: /* col: agg_type '(' tbName '.' colName ')'  */
#line 388 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_col) = std::make_shared<Col>((yyvsp[-3].sv_str), (yyvsp[-1].sv_str));
        (yyval.sv_col)->is_agg = true;
        (yyval.sv_col)->agg_type = (yyvsp[-5].sv_aggType);
    }
#line 2206 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 67: /* col: agg_type '(' '*' ')'  */
#line 394 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_col) = std::make_shared<Col>("", "*");
        (yyval.sv_col)->is_agg = true;
        (yyval.sv_col)->agg_type = ast::AggType::COUNT_ALL;
    }
#line 2216 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 68: /* colList: col  */
#line 403 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cols) = std::vector<std::shared_ptr<Col>>{(yyvsp[0].sv_col)};
    }
#line 2224 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 69: /* colList: colList ',' col  */
#line 407 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cols).push_back((yyvsp[0].sv_col));
    }
#line 2232 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 70: /* colList: col AS colName  */
#line 411 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyvsp[-2].sv_col)->alias = (yyvsp[0].sv_str);
        (yyval.sv_cols) = std::vector<std::shared_ptr<Col>>{(yyvsp[-2].sv_col)};
    }
#line 2241 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 71: /* colList: colList ',' col AS colName  */
#line 416 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyvsp[-2].sv_col)->alias = (yyvsp[0].sv_str);
        (yyval.sv_cols).push_back((yyvsp[-2].sv_col));
    }
#line 2250 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 72: /* op: '='  */
#line 424 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_EQ;
    }
#line 2258 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 73: /* op: '<'  */
#line 428 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_LT;
    }
#line 2266 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 74: /* op: '>'  */
#line 432 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_GT;
    }
#line 2274 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 75: /* op: NEQ  */
#line 436 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_NE;
    }
#line 2282 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 76: /* op: LEQ  */
#line 440 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_LE;
    }
#line 2290 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 77: /* op: GEQ  */
#line 444 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_GE;
    }
#line 2298 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 78: /* expr: value  */
#line 451 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_expr) = std::static_pointer_cast<Expr>((yyvsp[0].sv_val));
    }
#line 2306 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 79: /* expr: col  */
#line 455 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_expr) = std::static_pointer_cast<Expr>((yyvsp[0].sv_col));
        (yyval.sv_expr)->is_agg = (yyvsp[0].sv_col)->is_agg;
    }
#line 2315 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 80: /* setClauses: setClause  */
#line 463 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_set_clauses) = std::vector<std::shared_ptr<SetClause>>{(yyvsp[0].sv_set_clause)};
    }
#line 2323 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 81: /* setClauses: setClauses ',' setClause  */
#line 467 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_set_clauses).push_back((yyvsp[0].sv_set_clause));
    }
#line 2331 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 82: /* setClause: colName '=' value  */
#line 474 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_set_clause) = std::make_shared<SetClause>((yyvsp[-2].sv_str), (yyvsp[0].sv_val), false);
    }
#line 2339 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 83: /* setClause: colName '=' colName value  */
#line 479 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_set_clause) = std::make_shared<SetClause>((yyvsp[-3].sv_str), (yyvsp[0].sv_val), true);
    }
#line 2347 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 84: /* selector: '*'  */
#line 486 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cols) = std::vector<std::shared_ptr<Col>>();
    }
#line 2355 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 85: /* selector: colList  */
#line 490 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cols) = (yyvsp[0].sv_cols);
    }
#line 2363 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 86: /* table_ref: tbName  */
#line 497 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_tab_ref) = std::make_shared<TabRef>((yyvsp[0].sv_str), "");
    }
#line 2371 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 87: /* table_ref: tbName AS IDENTIFIER  */
#line 501 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_tab_ref) = std::make_shared<TabRef>((yyvsp[-2].sv_str), (yyvsp[0].sv_str));
    }
#line 2379 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 88: /* table_ref: tbName IDENTIFIER  */
#line 505 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_tab_ref) = std::make_shared<TabRef>((yyvsp[-1].sv_str), (yyvsp[0].sv_str));
    }
#line 2387 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 89: /* from_clause: table_ref  */
#line 512 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_tab_refs) = { (yyvsp[0].sv_tab_ref) };
        current_jointree.clear();
    }
#line 2396 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 90: /* from_clause: from_clause ',' table_ref  */
#line 517 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        // This is a CROSS JOIN
        (yyval.sv_tab_refs) = std::move((yyvsp[-2].sv_tab_refs));
        auto join = std::make_shared<JoinExpr>((yyval.sv_tab_refs).back()->get_name(), (yyvsp[0].sv_tab_ref)->get_name(), std::vector<std::shared_ptr<BinaryExpr>>(), INNER_JOIN);
        (yyval.sv_tab_refs).push_back((yyvsp[0].sv_tab_ref));
        current_jointree.push_back(join);
    }
#line 2408 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 91: /* from_clause: from_clause JOIN table_ref opt_on_clause  */
#line 525 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_tab_refs) = std::move((yyvsp[-3].sv_tab_refs));
        auto join = std::make_shared<JoinExpr>((yyval.sv_tab_refs).back()->get_name(), (yyvsp[-1].sv_tab_ref)->get_name(), (yyvsp[0].sv_conds), INNER_JOIN);
        (yyval.sv_tab_refs).push_back((yyvsp[-1].sv_tab_ref));
        current_jointree.push_back(join);
    }
#line 2419 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 92: /* from_clause: from_clause SEMI JOIN table_ref opt_on_clause  */
#line 532 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_tab_refs) = std::move((yyvsp[-4].sv_tab_refs));
        auto join = std::make_shared<JoinExpr>((yyval.sv_tab_refs).back()->get_name(), (yyvsp[-1].sv_tab_ref)->get_name(), (yyvsp[0].sv_conds), SEMI_JOIN);
        (yyval.sv_tab_refs).push_back((yyvsp[-1].sv_tab_ref));
        current_jointree.push_back(join);
    }
#line 2430 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 93: /* tableList: tbName  */
#line 542 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_strs) = std::vector<std::string>{(yyvsp[0].sv_str)};
        current_jointree.clear();
    }
#line 2439 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 94: /* tableList: tableList ',' tbName  */
#line 547 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_strs) = std::move((yyvsp[-2].sv_strs));
        auto join = std::make_shared<JoinExpr>((yyval.sv_strs).back(), (yyvsp[0].sv_str), std::vector<std::shared_ptr<BinaryExpr> >(), INNER_JOIN);
        (yyval.sv_strs).push_back((yyvsp[0].sv_str));
        current_jointree.push_back(join);
    }
#line 2450 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 95: /* tableList: tableList JOIN tbName opt_on_clause  */
#line 554 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_strs) = std::move((yyvsp[-3].sv_strs));
        auto join = std::make_shared<JoinExpr>((yyval.sv_strs).back(), (yyvsp[-1].sv_str), (yyvsp[0].sv_conds), INNER_JOIN);
        (yyval.sv_strs).push_back((yyvsp[-1].sv_str));
        current_jointree.push_back(join);
    }
#line 2461 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 96: /* tableList: tableList SEMI JOIN tbName opt_on_clause  */
#line 561 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_strs) = std::move((yyvsp[-4].sv_strs));
        auto join = std::make_shared<JoinExpr>((yyval.sv_strs).back(), (yyvsp[-1].sv_str), (yyvsp[0].sv_conds), SEMI_JOIN);
        (yyval.sv_strs).push_back((yyvsp[-1].sv_str));
        current_jointree.push_back(join);
    }
#line 2472 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 97: /* opt_on_clause: %empty  */
#line 571 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
        { /* ignore*/ }
#line 2478 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 98: /* opt_on_clause: ON whereClause  */
#line 573 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.sv_conds) = (yyvsp[0].sv_conds);
    }
#line 2486 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 99: /* opt_order_clause: ORDER BY order_item_list  */
#line 580 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    { 
        (yyval.orderby_clause_ptr) = std::make_shared<OrderBy>(std::move(*(yyvsp[0].orderby_item_vec_ptr))); 
    }
#line 2494 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 100: /* opt_order_clause: %empty  */
#line 584 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    { 
        /* ignore*/ 
        (yyval.orderby_clause_ptr) = nullptr;
    }
#line 2503 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 101: /* order_single_item: col opt_asc_desc  */
#line 592 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    { 
        (yyval.orderby_item_ptr) = std::make_shared<OrderByItem>((yyvsp[-1].sv_col), (yyvsp[0].sv_orderby_dir));
    }
#line 2511 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 102: /* order_item_list: order_single_item  */
#line 599 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyval.orderby_item_vec_ptr) = std::make_shared<std::vector<std::shared_ptr<OrderByItem>>>(
            std::vector<std::shared_ptr<OrderByItem>>{ (yyvsp[0].orderby_item_ptr) }
        ); 
    }
#line 2521 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 103: /* order_item_list: order_item_list ',' order_single_item  */
#line 605 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
    {
        (yyvsp[-2].orderby_item_vec_ptr)->push_back((yyvsp[0].orderby_item_ptr)); 
        (yyval.orderby_item_vec_ptr) = (yyvsp[-2].orderby_item_vec_ptr);
    }
#line 2530 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 104: /* opt_asc_desc: ASC  */
#line 619 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
                 { (yyval.sv_orderby_dir) = OrderBy_ASC;     }
#line 2536 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 105: /* opt_asc_desc: DESC  */
#line 620 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
                 { (yyval.sv_orderby_dir) = OrderBy_DESC;    }
#line 2542 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 106: /* opt_asc_desc: %empty  */
#line 621 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
            { (yyval.sv_orderby_dir) = OrderBy_DEFAULT; }
#line 2548 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 107: /* set_knob_type: ENABLE_NESTLOOP  */
#line 625 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
                    { (yyval.sv_setKnobType) = EnableNestLoop; }
#line 2554 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;

  case 108: /* set_knob_type: ENABLE_SORTMERGE  */
#line 626 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"
                         { (yyval.sv_setKnobType) = EnableSortMerge; }
#line 2560 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"
    break;


#line 2564 "/home/birliigant/new_t9/db2025/src/parser/yacc.tab.cpp"

      default: break;
    }
  /* User semantic actions sometimes alter yychar, and that requires
     that yytoken be updated with the new translation.  We take the
     approach of translating immediately before every use of yytoken.
     One alternative is translating here after every semantic action,
     but that translation would be missed if the semantic action invokes
     YYABORT, YYACCEPT, or YYERROR immediately after altering yychar or
     if it invokes YYBACKUP.  In the case of YYABORT or YYACCEPT, an
     incorrect destructor might then be invoked immediately.  In the
     case of YYERROR or YYBACKUP, subsequent parser actions might lead
     to an incorrect destructor call or verbose syntax error message
     before the lookahead is translated.  */
  YY_SYMBOL_PRINT ("-> $$ =", YY_CAST (yysymbol_kind_t, yyr1[yyn]), &yyval, &yyloc);

  YYPOPSTACK (yylen);
  yylen = 0;

  *++yyvsp = yyval;
  *++yylsp = yyloc;

  /* Now 'shift' the result of the reduction.  Determine what state
     that goes to, based on the state we popped back to and the rule
     number reduced by.  */
  {
    const int yylhs = yyr1[yyn] - YYNTOKENS;
    const int yyi = yypgoto[yylhs] + *yyssp;
    yystate = (0 <= yyi && yyi <= YYLAST && yycheck[yyi] == *yyssp
               ? yytable[yyi]
               : yydefgoto[yylhs]);
  }

  goto yynewstate;


/*--------------------------------------.
| yyerrlab -- here on detecting error.  |
`--------------------------------------*/
yyerrlab:
  /* Make sure we have latest lookahead translation.  See comments at
     user semantic actions for why this is necessary.  */
  yytoken = yychar == YYEMPTY ? YYSYMBOL_YYEMPTY : YYTRANSLATE (yychar);
  /* If not already recovering from an error, report this error.  */
  if (!yyerrstatus)
    {
      ++yynerrs;
      {
        yypcontext_t yyctx
          = {yyssp, yytoken, &yylloc};
        char const *yymsgp = YY_("syntax error");
        int yysyntax_error_status;
        yysyntax_error_status = yysyntax_error (&yymsg_alloc, &yymsg, &yyctx);
        if (yysyntax_error_status == 0)
          yymsgp = yymsg;
        else if (yysyntax_error_status == -1)
          {
            if (yymsg != yymsgbuf)
              YYSTACK_FREE (yymsg);
            yymsg = YY_CAST (char *,
                             YYSTACK_ALLOC (YY_CAST (YYSIZE_T, yymsg_alloc)));
            if (yymsg)
              {
                yysyntax_error_status
                  = yysyntax_error (&yymsg_alloc, &yymsg, &yyctx);
                yymsgp = yymsg;
              }
            else
              {
                yymsg = yymsgbuf;
                yymsg_alloc = sizeof yymsgbuf;
                yysyntax_error_status = YYENOMEM;
              }
          }
        yyerror (&yylloc, yymsgp);
        if (yysyntax_error_status == YYENOMEM)
          YYNOMEM;
      }
    }

  yyerror_range[1] = yylloc;
  if (yyerrstatus == 3)
    {
      /* If just tried and failed to reuse lookahead token after an
         error, discard it.  */

      if (yychar <= YYEOF)
        {
          /* Return failure if at end of input.  */
          if (yychar == YYEOF)
            YYABORT;
        }
      else
        {
          yydestruct ("Error: discarding",
                      yytoken, &yylval, &yylloc);
          yychar = YYEMPTY;
        }
    }

  /* Else will try to reuse lookahead token after shifting the error
     token.  */
  goto yyerrlab1;


/*---------------------------------------------------.
| yyerrorlab -- error raised explicitly by YYERROR.  |
`---------------------------------------------------*/
yyerrorlab:
  /* Pacify compilers when the user code never invokes YYERROR and the
     label yyerrorlab therefore never appears in user code.  */
  if (0)
    YYERROR;
  ++yynerrs;

  /* Do not reclaim the symbols of the rule whose action triggered
     this YYERROR.  */
  YYPOPSTACK (yylen);
  yylen = 0;
  YY_STACK_PRINT (yyss, yyssp);
  yystate = *yyssp;
  goto yyerrlab1;


/*-------------------------------------------------------------.
| yyerrlab1 -- common code for both syntax error and YYERROR.  |
`-------------------------------------------------------------*/
yyerrlab1:
  yyerrstatus = 3;      /* Each real token shifted decrements this.  */

  /* Pop stack until we find a state that shifts the error token.  */
  for (;;)
    {
      yyn = yypact[yystate];
      if (!yypact_value_is_default (yyn))
        {
          yyn += YYSYMBOL_YYerror;
          if (0 <= yyn && yyn <= YYLAST && yycheck[yyn] == YYSYMBOL_YYerror)
            {
              yyn = yytable[yyn];
              if (0 < yyn)
                break;
            }
        }

      /* Pop the current state because it cannot handle the error token.  */
      if (yyssp == yyss)
        YYABORT;

      yyerror_range[1] = *yylsp;
      yydestruct ("Error: popping",
                  YY_ACCESSING_SYMBOL (yystate), yyvsp, yylsp);
      YYPOPSTACK (1);
      yystate = *yyssp;
      YY_STACK_PRINT (yyss, yyssp);
    }

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END

  yyerror_range[2] = yylloc;
  ++yylsp;
  YYLLOC_DEFAULT (*yylsp, yyerror_range, 2);

  /* Shift the error token.  */
  YY_SYMBOL_PRINT ("Shifting", YY_ACCESSING_SYMBOL (yyn), yyvsp, yylsp);

  yystate = yyn;
  goto yynewstate;


/*-------------------------------------.
| yyacceptlab -- YYACCEPT comes here.  |
`-------------------------------------*/
yyacceptlab:
  yyresult = 0;
  goto yyreturnlab;


/*-----------------------------------.
| yyabortlab -- YYABORT comes here.  |
`-----------------------------------*/
yyabortlab:
  yyresult = 1;
  goto yyreturnlab;


/*-----------------------------------------------------------.
| yyexhaustedlab -- YYNOMEM (memory exhaustion) comes here.  |
`-----------------------------------------------------------*/
yyexhaustedlab:
  yyerror (&yylloc, YY_("memory exhausted"));
  yyresult = 2;
  goto yyreturnlab;


/*----------------------------------------------------------.
| yyreturnlab -- parsing is finished, clean up and return.  |
`----------------------------------------------------------*/
yyreturnlab:
  if (yychar != YYEMPTY)
    {
      /* Make sure we have latest lookahead translation.  See comments at
         user semantic actions for why this is necessary.  */
      yytoken = YYTRANSLATE (yychar);
      yydestruct ("Cleanup: discarding lookahead",
                  yytoken, &yylval, &yylloc);
    }
  /* Do not reclaim the symbols of the rule whose action triggered
     this YYABORT or YYACCEPT.  */
  YYPOPSTACK (yylen);
  YY_STACK_PRINT (yyss, yyssp);
  while (yyssp != yyss)
    {
      yydestruct ("Cleanup: popping",
                  YY_ACCESSING_SYMBOL (+*yyssp), yyvsp, yylsp);
      YYPOPSTACK (1);
    }
#ifndef yyoverflow
  if (yyss != yyssa)
    YYSTACK_FREE (yyss);
#endif
  if (yymsg != yymsgbuf)
    YYSTACK_FREE (yymsg);
  return yyresult;
}

#line 632 "/home/birliigant/new_t9/db2025/src/parser/yacc.y"

