#include "iris/parser.h"

static Iris_Node* Iris_ParserParseStmtOrExpr(Iris_Parser* parser);
static Iris_Node* Iris_ParserParseBinExpr(Iris_Parser* parser, Iris_Scope* scope, i64_t min_bp);

#define Iris_ParserTKL(...) ((const Iris_TokenKind[]){ __VA_ARGS__, (Iris_TokenKind)TP_UNKNOWN })

#define Iris_ParserIs($token, $kind) (($token)->kind == $kind)
#define Iris_ParserIsOp($node, $op)  (($node)->op == $op)
#define Iris_ParserIsBinOp($kind)    ($kind != OP_REF && $kind != OP_REF && $kind != OP_DEREF && $kind != OP_NOT && $kind != OP_UNKNOWN)

static bool_t Iris_ParserIsFloat(const Iris_Token* token)
{
  if(*token->ptr == '.') return true;
  if(Iris_StrnCmp(token->ptr, "0x", 2)) return false;
  return memchr(token->ptr, '.', Iris_As(u64_t, token->len)) != null;
}

static bool_t Iris_ParserIsFnCall(Iris_Lexer* lex, const Iris_Token* ident)
{
  return Iris_ParserIs(ident, TK_IDENT) && !Iris_ParserIs(Iris_LexerPickToken(lex, 1), TK_LPAR);
}

static Iris_Token* Iris_ParserParseUntil(Iris_Parser* parser, const Iris_TokenKind* kinds)
{
  Iris_Token* token = Iris_LexerPickToken(parser->lex, 0);
  Iris_TokenKind kind = TK_UNKNOWN;

  if(!token) return null;
  if(token->kind == TK_EOF) return null;
  
  for(i64_t i = 0; (kind = kinds[i]); i++) if(token->kind == kind) return null;
  
  return token;
}

static i32_t Iris_ParserGetNumBase(const Iris_Token* token)
{
  if(Iris_StrnCmp(token->ptr, "0x", 2)) return 16;
  return 10;
}

static Iris_ParserCtx Iris_ParserSwitchCtx(Iris_Parser* parser, Iris_ParserCtx* ctx)
{
  Iris_ParserCtx curr_ctx = parser->ctx;
  parser->ctx = *ctx;
  return curr_ctx;
}

static void_t Iris_ParserRestoreCtx(Iris_Parser* parser, Iris_ParserCtx* ctx)
{
  parser->ctx = *ctx;
}

static Iris_FnDefStmt* Iris_ScopeGetFnDef(const Iris_Scope* scope, const char_t* name, i64_t len)
{
  Iris_Node* node = null;

  for(i64_t i = 0; i < scope->nodes.len; i++)
  {
    node = Iris_As(Iris_Node*, scope->nodes.buff[i]);
    if(node->kind == NODE_DEF_FN)
    {
      if(Iris_StrnCmp(node->as.fn_def.symbol.ptr, name, Iris_Max(node->as.fn_def.symbol.len, len))) return &node->as.fn_def;
    }
  }

  if(scope->parent) return Iris_ScopeGetFnDef(scope->parent, name, len);

  return null;
}

static Iris_VarStmt* Iris_ScopeGetVar(const Iris_Scope* scope, bool_t only_local, const char_t* name, i64_t len)
{
  Iris_Node* node = null;
  
  for(i64_t i = 0; i < scope->nodes.len; i++)
  {
    node = Iris_As(Iris_Node*, scope->nodes.buff[i]);
    if(node->kind == NODE_VAR)
    {
      if(Iris_StrnCmp(node->as.var.symbol.ptr, name, Iris_Max(node->as.var.symbol.len, len))) return &node->as.var;
    }
  }

  if(scope->parent && !only_local) return Iris_ScopeGetVar(scope->parent, only_local, name, len);

  return null;
}

static Iris_OpKind Iris_ParserTokenKindToOpKind(Iris_TokenKind kind)
{
  if(kind == TK_PLUS)       return OP_PLUS;
  if(kind == TK_MINUS)      return OP_MINUS;
  if(kind == TK_STAR)       return OP_MUL;
  if(kind == TK_DIV)        return OP_DIV;
  if(kind == TK_MOD)        return OP_MOD;
  if(kind == TK_ASSIGN)     return OP_ASSIGN;
  if(kind == TK_EQ)         return OP_EQ;
  if(kind == TK_NEQ)        return OP_NEQ;
  if(kind == TK_NOT)        return OP_NOT;
  if(kind == TK_GT)         return OP_GT;
  if(kind == TK_LT)         return OP_LT;
  if(kind == TK_EGT)        return OP_EGT;
  if(kind == TK_ELT)        return OP_ELT;
  if(kind == TK_AND)        return OP_AND;
  if(kind == TK_OR)         return OP_OR;
  if(kind == TK_BIT_OR)     return OP_BIT_OR;
  if(kind == TK_BIT_NOT)    return OP_BIT_NOT;
  if(kind == TK_BIT_XOR)    return OP_BIT_XOR;
  if(kind == TK_BIT_LSHT)   return OP_BIT_LSHT;
  if(kind == TK_BIT_RSHT)   return OP_BIT_RSHT;
  return OP_UNKNOWN;
}

static Iris_TypeKind Iris_ParserGetTypeKindFromTypename(const Iris_Token* token)
{
  if(token->kind == TK_IDENT)          return TP_STRCT;
  if(Iris_IsSomeToken(token, "bool"))  return TP_BOOL;
  if(Iris_IsSomeToken(token, "void"))  return TP_VOID;
  if(Iris_IsSomeToken(token, "i8"))    return TP_I8;
  if(Iris_IsSomeToken(token, "u8"))    return TP_U8;
  if(Iris_IsSomeToken(token, "i16"))   return TP_I16;
  if(Iris_IsSomeToken(token, "u16"))   return TP_U16;
  if(Iris_IsSomeToken(token, "i32"))   return TP_I32;
  if(Iris_IsSomeToken(token, "u32"))   return TP_U32;
  if(Iris_IsSomeToken(token, "i64"))   return TP_I64;
  if(Iris_IsSomeToken(token, "u64"))   return TP_U64;
  if(Iris_IsSomeToken(token, "f32"))   return TP_F32;
  if(Iris_IsSomeToken(token, "f64"))   return TP_F64;
  Iris_Panic("Unknown type name \"%.*s\"", token->len, token->ptr);
}

static i64_t Iris_ParserOpKindToBindPower(Iris_OpKind kind)
{
  if(kind == OP_ASSIGN)                         return 1;
  if(kind == OP_OR || kind == OP_AND)             return 2;
  if(kind == OP_EQ || kind == OP_NEQ ||
     kind == OP_EGT || kind == OP_ELT || 
     kind == OP_GT || kind == OP_LT)              return 3;
  if(kind == OP_AND || kind == OP_BIT_OR || 
     kind == OP_BIT_NOT || kind == OP_BIT_XOR || 
     kind == OP_BIT_LSHT || kind == OP_BIT_RSHT)  return 4;
  if(kind == OP_PLUS || kind == OP_MINUS)         return 5;
  if(kind == OP_MUL || kind == OP_DIV)            return 6;
  return -1;
}

static char_t* Iris_ParserTKLToString(const Iris_TokenKind* kinds)
{
  Iris_TokenKind kind = TK_UNKNOWN;
  char_t* message = malloc(1024);
  i64_t offset = 0;
  
  for(i64_t i = 0; (kind = kinds[i]) != TK_UNKNOWN; i++)
  {
    if(i > 0)
    {
      strncpy(message + offset, " or ", 5);
      offset += 5;
    }
   
    message[offset++] = '"';
    strcpy(message + offset, Iris_LexerTokenKindToString(kind));
    offset += strlen(Iris_LexerTokenKindToString(kind));
    message[offset++] = '"';
  }
  
  return message;
}

static Iris_Token* Iris_ParserExpectAndConsume(Iris_Lexer* lex, const Iris_TokenKind* kinds)
{
  Iris_Token* token = Iris_LexerConsumeToken(lex);
  Iris_TokenKind kind = -1;
  if(kinds) for(i64_t i = 0; (kind = kinds[i]) != -1; i++) if(token->kind == kinds[i]) return token;
  Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected %s but got \"%.*s\"", Iris_ParserTKLToString(kinds), token->len, token->ptr);
  return null;
}

static Iris_Token* Iris_ParserExpectAndPick(Iris_Lexer* lex, i64_t offset, const Iris_TokenKind* kinds)
{
  Iris_Token* token = Iris_LexerPickToken(lex, offset);
  Iris_TokenKind kind = -1;
  if(kinds) for(i64_t i = 0; (kind = kinds[i]) != -1; i++) if(token->kind == kinds[i]) return token;
  Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected %s but got \"%.*s\"", Iris_ParserTKLToString(kinds), token->len, token->ptr);
  return null;
}

static void_t Iris_ParserNodesNew(Iris_Nodes* nodes)
{
  Iris_ArrayNew(*nodes, IRIS_PARSER_DEF_ARR_CAP);
  if(!nodes->buff) Iris_Panic("could not allocate buffer for nodes buffer");
}

static void_t Iris_ParserNodesPush(Iris_Nodes* nodes, Iris_Node* node)
{
  if(!Iris_ArrayHasCap(*nodes)) Iris_ArrayRealloc(*nodes, nodes->cap * 2);
  if(!nodes->buff) Iris_Panic("could not expand nodes buffer");
  Iris_ArrayPush(*nodes, node);
}

static Iris_Node* Iris_ParserNewNode(Iris_Arena* arena, Iris_Location* loc, Iris_NodeKind kind)
{
  Iris_Node* node = Iris_ArenaAlloc(arena, sizeof(Iris_Node));
  if(!node) Iris_Panic("could not allocate memory for new node");
  node->kind = kind;
  node->loc = *loc;
  return node;
}

static Iris_Node* Iris_ParserNewBodyStmt(Iris_Arena* arena, Iris_Location* loc, Iris_Scope* parent_scope)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_BODY);
  
  node->as.body.scope.parent = parent_scope;
  node->as.body.memsize = 0;
  Iris_ArrayNew(node->as.body.nodes,       IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.body.nodes.buff)       Iris_Panic("could not allocate memory for body buffer");
  Iris_ArrayNew(node->as.body.scope.nodes, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.body.scope.nodes.buff) Iris_Panic("could not allocate memory for scope buffer");
  return node;
}

static Iris_Node* Iris_ParserNewFnDefStmt(Iris_Arena* arena, Iris_Token* name, Iris_Scope* parent_scope)
{
  Iris_Node* node = Iris_ParserNewNode(arena, &name->loc, NODE_DEF_FN);
  Iris_ArrayNew(node->as.fn_def.body.nodes,       IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.fn_def.body.nodes.buff)       Iris_Panic("could not allocate memory for body buffer");
  Iris_ArrayNew(node->as.fn_def.body.scope.nodes, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.fn_def.body.scope.nodes.buff) Iris_Panic("could not allocate memory for scope buffer");
  node->as.fn_def.ret_type.kind = TP_UNKNOWN;
  node->as.fn_def.args_count = 0;
  node->as.fn_def.symbol = *name;
  node->as.fn_def.body.scope.parent = parent_scope;
  return node;
}

static Iris_Node* Iris_ParserNewVarStmt(Iris_Arena* arena, Iris_Token* name, Iris_Type* type, i64_t offset, bool_t is_global)
{
  Iris_Node* node = Iris_ParserNewNode(arena, &name->loc, NODE_VAR);
  node->as.var.symbol = *name;
  node->as.var.offset = offset;
  node->as.var.val = null;
  node->as.var.type = *type;
  node->as.var.is_global = is_global;
  return node;
}

static Iris_Node* Iris_ParserNewIfStmt(Iris_Arena* arena, Iris_Location* loc, Iris_Scope* parent_scope)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_IF);
  node->as.branch.body.scope.parent = parent_scope;
  Iris_ArrayNew(node->as.branch.body.nodes,       IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.branch.body.nodes.buff)       Iris_Panic("could not allocate memory for body buffer");
  Iris_ArrayNew(node->as.branch.body.scope.nodes, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.branch.body.scope.nodes.buff) Iris_Panic("could not allocate memory for scope buffer");
  Iris_ArrayNew(node->as.branch.next_conds,       IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.branch.next_conds.buff)       Iris_Panic("could not allocate memory for next conditions buffer");
  return node;
}

static Iris_Node* Iris_ParserNewForStmt(Iris_Arena* arena, Iris_Location* loc, Iris_Scope* parent_scope)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_FOR);
  node->as.loop.init = null;
  node->as.loop.cond = null;
  node->as.loop.inc = null;
  node->as.loop.body.scope.parent = parent_scope;
  Iris_ArrayNew(node->as.loop.body.nodes,       IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.loop.body.nodes.buff)       Iris_Panic("could not allocate memory for body buffer");
  Iris_ArrayNew(node->as.loop.body.scope.nodes, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.loop.body.scope.nodes.buff) Iris_Panic("could not allocate memory for scope buffer");
  return node;
}

static Iris_Node* Iris_ParserNewLitExpr(Iris_Arena* arena, Iris_Location* loc, Iris_Type* type)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_LIT);
  node->as.lit.type = *type;
  return node;
}

static Iris_Node* Iris_ParserNewBinExpr(Iris_Arena* arena, Iris_Location* loc, Iris_Node* ls, Iris_OpKind op, Iris_Node* rs)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_BIN);
  node->as.bin.ls = ls;
  node->as.bin.rs = rs;
  node->as.bin.op = op;
  node->as.bin.type.kind = TP_UNKNOWN;
  return node;
}

static Iris_Node* Iris_ParserNewUnaryExpr(Iris_Arena* arena, Iris_Location* loc, Iris_OpKind op, Iris_Node* operand)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_UNARY);
  node->as.unary.op = op;
  node->as.unary.operand = operand;
  node->as.unary.type.kind = TP_UNKNOWN;
  return node;
}

static Iris_Node* Iris_ParserNewFnCallExpr(Iris_Arena* arena, Iris_Location* loc, Iris_Token* name)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_FN_CALL);
  node->as.fn_call.symbol = *name;
  Iris_ArrayNew(node->as.fn_call.nodes, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.fn_call.nodes.buff) Iris_Panic("could not allocate memory for function arguments buffer");
  return node;
}

static Iris_Node* Iris_ParserParsePrimaryExpr(Iris_Parser* parser, Iris_Scope* scope)
{
  Iris_Token* token = Iris_LexerPickToken(parser->lex, 0);
  Iris_Node* node = null;
  Iris_Node* child = null;
  char_t* str_num = null;
  Iris_VarStmt* var = null;
  Iris_Type type = {0};

  if(Iris_ParserIs(token, TK_LIT_NUM))
  {
    Iris_LexerConsumeToken(parser->lex);
    str_num = Iris_ArenaAlloc(parser->arena, token->len);
    strncpy(str_num, token->ptr, token->len);
    str_num[token->len] = '\0';
    if(Iris_ParserIsFloat(token)) type.kind = TP_F64;
    else                          type.kind = TP_I64;
    type.size = Iris_ParserGetSizeOfFromTypeKind(type.kind);
    node = Iris_ParserNewLitExpr(parser->arena, &token->loc, &type);
    if(type.kind == TP_I64) node->as.lit.as.num.i64 = strtoll(str_num, null, Iris_ParserGetNumBase(token));
    else                    node->as.lit.as.num.f64 = strtod(str_num, null);
  }
  else if(Iris_ParserIs(token, TK_LIT_BOOL))
  {
    Iris_LexerConsumeToken(parser->lex);
    type.kind = TP_BOOL;
    type.size = Iris_ParserGetSizeOfFromTypeKind(type.kind);
    node = Iris_ParserNewLitExpr(parser->arena, &token->loc, &type);
    node->as.lit.as.num.i64 = Iris_IsSomeToken(token, "true");
  }
  else if(Iris_ParserIs(token, TK_IDENT))
  {
    var = Iris_ScopeGetVar(scope, false, token->ptr, token->len);
    if(!var) Iris_Diagnostic(IRIS_ERR, IRIS_ERR_NOT_FOUND, &token->loc, "can not find \"%.*s\"", token->len, token->ptr);
    node = Iris_ParserNewNode(parser->arena, &token->loc, NODE_IDENT);
    node->as.var = *var;
    Iris_LexerConsumeToken(parser->lex);
  }
  else if(Iris_ParserIs(token, TK_LSBRACKET))
  {
    type.kind = TP_PTR;
    node = Iris_ParserNewLitExpr(parser->arena, &token->loc, &type);
    node->kind = NODE_LIT_ARR;
    Iris_ParserNodesNew(&node->as.lit.as.arr);
    Iris_LexerConsumeToken(parser->lex);
    while((token = Iris_ParserParseUntil(parser, Iris_ParserTKL(TK_RSBRACKET))))
    {
      child = Iris_ParserParseBinExpr(parser, scope, 0);
      Iris_ParserNodesPush(&node->as.lit.as.arr, child);
      if(Iris_LexerPickToken(parser->lex, 0)->kind == TK_COMMA) Iris_LexerConsumeToken(parser->lex);
    }
    Iris_LexerConsumeToken(parser->lex);
  }
  else if(Iris_ParserIs(token, TK_LPAR))
  {
    Iris_LexerConsumeToken(parser->lex);
    node = Iris_ParserParseBinExpr(parser, scope, 0);
    Iris_LexerConsumeToken(parser->lex);
  }

  return node;
}

static Iris_Node* Iris_ParserParseUnaryExpr(Iris_Parser* parser, Iris_Scope* scope)
{
  Iris_Token* token = Iris_LexerPickToken(parser->lex, 0);
  Iris_Node* node = null;
  Iris_OpKind op = OP_UNKNOWN;

  if(Iris_ParserIs(token, TK_NOT) || Iris_ParserIs(token, TK_OPERSANT) || Iris_ParserIs(token, TK_STAR) || Iris_ParserIs(token, TK_MINUS))
  {
    Iris_LexerConsumeToken(parser->lex);
    if(Iris_ParserIs(token, TK_NOT))
      op = Iris_ParserTokenKindToOpKind(token->kind);
    else if(Iris_ParserIs(token, TK_OPERSANT))
      op = OP_REF;
    else if(Iris_ParserIs(token, TK_STAR))
      op = OP_DEREF;
    else if(Iris_ParserIs(token, TK_MINUS))
      op = OP_NEG;
    node = Iris_ParserNewUnaryExpr(parser->arena, &token->loc, op, Iris_ParserParsePrimaryExpr(parser, scope));
  }
  else
    node = Iris_ParserParsePrimaryExpr(parser, scope);

  return node;
}

static Iris_Node* Iris_ParserParseBinExpr(Iris_Parser* parser, Iris_Scope* scope, i64_t min_bp)
{
  Iris_Node* ls = Iris_ParserParseUnaryExpr(parser, scope);
  Iris_Node* rs = null;
  Iris_Token* token = null;
  Iris_OpKind op = OP_UNKNOWN;
  i64_t curr_bp = 0;

  while((token = Iris_LexerPickToken(parser->lex, 0)))
  {
    op = Iris_ParserTokenKindToOpKind(token->kind);
    curr_bp = Iris_ParserOpKindToBindPower(op);
    if(curr_bp < min_bp) break;
    if(Iris_ParserIsBinOp(op))
    {
      Iris_LexerConsumeToken(parser->lex);
      rs = Iris_ParserParseBinExpr(parser, scope, curr_bp);
      ls = Iris_ParserNewBinExpr(parser->arena, &token->loc, ls, op, rs);
    }
  }

  return ls;
}

static Iris_Type Iris_ParserParseType(Iris_Parser* parser)
{
  Iris_Token* typename = Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_IDENT, TK_TYPE));
  Iris_Token* token = Iris_LexerPickToken(parser->lex, 0);
  Iris_TypeKind kind = TP_UNKNOWN;
  Iris_Type type = {0};

  type.kind = Iris_ParserGetTypeKindFromTypename(typename);
  if(Iris_ParserIs(token, TK_LSBRACKET) || Iris_ParserIs(token, TK_STAR))
  {
    kind = Iris_ParserGetTypeKindFromTypename(typename);
    if(token->kind == TK_LSBRACKET)
    {
      Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_LSBRACKET));
      Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_RSBRACKET));
    }
    else
      Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_STAR));
    type.kind = TP_PTR;
    type.as.base = Iris_ArenaAlloc(parser->arena, sizeof(Iris_Type));
    Iris_As(Iris_Type*, type.as.base)->kind = kind;
    Iris_As(Iris_Type*, type.as.base)->size = Iris_ParserGetSizeOfFromTypeKind(kind); 
  }

  type.size = Iris_ParserGetSizeOfFromTypeKind(type.kind);

  return type;
}

static void_t Iris_ParserParseBodyStmt(Iris_Parser* parser, const Iris_TokenKind* kinds)
{
  Iris_Token* token = null;
  Iris_Node* child = null;

  while((token = Iris_ParserParseUntil(parser, kinds)))
  {
    child = Iris_ParserParseStmtOrExpr(parser);
    if(child->kind == NODE_VAR || child->kind == NODE_DEF_FN) Iris_ParserNodesPush(&parser->ctx.local->scope.nodes, child);
    Iris_ParserNodesPush(&parser->ctx.local->nodes, child);
  }
}

static Iris_Node* Iris_ParserParseVarStmt(Iris_Parser* parser)
{
  Iris_Token* token = null;
  Iris_Node* node = null;
  Iris_Type type = {0};
  bool_t is_global = parser->ctx.fn ? false : true;

  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_VAR));
  token = Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_IDENT));
  if(Iris_ScopeGetVar(&parser->ctx.local->scope, true, token->ptr, token->len))
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_REDEFINED, &token->loc, "redefenition of \"%.*s\"", token->len, token->ptr);
  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_COLON));
  type = Iris_ParserParseType(parser);
  node = Iris_ParserNewVarStmt(parser->arena, token, &type, parser->ctx.global->memsize, is_global);
  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_ASSIGN));
  node->as.var.val = Iris_ParserParseBinExpr(parser, &parser->ctx.local->scope, 0);
  // Patching the var size and body memory size if static array is encountered.
  if(Iris_ParserIs(Iris_As(Iris_Node*, node->as.var.val), NODE_LIT_ARR))
    node->as.var.type.size = Iris_As(Iris_Node*, node->as.var.val)->as.lit.as.arr.len * Iris_As(Iris_Type*, type.as.base)->size;
  parser->ctx.global->memsize += node->as.var.type.size;

  return node;
}

static void_t Iris_ParserParseFnDefStmtArgs(Iris_Parser* parser)
{
  Iris_Node* arg = null;
  Iris_Token* token = null;
  Iris_Type type = {0};

  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_LPAR));
  while(Iris_ParserParseUntil(parser, Iris_ParserTKL(TK_RPAR)))
  {
    parser->ctx.fn->args_count++;
    Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_IDENT));
    Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_COLON));
    type = Iris_ParserParseType(parser);
    arg = Iris_ParserNewVarStmt(parser->arena, token, &type, parser->ctx.fn->body.memsize, false);
    parser->ctx.fn->body.memsize += type.size;
    Iris_ParserNodesPush(&parser->ctx.local->nodes, arg);
    Iris_ParserNodesPush(&parser->ctx.local->scope.nodes, arg);
    if(Iris_ParserIs(Iris_LexerPickToken(parser->lex, 0), TK_COMMA))
    {
      Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_COMMA));
      Iris_ParserExpectAndPick(parser->lex, 0, Iris_ParserTKL(TK_IDENT));
    }
    else
      Iris_ParserExpectAndPick(parser->lex, 0, Iris_ParserTKL(TK_RPAR));
  }

  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_RPAR));
  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_COLON));
  parser->ctx.fn->ret_type = Iris_ParserParseType(parser);
}

static void_t Iris_ParserParseFnDefStmtBody(Iris_Parser* parser)
{
  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_LBRACE));
  Iris_ParserParseBodyStmt(parser, Iris_ParserTKL(TK_RBRACE));
  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_RBRACE));
}

static Iris_Node* Iris_ParserParseFnDefStmt(Iris_Parser* parser)
{
  Iris_Token* token = null;
  Iris_Node* node = null;
  Iris_ParserCtx ctx = {0};

  Iris_LexerConsumeToken(parser->lex);
  token = Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_IDENT));
  if(Iris_ScopeGetFnDef(&parser->ctx.local->scope, token->ptr, token->len))
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_REDEFINED, &token->loc, "redefenition of \"%.*s\"", token->len, token->ptr);
  node = Iris_ParserNewFnDefStmt(parser->arena, token, &parser->ctx.local->scope);
  node->as.fn_def.body.memsize += 32;
  ctx.fn = &node->as.fn_def;
  ctx.global = &node->as.fn_def.body;
  ctx.local = &node->as.fn_def.body;
  ctx = Iris_ParserSwitchCtx(parser, &ctx);
  Iris_ParserParseFnDefStmtArgs(parser);
  Iris_ParserParseFnDefStmtBody(parser);
  Iris_ParserRestoreCtx(parser, &ctx);

  return node;
}

static Iris_Node* Iris_ParserParseElse(Iris_Parser* parser)
{
  Iris_Token* token = Iris_LexerPickToken(parser->lex, 0);
  Iris_Node* node;
  Iris_ParserCtx ctx = {0};

  token = Iris_LexerConsumeToken(parser->lex);
  node = Iris_ParserNewIfStmt(parser->arena, &token->loc, &parser->ctx.local->scope);
  node->as.branch.cond = token->kind == TK_ELSE ? null : Iris_ParserParseBinExpr(parser, &parser->ctx.local->scope, 0);
  ctx.fn = parser->ctx.fn;
  ctx.global = parser->ctx.global;
  ctx.local = &node->as.branch.body;
  ctx = Iris_ParserSwitchCtx(parser, &ctx);
  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_LBRACE));
  Iris_ParserParseBodyStmt(parser, Iris_ParserTKL(TK_RBRACE));
  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_RBRACE));
  Iris_ParserRestoreCtx(parser, &ctx);

  return node;
}

static Iris_Node* Iris_ParserParseIfStmt(Iris_Parser* parser)
{
  Iris_Token* token = null;
  Iris_Node* node = null;
  Iris_ParserCtx ctx = {0};

  token = Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_IF));
  node = Iris_ParserNewIfStmt(parser->arena, &token->loc, &parser->ctx.local->scope);
  node->as.branch.cond = Iris_ParserParseBinExpr(parser, &parser->ctx.local->scope, 0);
  ctx.local = &node->as.branch.body;
  ctx.global = parser->ctx.global;
  ctx.fn = parser->ctx.fn;
  ctx = Iris_ParserSwitchCtx(parser, &ctx);
  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_COLON));

  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_LBRACE));
  Iris_ParserParseBodyStmt(parser, Iris_ParserTKL(TK_RBRACE));
  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_RBRACE));
  
  while((token = Iris_LexerPickToken(parser->lex, 0)) && (token->kind == TK_ELIF || token->kind == TK_ELSE))
    Iris_ParserNodesPush(&node->as.branch.next_conds, Iris_ParserParseElse(parser));
  
  Iris_ParserRestoreCtx(parser, &ctx);

  return node;
}

static Iris_Node* Iris_ParserParseForStmt(Iris_Parser* parser)
{
  Iris_Token* token = null;
  Iris_Node* node = null;
  Iris_ParserCtx ctx = {0};

  token = Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_FOR));
  node = Iris_ParserNewForStmt(parser->arena, &token->loc, &parser->ctx.local->scope);
  
  ctx.local = &node->as.loop.body;
  ctx.fn = parser->ctx.fn;
  ctx.global = parser->ctx.global;
  ctx = Iris_ParserSwitchCtx(parser, &ctx);

  token = Iris_LexerPickToken(parser->lex, 0);
  node->as.loop.init = Iris_ParserParseStmtOrExpr(parser);
  if(node->as.loop.init)
  {
    if(!Iris_ParserIs(Iris_As(Iris_Node*, node->as.loop.init), NODE_VAR))
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected var statement but got \"%s\"", Iris_ParserNodeKindToString(Iris_As(Iris_Node*, node->as.loop.init)->kind));
    Iris_ParserNodesPush(&parser->ctx.local->scope.nodes, node->as.loop.init);
  }
  
  node->as.loop.cond = Iris_ParserParseBinExpr(parser, &parser->ctx.local->scope, 0);
  token = Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_SEMI));
  
  node->as.loop.inc = Iris_ParserParseBinExpr(parser, &parser->ctx.local->scope, 0);
  if(node->as.loop.inc)
  {
    if(!Iris_ParserIs(Iris_As(Iris_Node*, node->as.loop.inc), NODE_BIN))                                                                       
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected assign expression but got \"%s\"", Iris_ParserNodeKindToString(Iris_As(Iris_Node*, node->as.loop.inc)->kind));
    else if(Iris_ParserIs(Iris_As(Iris_Node*, node->as.loop.inc), NODE_BIN) && !Iris_ParserIsOp(&Iris_As(Iris_Node*, node->as.loop.inc)->as.bin, OP_ASSIGN))
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected assign expression bug got \"%s\"", Iris_ParserOpKindToString(Iris_As(Iris_Node*, node->as.loop.inc)->as.bin.op));
  }
  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_SEMI));

  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_LBRACE));
  Iris_ParserParseBodyStmt(parser, Iris_ParserTKL(TK_RBRACE));
  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_RBRACE));
  Iris_ParserRestoreCtx(parser, &ctx);

  return node;
}

static Iris_Node* Iris_ParserParseRetStmt(Iris_Parser* parser)
{
  Iris_Node* node = null;
  Iris_Token* token = Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_RET));
  node = Iris_ParserNewNode(parser->arena, &token->loc, NODE_RET);
  node->as.ret = Iris_ParserParseBinExpr(parser, &parser->ctx.fn->body.scope, 0);
  
  return node;
}

static Iris_Node* Iris_ParserParseStmtOrExpr(Iris_Parser* parser)
{
  Iris_Token* token = Iris_LexerPickToken(parser->lex, 0);
  Iris_Node* node = null;

  if(Iris_ParserIs(token, TK_FN))
    return Iris_ParserParseFnDefStmt(parser);
  else if(Iris_ParserIs(token, TK_IF) || Iris_ParserIs(token, TK_ELIF) || Iris_ParserIs(token, TK_ELSE))
    return Iris_ParserParseIfStmt(parser);
  else if(Iris_ParserIs(token, TK_FOR))
    return Iris_ParserParseForStmt(parser);
  else if(Iris_ParserIs(token, TK_VAR))
    node = Iris_ParserParseVarStmt(parser);
  else if(Iris_ParserIs(token, TK_RET))
    node = Iris_ParserParseRetStmt(parser);
  else
    node = Iris_ParserParseBinExpr(parser, &parser->ctx.local->scope, 0);
  Iris_ParserExpectAndConsume(parser->lex, Iris_ParserTKL(TK_SEMI));
  
  return node;
}

void_t Iris_ParserNew(Iris_Parser* parser, Iris_Lexer* lex)
{
  parser->arena = Iris_ArenaNew(IRIS_PARSER_DEF_ARENA_SIZE);
  if(!parser->arena) Iris_Panic("could not allocate arena for parser");
  parser->lex = lex;
  parser->root = null;
  parser->ctx.fn = null;
  parser->ctx.global = null;
}

void_t Iris_ParserDestroy(Iris_Parser* parser)
{
  Iris_ArenaFree(parser->arena);
  parser->lex = null;
  parser->arena = null;
  parser->root = null;
  parser->ctx.fn = null;
  parser->ctx.global = null;
}

void_t Iris_ParserParse(Iris_Parser* parser)
{
  Iris_Location loc = { .col = 0, .row = 0, .path = parser->lex->src.path };
  Iris_Node* node = Iris_ParserNewBodyStmt(parser->arena, &loc, null);
  Iris_ParserCtx ctx = {0};
  
  ctx.fn = null;
  ctx.global = &node->as.body;
  ctx.local = &node->as.body;

  ctx = Iris_ParserSwitchCtx(parser, &ctx);
  Iris_ParserParseBodyStmt(parser, Iris_ParserTKL(TK_EOF));
  Iris_ParserRestoreCtx(parser, &ctx);
  parser->root = node;
}

void_t Iris_ParserDump(const Iris_Node* node)
{
  const i32_t depth_step = 2;
  static i32_t depth = 0;

  printf(IRIS_ANSI_DIM "%*s%s" IRIS_ANSI_RES ": ", depth, "", Iris_ParserNodeKindToString(node->kind));

  switch(node->kind)
  {
    case NODE_DEF_FN:
    {
      printf("%.*s(argc: %li blksz: %li scpsz: %li)\n", 
        (i32_t)node->as.fn_def.symbol.len, node->as.fn_def.symbol.ptr, 
        node->as.fn_def.args_count,
        node->as.fn_def.body.nodes.len, node->as.fn_def.body.scope.nodes.len);
      depth += depth_step;
      for(i64_t i = 0; i < node->as.fn_def.body.nodes.len; i++) Iris_ParserDump(node->as.fn_def.body.nodes.buff[i]);
      depth -= depth_step;
    } break;
    case NODE_FN_CALL:
    {
      printf("%.*s\n", (i32_t)node->as.fn_call.symbol.len, node->as.fn_call.symbol.ptr);
      depth += depth_step;
      for(i64_t i = 0; i < node->as.fn_call.nodes.len; i++) Iris_ParserDump(node->as.fn_call.nodes.buff[i]);
      depth -= depth_step;
    } break;
    case NODE_BODY:
    {
      printf("%li\n", node->as.body.nodes.len);
      depth += depth_step;
      for(i64_t i = 0; i < node->as.body.nodes.len; i++) Iris_ParserDump(node->as.body.nodes.buff[i]);
      depth -= depth_step;
    } break;
    case NODE_VAR:
    {
      printf("%.*s[%li]\n", (i32_t)node->as.var.symbol.len, node->as.var.symbol.ptr, node->as.var.offset);
      if(node->as.var.val)
      {
        depth += depth_step;
        Iris_ParserDump(node->as.var.val);
        depth -= depth_step;
      }
    } break;
    case NODE_RET:
    {
      printf("\n");
      if(node->as.ret)
      {
        depth += depth_step;
        Iris_ParserDump(node->as.ret);
        depth -= depth_step;
      }
    } break;
    case NODE_IF:
    {
      Iris_Node* tmp = null;
      printf("\n", null);
      depth += depth_step;
      Iris_ParserDump(node->as.branch.cond);
      depth -= depth_step;
      depth += depth_step;
      for(i64_t i = 0; i < node->as.branch.body.nodes.len; i++) Iris_ParserDump(node->as.branch.body.nodes.buff[i]);
      depth -= depth_step;
      for(i64_t i = 0; i < node->as.branch.next_conds.len; i++)
      {
        tmp = node->as.branch.next_conds.buff[i];
        if(tmp->as.branch.cond)
        {
          depth += depth_step;
          Iris_ParserDump(tmp->as.branch.cond);
          depth -= depth_step;
        }
          
        printf(IRIS_ANSI_DIM "%*s%s" IRIS_ANSI_RES ": ", depth, "", Iris_ParserNodeKindToString(tmp->kind));
        printf("\n");
        depth += depth_step;
        for(i64_t j = 0; j < tmp->as.branch.body.nodes.len; j++) Iris_ParserDump(tmp->as.branch.body.nodes.buff[j]);
        depth -= depth_step;
      }
    } break;
    case NODE_FOR:
    {
      printf("\n", null);
      depth += depth_step;
      if(node->as.loop.init) Iris_ParserDump(node->as.loop.init);
      depth -= depth_step;
      depth += depth_step;
      if(node->as.loop.cond) Iris_ParserDump(node->as.loop.cond);
      depth -= depth_step;
      depth += depth_step;
      if(node->as.loop.inc) Iris_ParserDump(node->as.loop.inc);
      depth -= depth_step;
      depth += depth_step;
      for(i64_t i = 0; i < node->as.loop.body.nodes.len; i++) Iris_ParserDump(node->as.loop.body.nodes.buff[i]);
      depth -= depth_step;
    } break;
    case NODE_BIN:
    {
      printf("%s\n", Iris_ParserOpKindToString(node->as.bin.op));
      depth += depth_step;
      Iris_ParserDump(node->as.bin.ls);
      depth -= depth_step;
      depth += depth_step;
      Iris_ParserDump(node->as.bin.rs);
      depth -= depth_step;
    } break;
    case NODE_UNARY:
    {
      printf("%s\n", Iris_ParserOpKindToString(node->as.unary.op));
      depth += depth_step;
      Iris_ParserDump(node->as.unary.operand);
      depth -= depth_step;
    } break;
    case NODE_IDENT:
    {
      printf("%.*s[%li]\n", (i32_t)node->as.var.symbol.len, node->as.var.symbol.ptr, node->as.var.offset);
    } break;
    case NODE_LIT:
    {
      if(node->as.lit.type.kind == TP_I64 || node->as.lit.type.kind == TP_BOOL) printf("%li\n", node->as.lit.as.num.i64);
      else if(node->as.lit.type.kind == TP_F64)                          printf("%.2f\n", node->as.lit.as.num.f64);
    } break;
    case NODE_LIT_ARR:
    {
      printf("\n");
      for(i64_t i = 0; i < node->as.lit.as.arr.len; i++)
      {
        depth += depth_step;
        Iris_ParserDump(node->as.lit.as.arr.buff[i]);
        depth -= depth_step;
       }
    } break;
    case NODE_UNKNOWN:
    default:
      printf("\n");
  }
}

const char_t* Iris_ParserNodeKindToString(Iris_NodeKind kind)
{
  switch(kind) 
  {
    case NODE_BODY:    return "Body";
    case NODE_DEF_FN:  return "DefFn";
    case NODE_VAR:     return "Var";
    case NODE_RET:     return "Ret";
    case NODE_IF:      return "If";
    case NODE_FOR:     return "For";
    case NODE_BIN:     return "Bin";
    case NODE_UNARY:   return "Unary"; 
    case NODE_FN_CALL: return "CallFn";
    case NODE_LIT_ARR: return "LitArr";
    case NODE_IDENT:   return "Ident";
    case NODE_LIT:     return "Lit";
    case NODE_UNKNOWN:
    default:
      return "Unknown";
  }
}

const char_t* Iris_ParserOpKindToString(Iris_OpKind kind)
{
  switch(kind)
  {
    case OP_PLUS:     return "+";
    case OP_MINUS:    return "-";
    case OP_MUL:      return "*";
    case OP_DIV:      return "/";
    case OP_MOD:      return "%";
    case OP_ASSIGN:   return "=";
    case OP_NEG:      return "-";
    case OP_EQ:       return "==";
    case OP_NEQ:      return "!=";
    case OP_EGT:      return ">=";
    case OP_ELT:      return "<=";
    case OP_GT:       return ">";
    case OP_LT:       return "<";
    case OP_NOT:      return "!";
    case OP_AND:      return "&&";
    case OP_OR:       return "||";
    case OP_DEREF:    return "*";
    case OP_REF:      return "&";
    case OP_BIT_AND:  return "&";
    case OP_BIT_OR:   return "|";
    case OP_BIT_NOT:  return "~";
    case OP_BIT_XOR:  return "^";
    case OP_BIT_LSHT: return "<<";
    case OP_BIT_RSHT: return ">>";
    case OP_UNKNOWN:
    default:
      return "Unknown";
  }
}

const char_t* Iris_ParserTypeKindToString(Iris_TypeKind kind)
{
  switch(kind)
  {
    case TP_VOID:  return "void";
    case TP_BOOL:  return "bool";
    case TP_U8:    return "u8";
    case TP_U16:   return "u16";
    case TP_U32:   return "u32";
    case TP_U64:   return "u64";
    case TP_I8:    return "i8";
    case TP_I16:   return "i16";
    case TP_I32:   return "i32";
    case TP_I64:   return "i64";
    case TP_F32:   return "f32";
    case TP_F64:   return "f64";
    case TP_PTR:   return "ptr";
    case TP_STRCT: return "strct";
    case TP_UNKNOWN:
    default:
      return "Unknown";
  }
}

i64_t Iris_ParserGetSizeOfFromTypeKind(Iris_TypeKind kind)
{
  switch(kind)
  {
    case TP_VOID:
    case TP_STRCT:  return 0;
    case TP_BOOL:
    case TP_I8:
    case TP_U8:     return 1;
    case TP_I16:
    case TP_U16:    return 2;
    case TP_I32:
    case TP_U32:    return 4;
    case TP_I64:
    case TP_U64:    return 8;
    case TP_F32:    return 4;
    case TP_F64:    return 8;
    case TP_PTR:    return 8;
    case TP_UNKNOWN:
    default:
      Iris_Panic("Unknown type kind \"%s\"", Iris_ParserTypeKindToString(kind));
  }
}
