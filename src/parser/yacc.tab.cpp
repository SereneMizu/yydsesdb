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
#line 1 "/home/birliigant/db-4/db2025/src/parser/yacc.y"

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

#line 88 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"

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
  YYSYMBOL_WHERE = 17,                     /* WHERE  */
  YYSYMBOL_UPDATE = 18,                    /* UPDATE  */
  YYSYMBOL_SET = 19,                       /* SET  */
  YYSYMBOL_SELECT = 20,                    /* SELECT  */
  YYSYMBOL_INT = 21,                       /* INT  */
  YYSYMBOL_CHAR = 22,                      /* CHAR  */
  YYSYMBOL_FLOAT = 23,                     /* FLOAT  */
  YYSYMBOL_INDEX = 24,                     /* INDEX  */
  YYSYMBOL_AND = 25,                       /* AND  */
  YYSYMBOL_SEMI = 26,                      /* SEMI  */
  YYSYMBOL_JOIN = 27,                      /* JOIN  */
  YYSYMBOL_ON = 28,                        /* ON  */
  YYSYMBOL_EXIT = 29,                      /* EXIT  */
  YYSYMBOL_HELP = 30,                      /* HELP  */
  YYSYMBOL_TXN_BEGIN = 31,                 /* TXN_BEGIN  */
  YYSYMBOL_TXN_COMMIT = 32,                /* TXN_COMMIT  */
  YYSYMBOL_TXN_ABORT = 33,                 /* TXN_ABORT  */
  YYSYMBOL_TXN_ROLLBACK = 34,              /* TXN_ROLLBACK  */
  YYSYMBOL_ORDER_BY = 35,                  /* ORDER_BY  */
  YYSYMBOL_ENABLE_NESTLOOP = 36,           /* ENABLE_NESTLOOP  */
  YYSYMBOL_ENABLE_SORTMERGE = 37,          /* ENABLE_SORTMERGE  */
  YYSYMBOL_LEQ = 38,                       /* LEQ  */
  YYSYMBOL_NEQ = 39,                       /* NEQ  */
  YYSYMBOL_GEQ = 40,                       /* GEQ  */
  YYSYMBOL_T_EOF = 41,                     /* T_EOF  */
  YYSYMBOL_AVG = 42,                       /* AVG  */
  YYSYMBOL_SUM = 43,                       /* SUM  */
  YYSYMBOL_COUNT = 44,                     /* COUNT  */
  YYSYMBOL_MAX = 45,                       /* MAX  */
  YYSYMBOL_MIN = 46,                       /* MIN  */
  YYSYMBOL_AS = 47,                        /* AS  */
  YYSYMBOL_GROUP = 48,                     /* GROUP  */
  YYSYMBOL_HAVING = 49,                    /* HAVING  */
  YYSYMBOL_LIMIT = 50,                     /* LIMIT  */
  YYSYMBOL_IDENTIFIER = 51,                /* IDENTIFIER  */
  YYSYMBOL_VALUE_STRING = 52,              /* VALUE_STRING  */
  YYSYMBOL_VALUE_INT = 53,                 /* VALUE_INT  */
  YYSYMBOL_VALUE_FLOAT = 54,               /* VALUE_FLOAT  */
  YYSYMBOL_VALUE_BOOL = 55,                /* VALUE_BOOL  */
  YYSYMBOL_56_ = 56,                       /* ';'  */
  YYSYMBOL_57_ = 57,                       /* ','  */
  YYSYMBOL_58_ = 58,                       /* '='  */
  YYSYMBOL_59_ = 59,                       /* '('  */
  YYSYMBOL_60_ = 60,                       /* ')'  */
  YYSYMBOL_61_ = 61,                       /* '.'  */
  YYSYMBOL_62_ = 62,                       /* '*'  */
  YYSYMBOL_63_ = 63,                       /* '<'  */
  YYSYMBOL_64_ = 64,                       /* '>'  */
  YYSYMBOL_YYACCEPT = 65,                  /* $accept  */
  YYSYMBOL_start = 66,                     /* start  */
  YYSYMBOL_limit_clause_opt = 67,          /* limit_clause_opt  */
  YYSYMBOL_limit_clause = 68,              /* limit_clause  */
  YYSYMBOL_agg_type = 69,                  /* agg_type  */
  YYSYMBOL_opt_group_clause = 70,          /* opt_group_clause  */
  YYSYMBOL_group_col_list = 71,            /* group_col_list  */
  YYSYMBOL_having_clause = 72,             /* having_clause  */
  YYSYMBOL_stmt = 73,                      /* stmt  */
  YYSYMBOL_txnStmt = 74,                   /* txnStmt  */
  YYSYMBOL_dbStmt = 75,                    /* dbStmt  */
  YYSYMBOL_setStmt = 76,                   /* setStmt  */
  YYSYMBOL_ddl = 77,                       /* ddl  */
  YYSYMBOL_dml = 78,                       /* dml  */
  YYSYMBOL_fieldList = 79,                 /* fieldList  */
  YYSYMBOL_colNameList = 80,               /* colNameList  */
  YYSYMBOL_field = 81,                     /* field  */
  YYSYMBOL_type = 82,                      /* type  */
  YYSYMBOL_valueList = 83,                 /* valueList  */
  YYSYMBOL_value = 84,                     /* value  */
  YYSYMBOL_condition = 85,                 /* condition  */
  YYSYMBOL_optWhereClause = 86,            /* optWhereClause  */
  YYSYMBOL_whereClause = 87,               /* whereClause  */
  YYSYMBOL_col = 88,                       /* col  */
  YYSYMBOL_colList = 89,                   /* colList  */
  YYSYMBOL_op = 90,                        /* op  */
  YYSYMBOL_expr = 91,                      /* expr  */
  YYSYMBOL_setClauses = 92,                /* setClauses  */
  YYSYMBOL_setClause = 93,                 /* setClause  */
  YYSYMBOL_selector = 94,                  /* selector  */
  YYSYMBOL_tableList = 95,                 /* tableList  */
  YYSYMBOL_opt_on_clause = 96,             /* opt_on_clause  */
  YYSYMBOL_opt_order_clause = 97,          /* opt_order_clause  */
  YYSYMBOL_order_single_item = 98,         /* order_single_item  */
  YYSYMBOL_order_item_list = 99,           /* order_item_list  */
  YYSYMBOL_opt_asc_desc = 100,             /* opt_asc_desc  */
  YYSYMBOL_set_knob_type = 101,            /* set_knob_type  */
  YYSYMBOL_tbName = 102,                   /* tbName  */
  YYSYMBOL_colName = 103                   /* colName  */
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
#define YYFINAL  51
/* YYLAST -- Last index in YYTABLE.  */
#define YYLAST   168

/* YYNTOKENS -- Number of terminals.  */
#define YYNTOKENS  65
/* YYNNTS -- Number of nonterminals.  */
#define YYNNTS  39
/* YYNRULES -- Number of rules.  */
#define YYNRULES  100
/* YYNSTATES -- Number of states.  */
#define YYNSTATES  183

/* YYMAXUTOK -- Last valid token kind.  */
#define YYMAXUTOK   310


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
      59,    60,    62,     2,    57,     2,    61,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,    56,
      63,    58,    64,     2,     2,     2,     2,     2,     2,     2,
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
      55
};

#if YYDEBUG
/* YYRLINE[YYN] -- Source line where rule number YYN was defined.  */
static const yytype_int16 yyrline[] =
{
       0,    68,    68,    73,    78,    83,    91,    93,    99,   106,
     110,   114,   118,   122,   129,   131,   136,   143,   147,   154,
     159,   166,   167,   168,   169,   170,   174,   178,   182,   186,
     193,   200,   207,   211,   215,   219,   223,   227,   234,   238,
     242,   246,   261,   265,   272,   276,   283,   290,   294,   298,
     305,   309,   316,   320,   324,   328,   335,   342,   343,   350,
     354,   361,   365,   369,   375,   381,   390,   394,   398,   403,
     411,   415,   419,   423,   427,   431,   438,   442,   450,   454,
     461,   468,   472,   479,   484,   491,   498,   509,   510,   525,
     530,   537,   544,   550,   565,   566,   567,   571,   572,   575,
     577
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
  "FROM", "ASC", "ORDER", "BY", "WHERE", "UPDATE", "SET", "SELECT", "INT",
  "CHAR", "FLOAT", "INDEX", "AND", "SEMI", "JOIN", "ON", "EXIT", "HELP",
  "TXN_BEGIN", "TXN_COMMIT", "TXN_ABORT", "TXN_ROLLBACK", "ORDER_BY",
  "ENABLE_NESTLOOP", "ENABLE_SORTMERGE", "LEQ", "NEQ", "GEQ", "T_EOF",
  "AVG", "SUM", "COUNT", "MAX", "MIN", "AS", "GROUP", "HAVING", "LIMIT",
  "IDENTIFIER", "VALUE_STRING", "VALUE_INT", "VALUE_FLOAT", "VALUE_BOOL",
  "';'", "','", "'='", "'('", "')'", "'.'", "'*'", "'<'", "'>'", "$accept",
  "start", "limit_clause_opt", "limit_clause", "agg_type",
  "opt_group_clause", "group_col_list", "having_clause", "stmt", "txnStmt",
  "dbStmt", "setStmt", "ddl", "dml", "fieldList", "colNameList", "field",
  "type", "valueList", "value", "condition", "optWhereClause",
  "whereClause", "col", "colList", "op", "expr", "setClauses", "setClause",
  "selector", "tableList", "opt_on_clause", "opt_order_clause",
  "order_single_item", "order_item_list", "opt_asc_desc", "set_knob_type",
  "tbName", "colName", YY_NULLPTR
};

static const char *
yysymbol_name (yysymbol_kind_t yysymbol)
{
  return yytname[yysymbol];
}
#endif

#define YYPACT_NINF (-121)

#define yypact_value_is_default(Yyn) \
  ((Yyn) == YYPACT_NINF)

#define YYTABLE_NINF (-100)

#define yytable_value_is_error(Yyn) \
  0

/* YYPACT[STATE-NUM] -- Index in YYTABLE of the portion describing
   STATE-NUM.  */
static const yytype_int16 yypact[] =
{
      60,     3,     4,     7,   -16,    42,    27,   -16,   -19,    54,
    -121,  -121,  -121,  -121,  -121,  -121,  -121,    53,     1,  -121,
    -121,  -121,  -121,  -121,  -121,    45,   -16,   -16,   -16,   -16,
    -121,  -121,   -16,   -16,    47,  -121,  -121,     6,  -121,  -121,
    -121,  -121,  -121,     9,  -121,    12,    34,    26,    74,    56,
    -121,  -121,  -121,   -16,    29,    36,  -121,    61,   112,   113,
      78,    76,   -14,    78,    31,   -16,    78,  -121,    78,    78,
      78,    79,    31,  -121,  -121,   -12,  -121,    81,  -121,    80,
      84,    83,  -121,    94,    -6,  -121,  -121,   -38,  -121,    85,
     -21,  -121,    58,    59,  -121,   117,    46,    78,  -121,    59,
    -121,    78,  -121,    78,   119,   -16,   -16,   132,    78,  -121,
    -121,    89,  -121,  -121,    78,  -121,  -121,  -121,  -121,  -121,
    -121,    62,  -121,    31,  -121,  -121,  -121,  -121,  -121,  -121,
      82,  -121,  -121,    90,  -121,   -16,   121,  -121,   135,   104,
    -121,   100,  -121,    59,  -121,  -121,  -121,  -121,  -121,  -121,
     121,    31,  -121,    31,   139,   106,    97,  -121,  -121,   117,
      30,  -121,   101,    31,   107,  -121,  -121,  -121,  -121,  -121,
    -121,    31,   -15,  -121,  -121,  -121,    31,    31,   134,  -121,
    -121,    31,  -121
};

/* YYDEFACT[STATE-NUM] -- Default reduction number in state STATE-NUM.
   Performed when YYTABLE does not specify something else to do.  Zero
   means the default is an error.  */
static const yytype_int8 yydefact[] =
{
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       4,     3,    26,    27,    28,    29,     5,     0,     0,    24,
      21,    25,    22,    23,    30,     0,     0,     0,     0,     0,
      99,    34,     0,     0,     0,    97,    98,     0,    13,     9,
      10,    12,    11,   100,    81,     0,    66,    82,     0,     0,
      62,     1,     2,     0,     0,     0,    33,     0,     0,    57,
       0,     0,     0,     0,     0,     0,     0,    36,     0,     0,
       0,     0,     0,    39,   100,    57,    78,     0,    31,     0,
       0,     0,    68,    67,    57,    83,    61,     0,    42,     0,
       0,    44,     0,     0,    59,    58,     0,     0,    40,     0,
      65,     0,    63,     0,     0,     0,     0,    90,     0,    32,
      47,     0,    49,    46,     0,    35,    37,    54,    52,    53,
      55,     0,    50,     0,    74,    73,    75,    70,    71,    72,
       0,    79,    80,     0,    69,     0,    87,    84,     0,    14,
      43,     0,    45,     0,    38,    60,    76,    77,    56,    64,
      87,     0,    85,     0,     0,     7,     0,    51,    86,    88,
      96,    92,    89,     0,     0,    41,     6,    48,    95,    94,
      91,     0,    15,    17,     8,    93,     0,     0,    16,    19,
      18,     0,    20
};

/* YYPGOTO[NTERM-NUM].  */
static const yytype_int8 yypgoto[] =
{
    -121,  -121,  -121,  -121,  -121,  -121,  -121,  -121,  -121,  -121,
    -121,  -121,  -121,  -121,  -121,    91,    55,  -121,  -121,   -97,
    -120,   -43,    13,    -9,  -121,  -121,  -121,  -121,    68,  -121,
    -121,    16,  -121,    -4,  -121,  -121,  -121,    -3,   -54
};

/* YYDEFGOTO[NTERM-NUM].  */
static const yytype_uint8 yydefgoto[] =
{
       0,    17,   165,   166,    45,   155,   172,   178,    18,    19,
      20,    21,    22,    23,    87,    90,    88,   113,   121,   122,
      94,    73,    95,    96,    47,   130,   148,    75,    76,    48,
      84,   152,   139,   161,   162,   170,    37,    49,    50
};

/* YYTABLE[YYPACT[STATE-NUM]] -- What to do in state STATE-NUM.  If
   positive, shift that token.  If negative, reduce the rule whose
   number is the opposite.  If YYTABLE_NINF, syntax error.  */
static const yytype_int16 yytable[] =
{
      46,    31,   132,   145,    34,    72,    77,    24,    81,    82,
      26,    72,    86,    28,    89,    91,    91,    35,    36,   108,
     104,   105,   109,    54,    55,    56,    57,    25,    27,    58,
      59,    29,    98,   146,   176,    30,   114,    43,   168,   115,
      33,   107,   177,    77,   169,    97,   157,   133,    79,   134,
      67,   106,    32,    51,    89,    83,   179,    52,    53,    80,
     142,   182,    85,     1,    61,     2,    60,     3,     4,     5,
     -99,    62,     6,    38,    39,    40,    41,    42,     7,     8,
       9,    63,    43,    64,   124,   125,   126,    65,    68,    10,
      11,    12,    13,    14,    15,    69,    38,    39,    40,    41,
      42,    16,   136,   137,   127,    43,   110,   111,   112,   128,
     129,   117,   118,   119,   120,   114,    44,    66,   116,   143,
      70,   147,   144,    71,    38,    39,    40,    41,    42,    74,
      72,    78,   150,    43,   117,   118,   119,   120,    93,    99,
     100,   103,   123,   102,   160,   101,   135,   138,   141,   151,
     149,   153,   154,   156,   173,   163,   164,   167,   171,   181,
     174,    92,   160,   140,   159,   131,   158,   175,   180
};

static const yytype_uint8 yycheck[] =
{
       9,     4,    99,   123,     7,    17,    60,     4,    62,    63,
       6,    17,    66,     6,    68,    69,    70,    36,    37,    57,
      26,    27,    60,    26,    27,    28,    29,    24,    24,    32,
      33,    24,    75,   130,    49,    51,    57,    51,     8,    60,
      13,    84,    57,    97,    14,    57,   143,   101,    62,   103,
      53,    57,    10,     0,   108,    64,   176,    56,    13,    62,
     114,   181,    65,     3,    58,     5,    19,     7,     8,     9,
      61,    59,    12,    42,    43,    44,    45,    46,    18,    19,
      20,    47,    51,    57,    38,    39,    40,    13,    59,    29,
      30,    31,    32,    33,    34,    59,    42,    43,    44,    45,
      46,    41,   105,   106,    58,    51,    21,    22,    23,    63,
      64,    52,    53,    54,    55,    57,    62,    61,    60,    57,
      59,   130,    60,    11,    42,    43,    44,    45,    46,    51,
      17,    55,   135,    51,    52,    53,    54,    55,    59,    58,
      60,    47,    25,    60,   153,    61,    27,    15,    59,    28,
      60,    16,    48,    53,   163,    16,    50,    60,    57,    25,
      53,    70,   171,   108,   151,    97,   150,   171,   177
};

/* YYSTOS[STATE-NUM] -- The symbol kind of the accessing symbol of
   state STATE-NUM.  */
static const yytype_int8 yystos[] =
{
       0,     3,     5,     7,     8,     9,    12,    18,    19,    20,
      29,    30,    31,    32,    33,    34,    41,    66,    73,    74,
      75,    76,    77,    78,     4,    24,     6,    24,     6,    24,
      51,   102,    10,    13,   102,    36,    37,   101,    42,    43,
      44,    45,    46,    51,    62,    69,    88,    89,    94,   102,
     103,     0,    56,    13,   102,   102,   102,   102,   102,   102,
      19,    58,    59,    47,    57,    13,    61,   102,    59,    59,
      59,    11,    17,    86,    51,    92,    93,   103,    55,    62,
     102,   103,   103,    88,    95,   102,   103,    79,    81,   103,
      80,   103,    80,    59,    85,    87,    88,    57,    86,    58,
      60,    61,    60,    47,    26,    27,    57,    86,    57,    60,
      21,    22,    23,    82,    57,    60,    60,    52,    53,    54,
      55,    83,    84,    25,    38,    39,    40,    58,    63,    64,
      90,    93,    84,   103,   103,    27,   102,   102,    15,    97,
      81,    59,   103,    57,    60,    85,    84,    88,    91,    60,
     102,    28,    96,    16,    48,    70,    53,    84,    96,    87,
      88,    98,    99,    16,    50,    67,    68,    60,     8,    14,
     100,    57,    71,    88,    53,    98,    49,    57,    72,    85,
      88,    25,    85
};

/* YYR1[RULE-NUM] -- Symbol kind of the left-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr1[] =
{
       0,    65,    66,    66,    66,    66,    67,    67,    68,    69,
      69,    69,    69,    69,    70,    70,    70,    71,    71,    72,
      72,    73,    73,    73,    73,    73,    74,    74,    74,    74,
      75,    76,    77,    77,    77,    77,    77,    77,    78,    78,
      78,    78,    79,    79,    80,    80,    81,    82,    82,    82,
      83,    83,    84,    84,    84,    84,    85,    86,    86,    87,
      87,    88,    88,    88,    88,    88,    89,    89,    89,    89,
      90,    90,    90,    90,    90,    90,    91,    91,    92,    92,
      93,    94,    94,    95,    95,    95,    95,    96,    96,    97,
      97,    98,    99,    99,   100,   100,   100,   101,   101,   102,
     103
};

/* YYR2[RULE-NUM] -- Number of symbols on the right-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr2[] =
{
       0,     2,     2,     1,     1,     1,     1,     0,     2,     1,
       1,     1,     1,     1,     0,     3,     4,     1,     3,     2,
       3,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       2,     4,     6,     3,     2,     6,     4,     6,     7,     4,
       5,     8,     1,     3,     1,     3,     2,     1,     4,     1,
       1,     3,     1,     1,     1,     1,     3,     0,     2,     1,
       3,     3,     1,     4,     6,     4,     1,     3,     3,     5,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     3,
       3,     1,     1,     1,     3,     4,     5,     0,     2,     3,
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
#line 69 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        parse_tree = (yyvsp[-1].sv_node);
        YYACCEPT;
    }
#line 1705 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 3: /* start: HELP  */
#line 74 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        parse_tree = std::make_shared<Help>();
        YYACCEPT;
    }
#line 1714 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 4: /* start: EXIT  */
#line 79 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        parse_tree = nullptr;
        YYACCEPT;
    }
#line 1723 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 5: /* start: T_EOF  */
#line 84 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        parse_tree = nullptr;
        YYACCEPT;
    }
#line 1732 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 7: /* limit_clause_opt: %empty  */
#line 93 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_limit) = nullptr;
    }
#line 1740 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 8: /* limit_clause: LIMIT VALUE_INT  */
#line 100 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_limit) = std::make_shared<ast::LimitClause>((yyvsp[0].sv_int));
    }
#line 1748 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 9: /* agg_type: SUM  */
#line 107 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_aggType) = AggType::SUM;
    }
#line 1756 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 10: /* agg_type: COUNT  */
#line 111 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_aggType) = AggType::COUNT;
    }
#line 1764 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 11: /* agg_type: MIN  */
#line 115 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_aggType) = AggType::MIN;
    }
#line 1772 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 12: /* agg_type: MAX  */
#line 119 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_aggType) = AggType::MAX;
    }
#line 1780 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 13: /* agg_type: AVG  */
#line 123 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_aggType) = AggType::AVG;
    }
#line 1788 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 14: /* opt_group_clause: %empty  */
#line 129 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
                  { /* ignore*/ }
#line 1794 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 15: /* opt_group_clause: GROUP BY group_col_list  */
#line 132 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
       (yyval.sv_groupBy) =  std::make_shared<GroupBy>((yyvsp[0].sv_cols));
    }
#line 1802 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 16: /* opt_group_clause: GROUP BY group_col_list having_clause  */
#line 137 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_groupBy) = std::make_shared<GroupBy>((yyvsp[-1].sv_cols), (yyvsp[0].sv_conds));
    }
#line 1810 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 17: /* group_col_list: col  */
#line 144 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cols) = std::vector<std::shared_ptr<Col>>{(yyvsp[0].sv_col)};
    }
#line 1818 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 18: /* group_col_list: group_col_list ',' col  */
#line 148 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cols).push_back((yyvsp[0].sv_col));
    }
#line 1826 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 19: /* having_clause: HAVING condition  */
#line 155 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_conds) = std::vector<std::shared_ptr<BinaryExpr>>{(yyvsp[0].sv_cond)};
    }
#line 1834 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 20: /* having_clause: having_clause AND condition  */
#line 160 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_conds).push_back((yyvsp[0].sv_cond));
    }
#line 1842 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 26: /* txnStmt: TXN_BEGIN  */
#line 175 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<TxnBegin>();
    }
#line 1850 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 27: /* txnStmt: TXN_COMMIT  */
#line 179 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<TxnCommit>();
    }
#line 1858 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 28: /* txnStmt: TXN_ABORT  */
#line 183 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<TxnAbort>();
    }
#line 1866 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 29: /* txnStmt: TXN_ROLLBACK  */
#line 187 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<TxnRollback>();
    }
#line 1874 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 30: /* dbStmt: SHOW TABLES  */
#line 194 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<ShowTables>();
    }
#line 1882 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 31: /* setStmt: SET set_knob_type '=' VALUE_BOOL  */
#line 201 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<SetStmt>((yyvsp[-2].sv_setKnobType), (yyvsp[0].sv_bool));
    }
#line 1890 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 32: /* ddl: CREATE TABLE tbName '(' fieldList ')'  */
#line 208 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<CreateTable>((yyvsp[-3].sv_str), (yyvsp[-1].sv_fields));
    }
#line 1898 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 33: /* ddl: DROP TABLE tbName  */
#line 212 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<DropTable>((yyvsp[0].sv_str));
    }
#line 1906 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 34: /* ddl: DESC tbName  */
#line 216 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<DescTable>((yyvsp[0].sv_str));
    }
#line 1914 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 35: /* ddl: CREATE INDEX tbName '(' colNameList ')'  */
#line 220 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<CreateIndex>((yyvsp[-3].sv_str), (yyvsp[-1].sv_strs));
    }
#line 1922 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 36: /* ddl: SHOW INDEX FROM tbName  */
#line 224 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<ShowIndex>((yyvsp[0].sv_str));
    }
#line 1930 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 37: /* ddl: DROP INDEX tbName '(' colNameList ')'  */
#line 228 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<DropIndex>((yyvsp[-3].sv_str), (yyvsp[-1].sv_strs));
    }
#line 1938 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 38: /* dml: INSERT INTO tbName VALUES '(' valueList ')'  */
#line 235 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<InsertStmt>((yyvsp[-4].sv_str), (yyvsp[-1].sv_vals));
    }
#line 1946 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 39: /* dml: DELETE FROM tbName optWhereClause  */
#line 239 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<DeleteStmt>((yyvsp[-1].sv_str), (yyvsp[0].sv_conds));
    }
#line 1954 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 40: /* dml: UPDATE tbName SET setClauses optWhereClause  */
#line 243 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<UpdateStmt>((yyvsp[-3].sv_str), (yyvsp[-1].sv_set_clauses), (yyvsp[0].sv_conds));
    }
#line 1962 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 41: /* dml: SELECT selector FROM tableList optWhereClause opt_order_clause opt_group_clause limit_clause_opt  */
#line 247 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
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
#line 1978 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 42: /* fieldList: field  */
#line 262 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_fields) = std::vector<std::shared_ptr<Field>>{(yyvsp[0].sv_field)};
    }
#line 1986 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 43: /* fieldList: fieldList ',' field  */
#line 266 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_fields).push_back((yyvsp[0].sv_field));
    }
#line 1994 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 44: /* colNameList: colName  */
#line 273 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_strs) = std::vector<std::string>{(yyvsp[0].sv_str)};
    }
#line 2002 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 45: /* colNameList: colNameList ',' colName  */
#line 277 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_strs).push_back((yyvsp[0].sv_str));
    }
#line 2010 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 46: /* field: colName type  */
#line 284 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_field) = std::make_shared<ColDef>((yyvsp[-1].sv_str), (yyvsp[0].sv_type_len));
    }
#line 2018 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 47: /* type: INT  */
#line 291 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_type_len) = std::make_shared<TypeLen>(SV_TYPE_INT, sizeof(int));
    }
#line 2026 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 48: /* type: CHAR '(' VALUE_INT ')'  */
#line 295 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_type_len) = std::make_shared<TypeLen>(SV_TYPE_STRING, (yyvsp[-1].sv_int));
    }
#line 2034 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 49: /* type: FLOAT  */
#line 299 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_type_len) = std::make_shared<TypeLen>(SV_TYPE_FLOAT, sizeof(float));
    }
#line 2042 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 50: /* valueList: value  */
#line 306 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_vals) = std::vector<std::shared_ptr<Value>>{(yyvsp[0].sv_val)};
    }
#line 2050 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 51: /* valueList: valueList ',' value  */
#line 310 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_vals).push_back((yyvsp[0].sv_val));
    }
#line 2058 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 52: /* value: VALUE_INT  */
#line 317 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_val) = std::make_shared<IntLit>((yyvsp[0].sv_int));
    }
#line 2066 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 53: /* value: VALUE_FLOAT  */
#line 321 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_val) = std::make_shared<FloatLit>((yyvsp[0].sv_float));
    }
#line 2074 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 54: /* value: VALUE_STRING  */
#line 325 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_val) = std::make_shared<StringLit>((yyvsp[0].sv_str));
    }
#line 2082 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 55: /* value: VALUE_BOOL  */
#line 329 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_val) = std::make_shared<BoolLit>((yyvsp[0].sv_bool));
    }
#line 2090 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 56: /* condition: col op expr  */
#line 336 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cond) = std::make_shared<BinaryExpr>((yyvsp[-2].sv_col), (yyvsp[-1].sv_comp_op), (yyvsp[0].sv_expr));
    }
#line 2098 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 57: /* optWhereClause: %empty  */
#line 342 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
                      { /* ignore*/ }
#line 2104 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 58: /* optWhereClause: WHERE whereClause  */
#line 344 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_conds) = (yyvsp[0].sv_conds);
    }
#line 2112 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 59: /* whereClause: condition  */
#line 351 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_conds) = std::vector<std::shared_ptr<BinaryExpr>>{(yyvsp[0].sv_cond)};
    }
#line 2120 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 60: /* whereClause: whereClause AND condition  */
#line 355 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_conds).push_back((yyvsp[0].sv_cond));
    }
#line 2128 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 61: /* col: tbName '.' colName  */
#line 362 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_col) = std::make_shared<Col>((yyvsp[-2].sv_str), (yyvsp[0].sv_str));
    }
#line 2136 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 62: /* col: colName  */
#line 366 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_col) = std::make_shared<Col>("", (yyvsp[0].sv_str));
    }
#line 2144 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 63: /* col: agg_type '(' colName ')'  */
#line 370 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_col) = std::make_shared<Col>("", (yyvsp[-1].sv_str));
        (yyval.sv_col)->is_agg = true;
        (yyval.sv_col)->agg_type = (yyvsp[-3].sv_aggType);
    }
#line 2154 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 64: /* col: agg_type '(' tbName '.' colName ')'  */
#line 376 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_col) = std::make_shared<Col>((yyvsp[-3].sv_str), (yyvsp[-1].sv_str));
        (yyval.sv_col)->is_agg = true;
        (yyval.sv_col)->agg_type = (yyvsp[-5].sv_aggType);
    }
#line 2164 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 65: /* col: agg_type '(' '*' ')'  */
#line 382 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_col) = std::make_shared<Col>("", "*");
        (yyval.sv_col)->is_agg = true;
        (yyval.sv_col)->agg_type = ast::AggType::COUNT_ALL;
    }
#line 2174 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 66: /* colList: col  */
#line 391 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cols) = std::vector<std::shared_ptr<Col>>{(yyvsp[0].sv_col)};
    }
#line 2182 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 67: /* colList: colList ',' col  */
#line 395 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cols).push_back((yyvsp[0].sv_col));
    }
#line 2190 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 68: /* colList: col AS colName  */
#line 399 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyvsp[-2].sv_col)->alias = (yyvsp[0].sv_str);
        (yyval.sv_cols) = std::vector<std::shared_ptr<Col>>{(yyvsp[-2].sv_col)};
    }
#line 2199 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 69: /* colList: colList ',' col AS colName  */
#line 404 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyvsp[-2].sv_col)->alias = (yyvsp[0].sv_str);
        (yyval.sv_cols).push_back((yyvsp[-2].sv_col));
    }
#line 2208 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 70: /* op: '='  */
#line 412 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_EQ;
    }
#line 2216 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 71: /* op: '<'  */
#line 416 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_LT;
    }
#line 2224 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 72: /* op: '>'  */
#line 420 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_GT;
    }
#line 2232 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 73: /* op: NEQ  */
#line 424 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_NE;
    }
#line 2240 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 74: /* op: LEQ  */
#line 428 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_LE;
    }
#line 2248 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 75: /* op: GEQ  */
#line 432 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_GE;
    }
#line 2256 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 76: /* expr: value  */
#line 439 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_expr) = std::static_pointer_cast<Expr>((yyvsp[0].sv_val));
    }
#line 2264 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 77: /* expr: col  */
#line 443 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_expr) = std::static_pointer_cast<Expr>((yyvsp[0].sv_col));
        (yyval.sv_expr)->is_agg = (yyvsp[0].sv_col)->is_agg;
    }
#line 2273 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 78: /* setClauses: setClause  */
#line 451 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_set_clauses) = std::vector<std::shared_ptr<SetClause>>{(yyvsp[0].sv_set_clause)};
    }
#line 2281 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 79: /* setClauses: setClauses ',' setClause  */
#line 455 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_set_clauses).push_back((yyvsp[0].sv_set_clause));
    }
#line 2289 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 80: /* setClause: colName '=' value  */
#line 462 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_set_clause) = std::make_shared<SetClause>((yyvsp[-2].sv_str), (yyvsp[0].sv_val));
    }
#line 2297 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 81: /* selector: '*'  */
#line 469 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cols) = std::vector<std::shared_ptr<Col>>();
    }
#line 2305 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 82: /* selector: colList  */
#line 473 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_cols) = (yyvsp[0].sv_cols);
    }
#line 2313 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 83: /* tableList: tbName  */
#line 480 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_strs) = std::vector<std::string>{(yyvsp[0].sv_str)};
        current_jointree.clear();
    }
#line 2322 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 84: /* tableList: tableList ',' tbName  */
#line 485 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_strs) = std::move((yyvsp[-2].sv_strs));
        auto join = std::make_shared<JoinExpr>((yyval.sv_strs).back(), (yyvsp[0].sv_str), std::vector<std::shared_ptr<BinaryExpr> >(), INNER_JOIN);
        (yyval.sv_strs).push_back((yyvsp[0].sv_str));
        current_jointree.push_back(join);
    }
#line 2333 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 85: /* tableList: tableList JOIN tbName opt_on_clause  */
#line 492 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_strs) = std::move((yyvsp[-3].sv_strs));
        auto join = std::make_shared<JoinExpr>((yyval.sv_strs).back(), (yyvsp[-1].sv_str), (yyvsp[0].sv_conds), INNER_JOIN);
        (yyval.sv_strs).push_back((yyvsp[-1].sv_str));
        current_jointree.push_back(join);
    }
#line 2344 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 86: /* tableList: tableList SEMI JOIN tbName opt_on_clause  */
#line 499 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_strs) = std::move((yyvsp[-4].sv_strs));
        auto join = std::make_shared<JoinExpr>((yyval.sv_strs).back(), (yyvsp[-1].sv_str), (yyvsp[0].sv_conds), SEMI_JOIN);
        (yyval.sv_strs).push_back((yyvsp[-1].sv_str));
        current_jointree.push_back(join);
    }
#line 2355 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 87: /* opt_on_clause: %empty  */
#line 509 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
        { /* ignore*/ }
#line 2361 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 88: /* opt_on_clause: ON whereClause  */
#line 511 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.sv_conds) = (yyvsp[0].sv_conds);
    }
#line 2369 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 89: /* opt_order_clause: ORDER BY order_item_list  */
#line 526 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    { 
        (yyval.orderby_clause_ptr) = std::make_shared<OrderBy>(std::move(*(yyvsp[0].orderby_item_vec_ptr))); 
    }
#line 2377 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 90: /* opt_order_clause: %empty  */
#line 530 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    { 
        /* ignore*/ 
        (yyval.orderby_clause_ptr) = nullptr;
    }
#line 2386 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 91: /* order_single_item: col opt_asc_desc  */
#line 538 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    { 
        (yyval.orderby_item_ptr) = std::make_shared<OrderByItem>((yyvsp[-1].sv_col), (yyvsp[0].sv_orderby_dir));
    }
#line 2394 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 92: /* order_item_list: order_single_item  */
#line 545 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyval.orderby_item_vec_ptr) = std::make_shared<std::vector<std::shared_ptr<OrderByItem>>>(
            std::vector<std::shared_ptr<OrderByItem>>{ (yyvsp[0].orderby_item_ptr) }
        ); 
    }
#line 2404 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 93: /* order_item_list: order_item_list ',' order_single_item  */
#line 551 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
    {
        (yyvsp[-2].orderby_item_vec_ptr)->push_back((yyvsp[0].orderby_item_ptr)); 
        (yyval.orderby_item_vec_ptr) = (yyvsp[-2].orderby_item_vec_ptr);
    }
#line 2413 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 94: /* opt_asc_desc: ASC  */
#line 565 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
                 { (yyval.sv_orderby_dir) = OrderBy_ASC;     }
#line 2419 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 95: /* opt_asc_desc: DESC  */
#line 566 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
                 { (yyval.sv_orderby_dir) = OrderBy_DESC;    }
#line 2425 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 96: /* opt_asc_desc: %empty  */
#line 567 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
            { (yyval.sv_orderby_dir) = OrderBy_DEFAULT; }
#line 2431 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 97: /* set_knob_type: ENABLE_NESTLOOP  */
#line 571 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
                    { (yyval.sv_setKnobType) = EnableNestLoop; }
#line 2437 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;

  case 98: /* set_knob_type: ENABLE_SORTMERGE  */
#line 572 "/home/birliigant/db-4/db2025/src/parser/yacc.y"
                         { (yyval.sv_setKnobType) = EnableSortMerge; }
#line 2443 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"
    break;


#line 2447 "/home/birliigant/db-4/db2025/src/parser/yacc.tab.cpp"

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

#line 578 "/home/birliigant/db-4/db2025/src/parser/yacc.y"

