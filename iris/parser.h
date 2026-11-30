#ifndef H_IRIS_PARSER
#define H_IRIS_PARSER

#include "iris/lexer.h"
#include "iris/utils.h"
#include "iris/mem.h"
#include "iris/typedef.h"

#include <float.h>

#define IRIS_PARSER_DEF_ARR_CAP    8
#define IRIS_PARSER_DEF_ARENA_SIZE 1024

#define Iris_Nan NAN
#define Iris_Inf INFINITY
#define Iris_Nil null

typedef enum 
{
  NODE_UNKNOWN = -1,
  NODE_BODY,
  NODE_DEF_FN,
  NODE_VAR,
  NODE_RET,
  NODE_IF,
  NODE_FOR,
  NODE_BIN,
  NODE_UNARY,
  NODE_FN_CALL,
  NODE_IDENT,
  NODE_LIT_ARR,
  NODE_LIT,
} Iris_NodeKind;

typedef enum 
{
  OP_UNKNOWN = -1,
  OP_PLUS,
  OP_MINUS,
  OP_MUL,
  OP_DIV,
  OP_MOD,
  OP_DEREF,
  OP_REF,
  OP_ASSIGN,
  OP_NOT,
  OP_NEG,
  OP_EQ,
  OP_NEQ,
  OP_EGT,
  OP_ELT,
  OP_GT,
  OP_LT,
  OP_AND,
  OP_OR,
  OP_BIT_OR,
  OP_BIT_AND,
  OP_BIT_NOT,
  OP_BIT_XOR,
  OP_BIT_LSHT,
  OP_BIT_RSHT
} Iris_OpKind;

typedef enum
{
  TP_UNKNOWN = -1,
  TP_BOOL,
  TP_I8,
  TP_U8,
  TP_I16,
  TP_U16,
  TP_I32,
  TP_U32,
  TP_I64,
  TP_U64,
  TP_F32,
  TP_F64,
  TP_STRCT,
  TP_VOID,
  TP_PTR,
} Iris_TypeKind;

typedef struct
{
  Iris_TypeKind kind;
  i64_t         size;
  union
  {
    struct Iris_Type* base;
  } as;
} Iris_Type;

typedef struct
{
  ptr_t* buff;
  i64_t  cap;
  i64_t  len;
} Iris_Nodes;

typedef struct Iris_Scope
{
  struct Iris_Scope* parent;
  Iris_Nodes         nodes;
} Iris_Scope;

// Expressions

typedef struct
{
  i64_t i64;
  f64_t f64;
} Iris_LitNum;

typedef struct
{
  Iris_Type type;
  union
  {
    Iris_Nodes  arr;
    Iris_LitNum num;
  } as;
} Iris_LitExpr;

typedef struct 
{
  Iris_Type    type;
  ptr_t        ls;
  ptr_t        rs;
  Iris_OpKind op;
} Iris_BinExpr;

typedef struct
{
  Iris_Type    type;
  ptr_t        operand;
  Iris_OpKind op;
} Iris_UnaryExpr;

typedef struct 
{
  Iris_Token symbol;
  Iris_Nodes  nodes;
} Iris_FnCallExpr;

// Statements

typedef struct 
{
  ptr_t      val;
  Iris_Type  type;
  Iris_Token symbol; 
  i64_t      offset;
  bool_t     is_global : 1;
} Iris_VarStmt;

typedef struct
{
  Iris_Scope scope;
  Iris_Nodes nodes;
  i64_t      memsize;
} Iris_BodyStmt;

typedef struct
{
  ptr_t         cond;
  Iris_BodyStmt body;
  Iris_Nodes    next_conds;
} Iris_IfStmt;

typedef struct
{
  ptr_t         init;
  ptr_t         cond;
  ptr_t         inc;
  Iris_BodyStmt body;
} Iris_ForStmt;

typedef struct 
{
  Iris_Type     ret_type;
  Iris_Token    symbol;
  Iris_BodyStmt body;
  i64_t         args_count;
} Iris_FnDefStmt;

typedef struct 
{
  Iris_NodeKind kind;
  Iris_Location loc;
  union
  {
    Iris_LitExpr    lit;
    Iris_BinExpr    bin;
    Iris_UnaryExpr  unary;
    Iris_FnCallExpr fn_call;
    Iris_BodyStmt   body;
    Iris_FnDefStmt  fn_def;
    Iris_VarStmt    var;
    Iris_IfStmt     branch;
    Iris_ForStmt    loop;
    ptr_t           ret;
  } as;
} Iris_Node;

typedef struct
{
  Iris_FnDefStmt* fn;
  Iris_BodyStmt*  global;
  Iris_BodyStmt*  local;
} Iris_ParserCtx;

typedef struct 
{
  Iris_ParserCtx ctx;
  Iris_Node*     root;
  Iris_Lexer*    lex;
  Iris_Arena*    arena;
} Iris_Parser;

void_t        Iris_ParserNew(Iris_Parser* parser, Iris_Lexer* lex);
void_t        Iris_ParserDestroy(Iris_Parser* parser);
void_t        Iris_ParserParse(Iris_Parser* parser);
void_t        Iris_ParserDump(const Iris_Node* node);
i64_t         Iris_ParserGetSizeOfFromTypeKind(Iris_TypeKind kind);
const char_t* Iris_ParserNodeKindToString(Iris_NodeKind kind);
const char_t* Iris_ParserOpKindToString(Iris_OpKind kind);
const char_t* Iris_ParserTypeKindToString(Iris_TypeKind kind);

#endif
