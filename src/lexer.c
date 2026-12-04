#include "iris/lexer.h"
#include "iris/iris.h"

#define Iris_LexerHasImprt($lex)        ((($lex).tokens.len > 0) && (($lex).tokens.buff[($lex).tokens.len - 1].kind == TK_IMPRT))
#define Iris_LexerIsEof($lex)           (($lex).ch == EOF)
#define Iris_LexerIsAlpha($lex)         ((($lex).ch >= 'a' && ($lex).ch <= 'z') || (($lex).ch >= 'A' && ($lex).ch <= 'Z'))
#define Iris_LexerIsNumeric($lex)       (($lex).ch >= '0' && ($lex).ch <= '9')
#define Iris_LexerIsImprtPath($lex)     (Iris_LexerIsAlpha($lex) || Iris_LexerIsNumeric($lex) || ($lex).ch == '/' || ($lex).ch == ':')
#define Iris_LexerIsStartOfIdent($lex)  (Iris_LexerIsAlpha($lex) || ($lex).ch == '_') 
#define Iris_LexerIsIdent($lex)         (Iris_LexerIsStartOfIdent($lex) || Iris_LexerIsNumeric($lex))
#define Iris_LexerIsSpace($lex)         (($lex).ch == ' ' || ($lex).ch == '\t' || ($lex).ch == '\n')
#define Iris_LexerIsComment($lex)       ($lex).ch == '#'
#define Iris_LexerIsLitNan($token)      Iris_IsSomeToken(($token), "nan")
#define Iris_LexerIsLitInf($token)      Iris_IsSomeToken(($token), "inf")
#define Iris_LexerIsLitNil($token)      Iris_IsSomeToken(($token), "nil")
#define Iris_LexerIsLitBool($token)     (Iris_IsSomeToken(($token), "true") || Iris_IsSomeToken(($token), "false"))
#define Iris_LexerIsLitNum($lex)        (Iris_LexerIsNumeric($lex) || Iris_LexerIsAlpha($lex) || ($lex).ch == '.')
#define Iris_LexerIsLitStr($lex)        (($lex).ch == '"')

static const char_t* const keywords[] = { "fn", "if", "else", "elif", "for", "ret", "var", "mut", "imprt", "exprt", "foreign", "strct", null };
static const char_t* const types[]    = { "void", "bool", "i8", "i16", "i32", "i64", "u8", "u16", "u32", "u64", "f32" , "f64", null };

static Iris_Token* Iris_LexerNewToken(Iris_Module* module, Iris_TokenKind kind)
{
  Iris_Token token = {0};

  token.kind = kind;
  token.loc.col = module->lex.col;
  token.loc.row = module->lex.row + 1;
  token.loc.path = module->src.path;
  token.ptr = &module->src.buff[module->src.iter - 1];
  token.len = 1;

  if(!Iris_ArrayHasCap(module->lex.tokens))
  {
    Iris_ArrayRealloc(module->lex.tokens, module->lex.tokens.cap * 2);
    if(!module->lex.tokens.buff) Iris_Panic("could not expand tokens array");
  }

  Iris_ArrayPush(module->lex.tokens, token);
  return Iris_ArrayAtBack(module->lex.tokens);
}

static bool_t Iris_LexerIsKeyword(const Iris_Token* token)
{
  bool_t is = false;
  size_t len = 0;

  for(size_t i = 0; keywords[i]; i++)
  {
    len = strlen(keywords[i]);
    if(len != token->len) is = false;
    else if(Iris_StrnCmp(keywords[i], token->ptr, Iris_Max(token->len, len))) return true;
  }

  return is;
}

static bool_t Iris_LexerIsType(const Iris_Token* token)
{
  bool_t is = false;
  size_t len = 0;

  for(size_t i = 0; types[i]; i++)
  {
    len = strlen(types[i]);
    if(len != token->len) is = false;
    else if(Iris_StrnCmp(types[i], token->ptr, Iris_Max(token->len, len))) return true;
  }

  return is;
}

static Iris_TokenKind Iris_LexerGetKeywordKind(const Iris_Token* token)
{
  for(size_t i = 0; keywords[i]; i++)
    if(Iris_StrnCmp(keywords[i], token->ptr, token->len)) return Iris_As(Iris_TokenKind, i);
  return TK_UNKNOWN;
}

static char_t Iris_LexerConsumeChar(Iris_Module* module)
{
  if(module->src.iter >= module->src.len)
  {
    module->lex.ch = EOF;
  }
  else
  {
    module->lex.ch = module->src.buff[module->src.iter++];

    if(module->lex.ch == '\n')
    {
      module->lex.col = 0;
      module->lex.row++;
    }
    else
    {
      module->lex.col++;
    }
  }

  return module->lex.ch;
}

void_t Iris_LexerNew(Iris_Module* module)
{
  module->lex.row = 0;
  module->lex.ch = 0;
  module->lex.col = 0;
  module->lex.tokens.iter = 0;
  Iris_ArrayNew(module->lex.tokens, IRIS_LEXER_DEF_TOKENS_CAP);
  if(!module->lex.tokens.buff) Iris_Panic("could not allocate token array");
}

void_t Iris_LexerDestroy(Iris_Module* module)
{
  module->lex.tokens.iter = 0;
  Iris_ArrayFree(module->lex.tokens);
  module->lex.ch = 0;
  module->lex.col = 0;
  module->lex.row = 0;
}

void_t Iris_LexerTokenize(Iris_Module* module)
{
  Iris_Token* token = null;

  Iris_LexerConsumeChar(module);
  
  while(!Iris_LexerIsEof(module->lex))
  {
    if(Iris_LexerIsComment(module->lex))
    {
      while(Iris_LexerConsumeChar(module) != '\n');
    }
    else if(Iris_LexerHasImprt(module->lex))
    {
      while(Iris_LexerIsSpace(module->lex)) Iris_LexerConsumeChar(module);
      
      token = Iris_LexerNewToken(module, TK_MODULE);
      
      while(Iris_LexerIsImprtPath(module->lex))
      {
        token->len++;
        Iris_LexerConsumeChar(module);
      }
      token->len--;
    }
    else if(Iris_LexerIsStartOfIdent(module->lex))
    {
      token = Iris_LexerNewToken(module, TK_IDENT);
      Iris_LexerConsumeChar(module);
      
      while(Iris_LexerIsIdent(module->lex))
      {
        token->len++;
        Iris_LexerConsumeChar(module);
      }

      if(Iris_LexerIsKeyword(token))      token->kind = Iris_LexerGetKeywordKind(token);
      else if(Iris_LexerIsType(token))    token->kind = TK_TYPE;
      else if(Iris_LexerIsLitBool(token)) token->kind = TK_LIT_BOOL;
      else if(Iris_LexerIsLitInf(token))  token->kind = TK_LIT_INF;
      else if(Iris_LexerIsLitNan(token))  token->kind = TK_LIT_NAN;
      else if(Iris_LexerIsLitNil(token))  token->kind = TK_LIT_NIL;
    }
    else if(Iris_LexerIsLitStr(module->lex))
    {
      token = Iris_LexerNewToken(module, TK_LIT_STR);
      token->ptr++;
      Iris_LexerConsumeChar(module);

      while(module->lex.ch != '"')
      {
        token->len++;
        Iris_LexerConsumeChar(module);
      }
     
      token->len--;
      Iris_LexerConsumeChar(module);
    }
    else if(Iris_LexerIsLitNum(module->lex))
    {
      token = Iris_LexerNewToken(module, TK_LIT_NUM);
      Iris_LexerConsumeChar(module);
      
      while(Iris_LexerIsLitNum(module->lex))
      {
        token->len++;
        Iris_LexerConsumeChar(module);
      }
    }
    else if(!Iris_LexerIsSpace(module->lex))
    {
      token = Iris_LexerNewToken(module, TK_UNKNOWN);
      Iris_LexerConsumeChar(module);

      switch(*token->ptr)
      {
        case '{': token->kind = TK_LBRACE;      break; 
        case '}': token->kind = TK_RBRACE;      break;
        case '(': token->kind = TK_LPAR;        break;
        case ')': token->kind = TK_RPAR;        break;
        case '[': token->kind = TK_LSBRACKET;   break;
        case ']': token->kind = TK_RSBRACKET;   break;
        case ';': token->kind = TK_SEMI;        break;
        case ':': token->kind = TK_COLON;       break;
        case ',': token->kind = TK_COMMA;       break;
        case '+': token->kind = TK_PLUS;        break;
        case '-': token->kind = TK_MINUS;       break;
        case '*': token->kind = TK_STAR;        break;
        case '/': token->kind = TK_DIV;         break;
        case '%': token->kind = TK_MOD;         break;
        case '^': token->kind = TK_BIT_XOR;     break;
        case '~': token->kind = TK_BIT_NOT;     break;
        case '.': token->kind = TK_DOT;         break;
        case '&': 
          token->kind = TK_OPERSANT;

          if(module->lex.ch == '&')
          {
            token->kind = TK_AND;
            token->len++;
            Iris_LexerConsumeChar(module);
          }
          break;
        case '|':
          token->kind = TK_BIT_OR;

          if(module->lex.ch == '|')
          {
            token->kind = TK_OR;
            token->len++;
            Iris_LexerConsumeChar(module);
          }
          break;
        case '<':
          token->kind = TK_LT;
          
          if(module->lex.ch == '=')
          {
            token->kind = TK_ELT;
            token->len++;
            Iris_LexerConsumeChar(module);
          }
          else if(module->lex.ch == '<')
          {
            token->kind = TK_BIT_LSHT;
            token->len++;
            Iris_LexerConsumeChar(module);
          }
          break;
        case '>':
          token->kind = TK_GT;
          
          if(module->lex.ch == '=')
          {
            token->kind = TK_EGT;
            token->len++;
            Iris_LexerConsumeChar(module);
          }
          else if(module->lex.ch == '>')
          {
            token->kind = TK_BIT_RSHT;
            token->len++;
            Iris_LexerConsumeChar(module);
          }
          break;
        case '!':
          token->kind = TK_NOT;

          if(module->lex.ch == '=')
          {
            token->kind = TK_NEQ;
            token->len++;
            Iris_LexerConsumeChar(module);
          }
          break;
        case '=':
          token->kind = TK_ASSIGN;
          
          if(module->lex.ch == '=')
          {
            token->kind = TK_EQ;
            token->len++;
            Iris_LexerConsumeChar(module);
          }
          break;
        default:
          Iris_LexerConsumeChar(module);
      }
    }
    else
    {
      Iris_LexerConsumeChar(module);
    }
  }

  Iris_LexerNewToken(module, TK_EOF);
}

void_t Iris_LexerDump(const Iris_Module* module)
{
  for(size_t i = 0; i < module->lex.tokens.len; i++) Iris_LexerPrint(Iris_ArrayAt(module->lex.tokens, i));
}

void_t Iris_LexerPrint(const Iris_Token *token)
{
  printf(
    "[%04li:%04li]" IRIS_ANSI_DIM" %s " IRIS_ANSI_RES "%.*s\n",
    token->loc.row, token->loc.col,
    Iris_LexerTokenKindToString(token->kind),
    Iris_As(i32_t, token->len), token->ptr
  );
}

Iris_Token* Iris_LexerConsumeToken(Iris_Module* module)
{
  Iris_Token* token = Iris_ArrayAt(module->lex.tokens, module->lex.tokens.iter);
  if(token->kind == TK_EOF) return Iris_ArrayAt(module->lex.tokens, module->lex.tokens.iter);
  module->lex.tokens.iter++;
  return token;
}

Iris_Token* Iris_LexerPickToken(Iris_Module* module, size_t offset)
{
  const size_t index = module->lex.tokens.iter + offset;
  Iris_Token* token = null;
  if(index >= module->lex.tokens.len) return Iris_ArrayAt(module->lex.tokens, module->lex.tokens.len);
  token = Iris_ArrayAt(module->lex.tokens, index);
  return token;
}

const char_t* Iris_LexerTokenKindToString(Iris_TokenKind type)
{
  switch(type) {
    case TK_IF:
    case TK_ELSE:
    case TK_ELIF:
    case TK_FOR:
    case TK_VAR:
    case TK_MUT:
    case TK_IMPRT:
    case TK_EXPRT:
    case TK_FOREIGN:
    case TK_STRCT:
    case TK_RET:
    case TK_FN:           return "Keyword";
    case TK_IDENT:        return "Ident";
    case TK_MODULE:       return "Module";
    case TK_TYPE:         return "Type";
    case TK_COMMA:        return ",";
    case TK_DOT:          return ".";
    case TK_LPAR:         return "(";   
    case TK_RPAR:         return ")";
    case TK_LBRACE:       return "{";
    case TK_RBRACE:       return "}";
    case TK_LSBRACKET:    return "[";
    case TK_RSBRACKET:    return "]";
    case TK_ASSIGN:       return "=";
    case TK_SEMI:         return ";";
    case TK_COLON:        return ":";
    case TK_NOT:          return "!";
    case TK_PLUS:         return "+";
    case TK_MINUS:        return "-";
    case TK_STAR:         return "*";
    case TK_DIV:          return "/";
    case TK_MOD:          return "%";
    case TK_EQ:           return "==";
    case TK_NEQ:          return "!=";
    case TK_EGT:          return ">=";
    case TK_ELT:          return "<=";
    case TK_GT:           return ">";
    case TK_LT:           return "<";
    case TK_AND:          return "&&";
    case TK_OR:           return "||";
    case TK_OPERSANT:     return "&";
    case TK_BIT_OR:       return "|";
    case TK_BIT_NOT:      return "~";
    case TK_BIT_XOR:      return "^";
    case TK_BIT_LSHT:     return "<<";
    case TK_BIT_RSHT:     return ">>";
    case TK_LIT_BOOL:     return "LitBool";
    case TK_LIT_INF:      return "LitInf";
    case TK_LIT_NAN:      return "LitNan";
    case TK_LIT_NIL:      return "LitNil";
    case TK_LIT_NUM:      return "LitNum";
    case TK_LIT_STR:      return "LitStr";
    case TK_EOF:          return "Eof";
    case TK_UNKNOWN:
    default:
      return "Unknown";
  }
}
