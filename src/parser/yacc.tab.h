/* A Bison parser, made by GNU Bison 3.8.2.  */

/* Bison interface for Yacc-like parsers in C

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

/* DO NOT RELY ON FEATURES THAT ARE NOT DOCUMENTED in the manual,
   especially those whose name start with YY_ or yy_.  They are
   private implementation details that can be changed or removed.  */

#ifndef YY_YY_HOME_USER_WORKSPACE_DB_DB2025_SRC_PARSER_YACC_TAB_H_INCLUDED
# define YY_YY_HOME_USER_WORKSPACE_DB_DB2025_SRC_PARSER_YACC_TAB_H_INCLUDED
/* Debug traces.  */
#ifndef YYDEBUG
# define YYDEBUG 0
#endif
#if YYDEBUG
extern int yydebug;
#endif

/* Token kinds.  */
#ifndef YYTOKENTYPE
# define YYTOKENTYPE
  enum yytokentype
  {
    YYEMPTY = -2,
    YYEOF = 0,                     /* "end of file"  */
    YYerror = 256,                 /* error  */
    YYUNDEF = 257,                 /* "invalid token"  */
    SHOW = 258,                    /* SHOW  */
    TABLES = 259,                  /* TABLES  */
    CREATE = 260,                  /* CREATE  */
    TABLE = 261,                   /* TABLE  */
    DROP = 262,                    /* DROP  */
    DESC = 263,                    /* DESC  */
    INSERT = 264,                  /* INSERT  */
    INTO = 265,                    /* INTO  */
    VALUES = 266,                  /* VALUES  */
    DELETE = 267,                  /* DELETE  */
    FROM = 268,                    /* FROM  */
    ASC = 269,                     /* ASC  */
    ORDER = 270,                   /* ORDER  */
    BY = 271,                      /* BY  */
    WHERE = 272,                   /* WHERE  */
    UPDATE = 273,                  /* UPDATE  */
    SET = 274,                     /* SET  */
    SELECT = 275,                  /* SELECT  */
    INT = 276,                     /* INT  */
    CHAR = 277,                    /* CHAR  */
    FLOAT = 278,                   /* FLOAT  */
    INDEX = 279,                   /* INDEX  */
    AND = 280,                     /* AND  */
    SEMI = 281,                    /* SEMI  */
    JOIN = 282,                    /* JOIN  */
    ON = 283,                      /* ON  */
    EXIT = 284,                    /* EXIT  */
    HELP = 285,                    /* HELP  */
    TXN_BEGIN = 286,               /* TXN_BEGIN  */
    TXN_COMMIT = 287,              /* TXN_COMMIT  */
    TXN_ABORT = 288,               /* TXN_ABORT  */
    TXN_ROLLBACK = 289,            /* TXN_ROLLBACK  */
    ORDER_BY = 290,                /* ORDER_BY  */
    ENABLE_NESTLOOP = 291,         /* ENABLE_NESTLOOP  */
    ENABLE_SORTMERGE = 292,        /* ENABLE_SORTMERGE  */
    LOAD = 293,                    /* LOAD  */
    output_file = 294,             /* output_file  */
    DATETIME = 295,                /* DATETIME  */
    LEQ = 296,                     /* LEQ  */
    NEQ = 297,                     /* NEQ  */
    GEQ = 298,                     /* GEQ  */
    T_EOF = 299,                   /* T_EOF  */
    AVG = 300,                     /* AVG  */
    SUM = 301,                     /* SUM  */
    COUNT = 302,                   /* COUNT  */
    MAX = 303,                     /* MAX  */
    MIN = 304,                     /* MIN  */
    AS = 305,                      /* AS  */
    GROUP = 306,                   /* GROUP  */
    HAVING = 307,                  /* HAVING  */
    LIMIT = 308,                   /* LIMIT  */
    EXPLAIN = 309,                 /* EXPLAIN  */
    IDENTIFIER = 310,              /* IDENTIFIER  */
    VALUE_STRING = 311,            /* VALUE_STRING  */
    VALUE_INT = 312,               /* VALUE_INT  */
    PATH_VALUE = 313,              /* PATH_VALUE  */
    VALUE_FLOAT = 314,             /* VALUE_FLOAT  */
    VALUE_BOOL = 315               /* VALUE_BOOL  */
  };
  typedef enum yytokentype yytoken_kind_t;
#endif

/* Value type.  */

/* Location type.  */
#if ! defined YYLTYPE && ! defined YYLTYPE_IS_DECLARED
typedef struct YYLTYPE YYLTYPE;
struct YYLTYPE
{
  int first_line;
  int first_column;
  int last_line;
  int last_column;
};
# define YYLTYPE_IS_DECLARED 1
# define YYLTYPE_IS_TRIVIAL 1
#endif




int yyparse (void);


#endif /* !YY_YY_HOME_USER_WORKSPACE_DB_DB2025_SRC_PARSER_YACC_TAB_H_INCLUDED  */
