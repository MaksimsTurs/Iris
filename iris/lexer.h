#ifndef H_IRIS_LEX
#define H_IRIS_LEX

#include "iris/mem.h"
#include "iris/utils.h"
#include "iris/typedef.h"

#include <stdio.h>

#define IRIS_LEXER_DEF_TOKENS_CAP 32

typedef enum 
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
  i16_t          len;
  Iris_TokenKind kind;
  char_t*        ptr;
  Iris_Location  loc;
} Iris_Token;

typedef struct
{
  Iris_Token* buff;
  i64_t       cap;
  i64_t       len;
  i64_t       iter;
} Iris_Tokens;

typedef struct 
{
  char_t       ch;
  i32_t        row;
  i32_t        col;

  Iris_Tokens tokens;
  Iris_Source src;
} Iris_Lexer;

void_t        Iris_LexerNew(Iris_Lexer* lex, const i8_t* filepath);
void_t        Iris_LexerTokenize(Iris_Lexer* lex);
void_t        Iris_LexerDestroy(Iris_Lexer* lex);
Iris_Token*   Iris_LexerConsumeToken(Iris_Lexer* lex);
Iris_Token*   Iris_LexerPickToken(Iris_Lexer* lex, i64_t offset);
void_t        Iris_LexerDump(const Iris_Lexer* lex);
void_t        Iris_LexerPrint(const Iris_Token* token);
const char_t* Iris_LexerTokenKindToString(Iris_TokenKind kind);

#endif
