#ifndef H_IRIS
#define H_IRIS

#include "iris/typedef.h"
#include "iris/utils.h"

// Lexer specific structures, enums and macros.

typedef enum 
Iris_Attr(packed)
{
  TK_UNKNOWN = -1,
  TK_FN,
  TK_IF,
  TK_ELSE,
  TK_ELIF,
  TK_FOR,
  TK_RET,
  TK_VAR,
  TK_MUT,
  TK_IMPRT,
  TK_EXPRT,
  TK_FOREIGN,
  TK_STRCT,
  // Literals
  TK_LIT_NAN,
  TK_LIT_INF,
  TK_LIT_NIL,
  TK_LIT_BOOL,
  TK_LIT_NUM,
  TK_LIT_STR,
  // Words
  TK_TYPE,
  TK_IDENT,
  TK_MODULE,
  // Punctuation
  TK_LPAR,
  TK_RPAR,
  TK_LBRACE,
  TK_RBRACE,
  TK_LSBRACKET,
  TK_RSBRACKET,
  TK_DOT,
  TK_SEMI,
  TK_COLON,
  TK_COMMA,
  // Operators
  TK_OPERSANT,
  TK_ASSIGN,
  TK_NOT,
  TK_PLUS,
  TK_MINUS,
  TK_STAR,
  TK_DIV,
  TK_MOD,
  TK_NEQ,
  TK_EQ,
  TK_EGT,
  TK_ELT,
  TK_GT,
  TK_LT,
  TK_AND,
  TK_OR,
  TK_BIT_OR,
  TK_BIT_NOT,
  TK_BIT_XOR,
  TK_BIT_LSHT,
  TK_BIT_RSHT,
  TK_EOF
} Iris_TokenKind;

typedef struct 
{
  Iris_Location  loc;
  char_t*        ptr;
  size_t         len;
  Iris_TokenKind kind;
} Iris_Token;

typedef struct
{
  Iris_Token* buff;
  size_t      cap;
  size_t      len;
  size_t      iter;
} Iris_Tokens;

typedef struct 
{
  char_t      ch;
  size_t      row;
  size_t      col;
  Iris_Tokens tokens;
} Iris_Lexer;

// Parser specific structures, enums and macros.

#define Iris_Nan NAN
#define Iris_Inf INFINITY
#define Iris_Nil null

typedef enum
Iris_Attr(packed)
{
  NODE_UNKNOWN = -1,
  NODE_IMPRT,
  NODE_BODY,
  NODE_DEF_FN,
  NODE_VAR,
  NODE_RET,
  NODE_IF,
  NODE_FOR,
  NODE_MEMBER_ACCESS,
  NODE_FOREIGN,
  NODE_BIN,
  NODE_UNARY,
  NODE_FN_CALL,
  NODE_IDENT,
  NODE_LIT_STRCT,
  NODE_LIT_ARR,
  NODE_LIT,
} Iris_NodeKind;

typedef enum 
Iris_Attr(packed)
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
Iris_Attr(packed)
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
  TP_FN_PTR,
} Iris_TypeKind;

typedef enum
Iris_Attr(packed)
{
  UNRESOLVED_UNKNONW = -1,
  UNRESOLVED_NAMESPACE,
  UNRESOLVED_TYPE,
  UNRESOLVED_SYMBOL,
  UNRESOLVED_ACCESS
} Iris_UnresolvedKind;

typedef enum
Iris_Attr(packed)
{
  IMPRT_UNKNOWN = -1,
  IMPRT_MOD,
  IMPRT_STD,
  IMPRT_LIB
} Iris_ImprtKind;

typedef struct
{
  Iris_TypeKind kind;
  size_t        size;
  union
  {
    ptr_t base;
    ptr_t fn;
  } as;
} Iris_Type;

typedef struct
{
  ptr_t* buff;
  size_t cap;
  size_t len;
} Iris_Nodes;

typedef struct
{
  Iris_String symbol;
  Iris_Type   type;
  ptr_t       val;
  size_t      offset;
} Iris_StrctMember;

typedef struct Iris_Scope
{
  struct Iris_Scope* parent;
  Iris_Nodes         nodes;
} Iris_Scope;

typedef struct
{
  i64_t i64;
  f64_t f64;
} Iris_LitNum;

typedef struct
{
  Iris_String       symbol;
  size_t            size;
  // Members.
  Iris_StrctMember* buff;
  size_t            cap;
  size_t            len;
} Iris_StrctLit;

typedef struct
{
  Iris_Type type;
  union
  {
    Iris_Nodes    arr;
    Iris_LitNum   num;
    Iris_StrctLit strct;
  } as;
} Iris_LitExpr;

typedef struct 
{
  Iris_Type   type;
  ptr_t       ls;
  ptr_t       rs;
  Iris_OpKind op;
} Iris_BinExpr;

typedef struct
{
  Iris_Type   type;
  ptr_t       operand;
  Iris_OpKind op;
} Iris_UnaryExpr;

typedef struct 
{
  Iris_String symbol;
  Iris_Nodes  nodes;
} Iris_FnCallExpr;

typedef struct
{
  Iris_StrctMember member;
  ptr_t            val;
} Iris_MemberAccessExpr;

// TODO: Add named imports.
typedef struct
{
  Iris_ImprtKind kind;
  Iris_String    path;
  ptr_t          var;
} Iris_ImprtStmt;

typedef struct
{
  Iris_Nodes  nodes;
  Iris_String path;
} Iris_ForeignStmt;

typedef struct 
{
  Iris_Type   type;
  Iris_String symbol; 
  ptr_t       val;
  size_t      offset;
  bool_t      is_global : 1;
} Iris_VarStmt;

typedef struct
{
  Iris_Scope scope;
  Iris_Nodes nodes;
  size_t     memsize;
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
  Iris_String   symbol;
  Iris_BodyStmt body;
  u8_t          args_count;
} Iris_FnDefStmt;

typedef struct
{
  Iris_UnresolvedKind kind;
  size_t              index;
} Iris_Unresolved;

typedef struct 
{
  Iris_NodeKind   kind;
  Iris_Location   loc;
  Iris_Unresolved unresolved;
  union
  {
    Iris_MemberAccessExpr member_access;
    Iris_LitExpr          lit;
    Iris_BinExpr          bin;
    Iris_UnaryExpr        unary;
    Iris_FnCallExpr       fn_call;
    Iris_ImprtStmt        imprt;
    Iris_BodyStmt         body;
    Iris_FnDefStmt        fn_def;
    Iris_VarStmt          var;
    Iris_ForeignStmt      foreign;
    Iris_IfStmt           branch;
    Iris_ForStmt          loop;
    ptr_t                 ret;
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
} Iris_Parser;

// Module specific structures, enums and macros.

typedef enum
Iris_Attr(packed)
{
  EXPRT_SYMBOL_UNKNOWN = -1,
  EXPRT_SYMBOL_MOD,
  EXPRT_SYMBOL_NATIVIE
} Iris_ExprtSymbolKind;

typedef struct
{
  Iris_ExprtSymbolKind kind;
  Iris_String          symbol;
  Iris_Type            type;
  union
  {
    Iris_Node* node;
  } as;
} Iris_ExprtSymbol;

typedef struct
{
  Iris_ExprtSymbol* buff;
  size_t            cap;
  size_t            len;
} Iris_ExprtSymbols;

typedef struct
{
  size_t* buff;
  size_t  cap;
  size_t  len;
} Iris_Dependencies;

typedef struct
{
  size_t            id;
  Iris_Source       src;
  Iris_Lexer        lex;
  Iris_Parser       parser;
  Iris_Dependencies deps;
  Iris_ExprtSymbols exprts;
} Iris_Module;

typedef struct
{
  Iris_Module* buff;
  size_t       cap;
  size_t       len;
} Iris_Modules;

// Compiler specific structures, enums and macros.

#define IRIS_DLL_EXTENSION  "so"
#define IRIS_EXTENSION      "iris"

#define IRIS_DEF_ARENA_SIZE  512
#define IRIS_DEF_MODULES_CAP 2

#define Iris_HasFlag($flags, $flag) (($flags & (1 << ($flag))))
#define Iris_SetFlag($flags, $flag) ($flags |= (1 << ($flag)))

typedef enum
Iris_Attr(packed)
{
  FLAG_UNKNOWN = -1,
  FLAG_PTOKENS,
  FLAG_PAST,
  FLAG_PCODE
} Iris_Flags;

typedef struct
{
  Iris_String path;
  i64_t       flags;
} Iris_Opts;

typedef struct
{
  Iris_Arena*  mem;
  Iris_Modules modules;
  Iris_Opts    opt;
} Iris;

i32_t Iris_Compile(char_t** args, i32_t len);

size_t Iris_ModuleLoad(Iris* iris, Iris_ImprtKind kind, const Iris_String* path);

#endif
