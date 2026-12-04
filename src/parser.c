#include "iris/parser.h"
#include "iris/iris.h"
#include "iris/lexer.h"
#include "iris/typedef.h"
#include "iris/utils.h"

static Iris_Node* Iris_ParserParseStmtOrExpr(Iris* iris, Iris_Module* module);
static Iris_Node* Iris_ParserParseBinExpr(Iris* iris, Iris_Module* module, Iris_Scope* scope, i8_t min_bp);

#define Iris_ParserTKL(...) ((const Iris_TokenKind[]){ __VA_ARGS__, (Iris_TokenKind)TP_UNKNOWN })
// TODO: Move into utils.h
#define Iris_ParserIs($token, $kind) (($token)->kind == $kind)
#define Iris_ParserIsOp($node, $op)  (($node)->op == $op)
#define Iris_ParserIsBinOp($kind)    ($kind != OP_REF && $kind != OP_REF && $kind != OP_DEREF && $kind != OP_NOT && $kind != OP_UNKNOWN)

static bool_t Iris_ParserIsFloat(const Iris_Token* token)
{
  if(*token->ptr == '.') return true;
  if(Iris_StrnCmp(token->ptr, "0x", 2)) return false;
  return memchr(token->ptr, '.', token->len) != null;
}

static bool_t Iris_ParserIsFnCall(Iris_Module* module)
{
  return Iris_ParserIs(Iris_LexerPickToken(module, 0), TK_IDENT) && Iris_ParserIs(Iris_LexerPickToken(module, 1), TK_LPAR);
}

static bool_t Iris_ParserIsMemberAccess(Iris_Module* module, const Iris_Token* ident)
{
  return Iris_ParserIs(ident, TK_IDENT) && Iris_ParserIs(Iris_LexerPickToken(module, 1), TK_COLON);
}

static Iris_Token* Iris_ParserParseUntil(Iris_Module* module, const Iris_TokenKind* kinds)
{
  Iris_Token* token = Iris_LexerPickToken(module, 0);
  Iris_TokenKind kind = TK_UNKNOWN;

  if(!token) return null;
  if(token->kind == TK_EOF) return null;
 
  for(size_t i = 0; (kind = kinds[i]) != -1; i++) if(token->kind == kind) return null;
  
  return token;
}


static i32_t Iris_ParserGetNumBase(const Iris_Token* token)
{
  if(Iris_StrnCmp(token->ptr, "0x", 2)) return 16;
  return 10;
}

static Iris_ParserCtx Iris_ParserSwitchCtx(Iris_Module* module, Iris_ParserCtx* ctx)
{
  Iris_ParserCtx curr_ctx = module->parser.ctx;
  module->parser.ctx = *ctx;
  return curr_ctx;
}

static void_t Iris_ParserRestoreCtx(Iris_Module* module, Iris_ParserCtx* ctx)
{
  module->parser.ctx = *ctx;
}

static Iris_StrctMember* Iris_ParserStrctGetMember(const Iris_StrctLit* strct, const Iris_Token* symbol)
{
  Iris_StrctMember* member = {0};

  for(size_t i = 0; i < strct->len; i++)
  {
    member = &strct->buff[i];
    if(Iris_StrnCmp(member->symbol.buff, symbol->ptr, Iris_Max(member->symbol.len, symbol->len))) return member;
  }

  return null;
}

static Iris_Node* Iris_ParserScopeGet(const Iris_Scope* scope, const char_t* name, size_t len, Iris_NodeKind kind)
{
  Iris_Node* node = null;

  for(size_t i = 0; i < scope->nodes.len; i++)
  {
    node = scope->nodes.buff[i];

    if(node->kind == kind)
    {
      if(kind == NODE_DEF_FN && Iris_StrnCmp(node->as.fn_def.symbol.buff, name, Iris_Max(node->as.fn_def.symbol.len, len))) 
        return node;
      else if(kind == NODE_VAR && Iris_StrnCmp(node->as.var.symbol.buff, name, Iris_Max(node->as.var.symbol.len, len)))
        return node;
    }
  }

  if(scope->parent) return Iris_ParserScopeGet(scope->parent, name, len, kind);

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

static const char_t* Iris_ParserUnresolvedKindToString(Iris_UnresolvedKind kind)
{
  switch(kind)
  {
    case UNRESOLVED_ACCESS:     return "Unresolved Access";
    case UNRESOLVED_NAMESPACE:  return "Unresolved Namespace";
    case UNRESOLVED_TYPE:       return "Unresolved Type";
    case UNRESOLVED_SYMBOL:     return "Unresolved Symbol";
    case UNRESOLVED_UNKNONW:
    default:
      return "Unresolved Unknown";
  }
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
  Iris_Panic("Unknown type name \"%.*s\"", Iris_As(i32_t, token->len), token->ptr);
}

static i8_t Iris_ParserOpKindToBindPower(Iris_OpKind kind)
{
  if(kind == OP_ASSIGN)                           return 1;
  if(kind == OP_OR || kind == OP_AND)             return 2;
  if(kind == OP_EQ || kind == OP_NEQ ||
     kind == OP_EGT || kind == OP_ELT || 
     kind == OP_GT || kind == OP_LT)              return 3;
  if(kind == OP_BIT_NOT || kind == OP_BIT_XOR ||
     kind == OP_BIT_LSHT || kind == OP_BIT_RSHT)  return 4;
  if(kind == OP_PLUS || kind == OP_MINUS)         return 5;
  if(kind == OP_MUL || kind == OP_DIV)            return 6;
  return -1;
}

static char_t* Iris_ParserTKLToString(const Iris_TokenKind* kinds)
{
  static char_t message[1024] = {0};
  size_t offset = 0;
  Iris_TokenKind kind = TK_UNKNOWN;
  
  for(size_t i = 0; (kind = kinds[i]) != TK_UNKNOWN; i++)
  {
    if(i > 0)
    {
      strncpy(message + offset, " or ", 4);
      offset += 4;
    }
   
    message[offset++] = '"';
    strcpy(message + offset, Iris_LexerTokenKindToString(kind));
    offset += strlen(Iris_LexerTokenKindToString(kind));
    message[offset++] = '"';
  }
  
  return message;
}

static Iris_String Iris_ParserTokenToString(Iris_Arena* arena, Iris_Token* token)
{
  Iris_String str = {0};

  str.len = token->len;
  str.cap = token->len;
  str.buff = Iris_ArenaAlloc(arena, token->len);
  strncpy(str.buff, token->ptr, token->len);

  return str;
}

static Iris_String Iris_ParserTokenToImprtName(Iris* iris, Iris_Token* token)
{
  Iris_String name = {0};
  char_t* tmp = token->ptr;
  size_t i = 0;

  for(i = token->len; tmp[i] != '/' && i != 0; i--);
  i = Iris_Max(i, 0);
  if(tmp[i] == '/') i++;

  name.len = token->len - i;
  name.cap = name.len;
  name.buff = Iris_ArenaAlloc(iris->mem, name.len);
  strncpy(name.buff, token->ptr + i, name.len);
 
  return name;
}

static Iris_Token* Iris_ParserExpectAndConsume(Iris_Module* module, const Iris_TokenKind* kinds)
{
  Iris_Token* token = Iris_LexerConsumeToken(module);
  Iris_TokenKind kind = -1;
  
  if(kinds) for(size_t i = 0; (kind = kinds[i]) != -1; i++) if(token->kind == kinds[i]) return token;
  
  if(token->kind == TK_EOF)
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected %s but got \"%s\"", Iris_ParserTKLToString(kinds), Iris_LexerTokenKindToString(token->kind));
  else
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected %s but got \"%.*s\"", Iris_ParserTKLToString(kinds), Iris_As(i32_t, token->len), token->ptr);
  
  return null;
}

static Iris_Token* Iris_ParserExpectAndPick(Iris_Module* module, size_t offset, const Iris_TokenKind* kinds)
{
  Iris_Token* token = Iris_LexerPickToken(module, offset);
  Iris_TokenKind kind = -1;
  
  if(kinds) for(size_t i = 0; (kind = kinds[i]) != -1; i++) if(token->kind == kinds[i]) return token;
  
  if(token->kind == TK_EOF)
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected %s but got \"%s\"", Iris_ParserTKLToString(kinds), Iris_LexerTokenKindToString(token->kind));
  else
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected %s but got \"%.*s\"", Iris_ParserTKLToString(kinds), Iris_As(i32_t, token->len), token->ptr);
  
  return null;
}

static void_t Iris_ParserSynchronize(Iris_Module* module, Iris_NodeKind kind)
{
  Iris_Token* token = null;

  if(kind == NODE_MEMBER_ACCESS)
  {
    while((token = Iris_LexerPickToken(module, 0)) && 
          (token->kind == TK_IDENT || token->kind == TK_COLON || token->kind == TK_LPAR))
    {
      if(token->kind == TK_LPAR)
        Iris_ParserSynchronize(module, NODE_FN_CALL);
      else
        Iris_LexerConsumeToken(module);
    }
  }
  else if(kind == NODE_FN_CALL)
  {
    Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LPAR));
    while((token = Iris_LexerPickToken(module, 0)) && (token->kind != TK_RPAR))
    {
      if(token->kind == TK_LPAR)
        Iris_ParserSynchronize(module, NODE_FN_CALL);
      else
        Iris_LexerConsumeToken(module);
    }
    Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RPAR));
  }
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

static Iris_Node* Iris_ParserNewImprtStmt(Iris_Arena* arena, Iris_Location* loc, Iris_String* path, ptr_t var, Iris_ImprtKind kind)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_IMPRT);
  node->as.imprt.kind = kind;
  node->as.imprt.path = *path;
  node->as.imprt.var = var;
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
  node->as.fn_def.symbol = Iris_ParserTokenToString(arena, name);
  node->as.fn_def.body.scope.parent = parent_scope;
  return node;
}

static Iris_Node* Iris_ParserNewNativeStmt(Iris_Arena* arena, Iris_Location* loc, Iris_Token* path)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_FOREIGN);
  node->as.foreign.path = Iris_ParserTokenToString(arena, path);
  Iris_ArrayNew(node->as.foreign.nodes, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.foreign.nodes.buff) Iris_Panic("could not allocate memory for nodes buffer");
  return node;
}

static Iris_Node* Iris_ParserNewVarStmtString(Iris_Arena* arena, Iris_Location* loc, Iris_String* name, Iris_Type* type, bool_t is_global)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_VAR);
  
  node->as.var.symbol = *name;
  node->as.var.offset = 0;
  node->as.var.val = null;
  node->as.var.is_global = !!is_global;
  
  if(type) node->as.var.type = *type;

  return node;
}

static Iris_Node* Iris_ParserNewVarStmt(Iris_Arena* arena, Iris_Token* name, Iris_Type* type, size_t offset, bool_t is_global)
{
  Iris_Node* node = Iris_ParserNewNode(arena, &name->loc, NODE_VAR);
  
  node->as.var.symbol = Iris_ParserTokenToString(arena, name);
  node->as.var.offset = offset;
  node->as.var.val = null;
  node->as.var.is_global = !!is_global;
  if(type) node->as.var.type = *type;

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

static Iris_Node* Iris_ParserNewLitExpr(Iris_Arena* arena, Iris_Location* loc, Iris_Type* type, Iris_NodeKind kind)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, kind);
  
  if(type) node->as.lit.type = *type;

  if(kind == NODE_LIT_STRCT)
  {
    Iris_ArrayNew(node->as.lit.as.strct, IRIS_PARSER_DEF_ARR_CAP);
    if(!node->as.lit.as.strct.buff) Iris_Panic("could not allocate memory for struct members buffer");
    node->as.lit.as.strct.size = 0;
  }

  return node;
}

static Iris_Node* Iris_ParserNewMemberAccessExpr(Iris_Arena* arena, Iris_Location* loc, Iris_StrctMember* member)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_MEMBER_ACCESS);
  node->as.member_access.val = null;
  if(member) node->as.member_access.member = *member;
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
  node->as.fn_call.symbol = Iris_ParserTokenToString(arena, name);
  Iris_ArrayNew(node->as.fn_call.nodes, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.fn_call.nodes.buff) Iris_Panic("could not allocate memory for function arguments buffer");
  return node;
}

static Iris_Node* Iris_ParserParseFnCallExpr(Iris* iris, Iris_Module* module)
{
  Iris_Node* child = null;
  Iris_Token* token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));
  Iris_Node* node = Iris_ParserNewFnCallExpr(iris->mem, &token->loc, token);

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LPAR));
  while(Iris_ParserParseUntil(module, Iris_ParserTKL(TK_RPAR)))
  {
    child = Iris_ParserParseBinExpr(iris, module, &module->parser.ctx.local->scope, 0);
    Iris_ParserNodesPush(&node->as.fn_call.nodes, child);
    if(Iris_LexerPickToken(module, 0)->kind == TK_COMMA) Iris_LexerConsumeToken(module);
  }
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RPAR));
  
  return node;
}

// TODO: Add access to nested members.
static Iris_Node* Iris_ParserParseMemberAccess(Iris* iris, Iris_Module* module)
{
  Iris_Node* node = null;
  Iris_Token* token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));
  Iris_Node* var = Iris_ParserScopeGet(&module->parser.ctx.local->scope, token->ptr, token->len, NODE_VAR);
  Iris_StrctMember* member = null;

  if(!var)
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_NOT_FOUND, &token->loc, "could not find struct \"%.*s\"", Iris_As(i32_t, token->len), token->ptr);

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_COLON));

  if(Iris_As(Iris_Node*, var->as.var.val)->unresolved.kind == UNRESOLVED_NAMESPACE)
  {
    token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));
    node = Iris_ParserNewMemberAccessExpr(iris->mem, &token->loc, null);
    node->unresolved.kind = UNRESOLVED_ACCESS;
    node->unresolved.index = module->lex.tokens.iter - 3;
    Iris_ParserSynchronize(module, NODE_MEMBER_ACCESS);
  }
  else if(Iris_ParserIsFnCall(module))
  {
    token = Iris_ParserExpectAndPick(module, 0, Iris_ParserTKL(TK_IDENT));
    member = Iris_ParserStrctGetMember(&Iris_As(Iris_Node*, var->as.var.val)->as.lit.as.strct, token);
    
    if(!member)
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_NOT_FOUND, &token->loc, "could not find struct function \"%.*s\"", Iris_As(i32_t, token->len), token->ptr);
    
    node = Iris_ParserNewMemberAccessExpr(iris->mem, &token->loc, member);
    node->as.member_access.val = Iris_ParserParseFnCallExpr(iris, module);
  }
  else
  {
    token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));
    member = Iris_ParserStrctGetMember(&Iris_As(Iris_Node*, var->as.var.val)->as.lit.as.strct, token);

    if(!member)
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_NOT_FOUND, &token->loc, "could not find struct member \"%.*s\"", Iris_As(i32_t, token->len), token->ptr);
    
    node = Iris_ParserNewMemberAccessExpr(iris->mem, &token->loc, member);
  }

  return node;
}

static Iris_Node* Iris_ParserParsePrimaryExpr(Iris* iris, Iris_Module* module, Iris_Scope* scope)
{
  Iris_Token* token = Iris_LexerPickToken(module, 0);
  Iris_Node* node = null;
  Iris_Node* child = null;
  Iris_Node* def = null;
  char_t* str_num = null;
  Iris_Type type = {0};

  if(Iris_ParserIs(token, TK_LIT_NUM))
  {
    Iris_LexerConsumeToken(module);
    str_num = Iris_ArenaAlloc(iris->mem, token->len);
    strncpy(str_num, token->ptr, token->len);
    str_num[token->len] = '\0';
    if(Iris_ParserIsFloat(token)) type.kind = TP_F64;
    else                          type.kind = TP_I64;
    type.size = Iris_ParserGetSizeOfFromTypeKind(type.kind);
    node = Iris_ParserNewLitExpr(iris->mem, &token->loc, &type, NODE_LIT);
    if(type.kind == TP_I64) node->as.lit.as.num.i64 = strtoll(str_num, null, Iris_ParserGetNumBase(token));
    else                    node->as.lit.as.num.f64 = strtod(str_num, null);
  }
  else if(Iris_ParserIsMemberAccess(module, token))
  {
    node = Iris_ParserParseMemberAccess(iris, module);
  }
  else if(Iris_ParserIs(token, TK_LIT_BOOL))
  {
    Iris_LexerConsumeToken(module);
    type.kind = TP_BOOL;
    type.size = Iris_ParserGetSizeOfFromTypeKind(type.kind);
    node = Iris_ParserNewLitExpr(iris->mem, &token->loc, &type, NODE_LIT);
    node->as.lit.as.num.i64 = Iris_IsSomeToken(token, "true");
  }
  else if(Iris_ParserIs(token, TK_IDENT))
  {
    if(Iris_ParserIsFnCall(module))
    {
      if(!Iris_ParserScopeGet(scope, token->ptr, token->len, NODE_DEF_FN))
      {
        node = Iris_ParserNewFnCallExpr(iris->mem, &token->loc, token);
        node->unresolved.kind = UNRESOLVED_SYMBOL;
        node->unresolved.index = module->lex.tokens.iter;
        Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));
        Iris_ParserSynchronize(module, NODE_FN_CALL);
      }
      else
      {
        node = Iris_ParserParseFnCallExpr(iris, module);
      }
    }
    else
    {
      if(!(def = Iris_ParserScopeGet(scope, token->ptr, token->len, NODE_VAR)))
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_NOT_FOUND, &token->loc, "can not find \"%.*s\"", Iris_As(i32_t, token->len), token->ptr);
      
      node = Iris_ParserNewNode(iris->mem, &token->loc, NODE_IDENT);
      node->as.var = def->as.var;
      Iris_LexerConsumeToken(module);
    }
  }
  else if(Iris_ParserIs(token, TK_LSBRACKET))
  {
    type.kind = TP_PTR;
    node = Iris_ParserNewLitExpr(iris->mem, &token->loc, &type, NODE_LIT_ARR);
    node->kind = NODE_LIT_ARR;
    Iris_ParserNodesNew(&node->as.lit.as.arr);
    Iris_LexerConsumeToken(module);
    while((token = Iris_ParserParseUntil(module, Iris_ParserTKL(TK_RSBRACKET))))
    {
      child = Iris_ParserParseBinExpr(iris, module, scope, 0);
      Iris_ParserNodesPush(&node->as.lit.as.arr, child);
      if(Iris_LexerPickToken(module, 0)->kind == TK_COMMA) Iris_LexerConsumeToken(module);
    }
    Iris_LexerConsumeToken(module);
  }
  else if(Iris_ParserIs(token, TK_LPAR))
  {
    Iris_LexerConsumeToken(module);
    node = Iris_ParserParseBinExpr(iris, module, scope, 0);
    Iris_LexerConsumeToken(module);
  }

  return node;
}

static Iris_Node* Iris_ParserParseUnaryExpr(Iris* iris, Iris_Module* module, Iris_Scope* scope)
{
  Iris_Token* token = Iris_LexerPickToken(module, 0);
  Iris_Node* node = null;
  Iris_OpKind op = OP_UNKNOWN;

  if(Iris_ParserIs(token, TK_NOT) || Iris_ParserIs(token, TK_OPERSANT) || Iris_ParserIs(token, TK_STAR) || Iris_ParserIs(token, TK_MINUS))
  {
    Iris_LexerConsumeToken(module);

    if(Iris_ParserIs(token, TK_NOT))
      op = Iris_ParserTokenKindToOpKind(token->kind);
    else if(Iris_ParserIs(token, TK_OPERSANT))
      op = OP_REF;
    else if(Iris_ParserIs(token, TK_STAR))
      op = OP_DEREF;
    else if(Iris_ParserIs(token, TK_MINUS))
      op = OP_NEG;
    node = Iris_ParserNewUnaryExpr(iris->mem, &token->loc, op, Iris_ParserParsePrimaryExpr(iris, module, scope));
  }
  else
    node = Iris_ParserParsePrimaryExpr(iris, module, scope);

  return node;
}

static Iris_Node* Iris_ParserParseBinExpr(Iris* iris, Iris_Module* module, Iris_Scope* scope, i8_t min_bp)
{
  Iris_Node* ls = Iris_ParserParseUnaryExpr(iris, module, scope);
  Iris_Node* rs = null;
  Iris_Token* token = null;
  Iris_OpKind op = OP_UNKNOWN;
  i8_t curr_bp = 0;

  while((token = Iris_LexerPickToken(module, 0)))
  {
    op = Iris_ParserTokenKindToOpKind(token->kind);
    curr_bp = Iris_ParserOpKindToBindPower(op);
    if(curr_bp < min_bp) break;
    if(Iris_ParserIsBinOp(op))
    {
      Iris_LexerConsumeToken(module);
      rs = Iris_ParserParseBinExpr(iris, module, scope, curr_bp);
      ls = Iris_ParserNewBinExpr(iris->mem, &token->loc, ls, op, rs);
    }
  }

  return ls;
}

static Iris_Type Iris_ParserParseType(Iris* iris, Iris_Module* module)
{
  Iris_Token* typename = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT, TK_TYPE));
  Iris_Token* token = Iris_LexerPickToken(module, 0);
  Iris_TypeKind kind = TP_UNKNOWN;
  Iris_Type type = {0};

  type.kind = Iris_ParserGetTypeKindFromTypename(typename);
  if(Iris_ParserIs(token, TK_LSBRACKET) || Iris_ParserIs(token, TK_STAR))
  {
    kind = Iris_ParserGetTypeKindFromTypename(typename);
    if(token->kind == TK_LSBRACKET)
    {
      Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LSBRACKET));
      Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RSBRACKET));
    }
    else
      Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_STAR));
    type.kind = TP_PTR;
    type.as.base = Iris_ArenaAlloc(iris->mem, sizeof(Iris_Type));
    Iris_As(Iris_Type*, type.as.base)->kind = kind;
    Iris_As(Iris_Type*, type.as.base)->size = Iris_ParserGetSizeOfFromTypeKind(kind); 
  }

  type.size = Iris_ParserGetSizeOfFromTypeKind(type.kind);

  return type;
}

static void_t Iris_ParserParseBodyStmt(Iris* iris, Iris_Module* module, const Iris_TokenKind* kinds)
{
  Iris_Token* token = null;
  Iris_Node* child = null;

  while((token = Iris_ParserParseUntil(module, kinds)))
  {
    child = Iris_ParserParseStmtOrExpr(iris, module);
    if(child->kind == NODE_VAR || child->kind == NODE_DEF_FN) Iris_ParserNodesPush(&module->parser.ctx.local->scope.nodes, child);
    Iris_ParserNodesPush(&module->parser.ctx.local->nodes, child);
  }
}

static Iris_Node* Iris_ParserParseVarStmt(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = null;
  Iris_Node* node = null;
  Iris_Type type = {0};
  bool_t is_global = module->parser.ctx.fn ? false : true;

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_VAR));
  token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));
  
  if(Iris_ParserScopeGet(&module->parser.ctx.local->scope, token->ptr, token->len, NODE_VAR))
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_REDEFINED, &token->loc, "redefenition of \"%.*s\"", Iris_As(i32_t, token->len), token->ptr);
  
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_COLON));
  type = Iris_ParserParseType(iris, module);
  node = Iris_ParserNewVarStmt(iris->mem, token, &type, module->parser.ctx.global->memsize, is_global);
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_ASSIGN));
  node->as.var.val = Iris_ParserParseBinExpr(iris, module, &module->parser.ctx.local->scope, 0);
  // Patching the var size and body memory size if static array is encountered.
  if(Iris_ParserIs(Iris_As(Iris_Node*, node->as.var.val), NODE_LIT_ARR))
    node->as.var.type.size = Iris_As(Iris_Node*, node->as.var.val)->as.lit.as.arr.len * Iris_As(Iris_Type*, type.as.base)->size;
  module->parser.ctx.global->memsize += node->as.var.type.size;

  return node;
}

static void_t Iris_ParserParseFnDefStmtArgs(Iris* iris, Iris_Module* module)
{
  Iris_Node* arg = null;
  Iris_Token* token = null;
  Iris_Type type = {0};

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LPAR));
  while(Iris_ParserParseUntil(module, Iris_ParserTKL(TK_RPAR)))
  {
    module->parser.ctx.fn->args_count++;
    token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));
    Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_COLON));
    type = Iris_ParserParseType(iris, module);
    arg = Iris_ParserNewVarStmt(iris->mem, token, &type, 0, false);
    module->parser.ctx.fn->body.memsize += type.size;
    Iris_ParserNodesPush(&module->parser.ctx.local->nodes, arg);
    Iris_ParserNodesPush(&module->parser.ctx.local->scope.nodes, arg);
    if(Iris_ParserIs(Iris_LexerPickToken(module, 0), TK_COMMA))
    {
      Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_COMMA));
      Iris_ParserExpectAndPick(module, 0, Iris_ParserTKL(TK_IDENT));
    }
    else
      Iris_ParserExpectAndPick(module, 0, Iris_ParserTKL(TK_RPAR));
  }

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RPAR));
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_COLON));
  module->parser.ctx.fn->ret_type = Iris_ParserParseType(iris, module);
}

static void_t Iris_ParserParseFnDefStmtBody(Iris* iris, Iris_Module* module)
{
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LBRACE));
  Iris_ParserParseBodyStmt(iris, module, Iris_ParserTKL(TK_RBRACE));
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RBRACE));
}

static Iris_Node* Iris_ParserParseFnDefStmt(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = null;
  Iris_Node* node = null;
  Iris_ParserCtx ctx = {0};

  Iris_LexerConsumeToken(module);
  token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));
  
  if(Iris_ParserScopeGet(&module->parser.ctx.local->scope, token->ptr, token->len, NODE_DEF_FN))
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_REDEFINED, &token->loc, "redefenition of \"%.*s\"", Iris_As(i32_t, token->len), token->ptr);
  
  node = Iris_ParserNewFnDefStmt(iris->mem, token, &module->parser.ctx.local->scope);
  node->as.fn_def.body.memsize += 32;
  ctx.fn = &node->as.fn_def;
  ctx.global = &node->as.fn_def.body;
  ctx.local = &node->as.fn_def.body;
  ctx = Iris_ParserSwitchCtx(module, &ctx);
  Iris_ParserParseFnDefStmtArgs(iris, module);
  if(Iris_LexerPickToken(module, 0)->kind == TK_SEMI)
    Iris_LexerConsumeToken(module);
  else
    Iris_ParserParseFnDefStmtBody(iris, module);
  Iris_ParserRestoreCtx(module, &ctx);

  return node;
}

static Iris_Node* Iris_ParserParseElse(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = Iris_LexerPickToken(module, 0);
  Iris_Node* node;
  Iris_ParserCtx ctx = {0};

  token = Iris_LexerConsumeToken(module);
  node = Iris_ParserNewIfStmt(iris->mem, &token->loc, &module->parser.ctx.local->scope);
  node->as.branch.cond = token->kind == TK_ELSE ? null : Iris_ParserParseBinExpr(iris, module, &module->parser.ctx.local->scope, 0);
  ctx.fn = module->parser.ctx.fn;
  ctx.global = module->parser.ctx.global;
  ctx.local = &node->as.branch.body;
  ctx = Iris_ParserSwitchCtx(module, &ctx);
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LBRACE));
  Iris_ParserParseBodyStmt(iris, module, Iris_ParserTKL(TK_RBRACE));
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RBRACE));
  Iris_ParserRestoreCtx(module, &ctx);

  return node;
}

static Iris_Node* Iris_ParserParseIfStmt(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = null;
  Iris_Node* node = null;
  Iris_ParserCtx ctx = {0};

  token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IF));
  node = Iris_ParserNewIfStmt(iris->mem, &token->loc, &module->parser.ctx.local->scope);
  node->as.branch.cond = Iris_ParserParseBinExpr(iris, module, &module->parser.ctx.local->scope, 0);
  ctx.local = &node->as.branch.body;
  ctx.global = module->parser.ctx.global;
  ctx.fn = module->parser.ctx.fn;
  ctx = Iris_ParserSwitchCtx(module, &ctx);
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_COLON));

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LBRACE));
  Iris_ParserParseBodyStmt(iris, module, Iris_ParserTKL(TK_RBRACE));
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RBRACE));
  
  while((token = Iris_LexerPickToken(module, 0)) && (token->kind == TK_ELIF || token->kind == TK_ELSE))
    Iris_ParserNodesPush(&node->as.branch.next_conds, Iris_ParserParseElse(iris, module));
  
  Iris_ParserRestoreCtx(module, &ctx);

  return node;
}

static Iris_Node* Iris_ParserParseForStmt(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = null;
  Iris_Node* node = null;
  Iris_ParserCtx ctx = {0};

  token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_FOR));
  node = Iris_ParserNewForStmt(iris->mem, &token->loc, &module->parser.ctx.local->scope);
  
  ctx.local = &node->as.loop.body;
  ctx.fn = module->parser.ctx.fn;
  ctx.global = module->parser.ctx.global;
  ctx = Iris_ParserSwitchCtx(module, &ctx);

  token = Iris_LexerPickToken(module, 0);
  node->as.loop.init = Iris_ParserParseStmtOrExpr(iris, module);
  if(node->as.loop.init)
  {
    if(!Iris_ParserIs(Iris_As(Iris_Node*, node->as.loop.init), NODE_VAR))
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected var statement but got \"%s\"", Iris_ParserNodeKindToString(Iris_As(Iris_Node*, node->as.loop.init)->kind));
    Iris_ParserNodesPush(&module->parser.ctx.local->scope.nodes, node->as.loop.init);
  }
  
  node->as.loop.cond = Iris_ParserParseBinExpr(iris, module, &module->parser.ctx.local->scope, 0);
  token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_SEMI));
  
  node->as.loop.inc = Iris_ParserParseBinExpr(iris, module, &module->parser.ctx.local->scope, 0);
  if(node->as.loop.inc)
  {
    if(!Iris_ParserIs(Iris_As(Iris_Node*, node->as.loop.inc), NODE_BIN))                                                                       
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected assign expression but got \"%s\"", Iris_ParserNodeKindToString(Iris_As(Iris_Node*, node->as.loop.inc)->kind));
    else if(Iris_ParserIs(Iris_As(Iris_Node*, node->as.loop.inc), NODE_BIN) && !Iris_ParserIsOp(&Iris_As(Iris_Node*, node->as.loop.inc)->as.bin, OP_ASSIGN))
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected assign expression bug got \"%s\"", Iris_ParserOpKindToString(Iris_As(Iris_Node*, node->as.loop.inc)->as.bin.op));
  }
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_SEMI));

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LBRACE));
  Iris_ParserParseBodyStmt(iris, module, Iris_ParserTKL(TK_RBRACE));
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RBRACE));
  Iris_ParserRestoreCtx(module, &ctx);

  return node;
}

static Iris_Node* Iris_ParserParseRetStmt(Iris* iris, Iris_Module* module)
{
  Iris_Node* node = null;
  Iris_Token* token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RET));
  node = Iris_ParserNewNode(iris->mem, &token->loc, NODE_RET);
  node->as.ret = Iris_ParserParseBinExpr(iris, module, &module->parser.ctx.fn->body.scope, 0);
  
  return node;
}

static Iris_Node* Iris_ParserParseImprtStmt(Iris* iris, Iris_Module* module)
{
  Iris_ImprtKind kind = IMPRT_UNKNOWN;
  Iris_String path = {0};
  Iris_String name = {0};
  Iris_Token* token = null;
  Iris_Node* node = null;

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IMPRT));
  token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_MODULE));
  path = Iris_ParserTokenToString(iris->mem, token);
  name = Iris_ParserTokenToImprtName(iris, token);
 
  if(Iris_HasPrefix(token->ptr, "native:"))
    kind = IMPRT_LIB;
  else if(Iris_HasPrefix(token->ptr, "std:"))
    kind = IMPRT_STD;
  else
    kind = IMPRT_MOD;

  node = Iris_ParserNewVarStmtString(iris->mem, &token->loc, &name, null, true);
  node->unresolved.kind = UNRESOLVED_TYPE;
  node->as.var.val = Iris_ParserNewLitExpr(iris->mem, &token->loc, null, NODE_LIT_STRCT);
  Iris_As(Iris_Node*, node->as.var.val)->unresolved.kind = UNRESOLVED_NAMESPACE;
  Iris_ParserNodesPush(&module->parser.ctx.global->scope.nodes, node);

  return Iris_ParserNewImprtStmt(iris->mem, &token->loc, &path, node, kind);
}

static Iris_Node* Iris_ParserParseExprtStmt(Iris* iris, Iris_Module* module)
{
  Iris_Node* node = null;
  Iris_Token* token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_EXPRT));
  Iris_ExprtSymbol exprt = {0};

  node = Iris_ParserParseStmtOrExpr(iris, module);
  exprt.kind = EXPRT_SYMBOL_MOD;
  exprt.as.node = node;

  if(node->kind == NODE_DEF_FN)
    exprt.symbol = node->as.fn_def.symbol;
  else if(node->kind == NODE_VAR)
    exprt.symbol = node->as.var.symbol;
  else
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "only structures, functions and variables can be exported");
  
  if(!Iris_ArrayHasCap(module->exprts))
  {
    Iris_ArrayRealloc(module->exprts, module->exprts.cap * 2);
    if(!module->exprts.buff) Iris_Panic("could not reallocate export table buffer");
  }
  
  Iris_ArrayPush(module->exprts, exprt);

  return node;
}

static Iris_Node* Iris_ParserParseNativeStmt(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_FOREIGN));
  Iris_Node* node = null;
  Iris_Node* child = null;

  token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));
  node = Iris_ParserNewNativeStmt(iris->mem, &token->loc, token);
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LBRACE));
  while(Iris_ParserParseUntil(module, Iris_ParserTKL(TK_RBRACE)))
  {
    child = Iris_ParserParseStmtOrExpr(iris, module);
    Iris_ParserNodesPush(&module->parser.ctx.global->scope.nodes, child);
    Iris_ParserNodesPush(&node->as.foreign.nodes, child);
  }
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RBRACE));

  return node;
}

static Iris_Node* Iris_ParserParseStmtOrExpr(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = Iris_LexerPickToken(module, 0);
  Iris_Node* node = null;

  if(Iris_ParserIs(token, TK_IMPRT))
    node = Iris_ParserParseImprtStmt(iris, module);
  else if(Iris_ParserIs(token, TK_EXPRT))
    return Iris_ParserParseExprtStmt(iris, module);
  else if(Iris_ParserIs(token, TK_FOREIGN))
    return Iris_ParserParseNativeStmt(iris, module);
  else if(Iris_ParserIs(token, TK_FN))
    return Iris_ParserParseFnDefStmt(iris, module);
  else if(Iris_ParserIs(token, TK_IF) || Iris_ParserIs(token, TK_ELIF) || Iris_ParserIs(token, TK_ELSE))
    return Iris_ParserParseIfStmt(iris, module);
  else if(Iris_ParserIs(token, TK_FOR))
    return Iris_ParserParseForStmt(iris, module);
  else if(Iris_ParserIs(token, TK_VAR))
    node = Iris_ParserParseVarStmt(iris, module);
  else if(Iris_ParserIs(token, TK_RET))
    node = Iris_ParserParseRetStmt(iris, module);
  else
    node = Iris_ParserParseBinExpr(iris, module, &module->parser.ctx.local->scope, 0);
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_SEMI));
  
  return node;
}

static void_t Iris_ParserResolveNamespace(Iris_StrctLit* strct, Iris_Node* node)
{
  Iris_StrctMember member = {0};

  member.offset = strct->size;

  if(node->kind == NODE_VAR)
  {
    member.symbol = node->as.var.symbol;
    member.type = node->as.var.type;
    member.val = node->as.var.val;
  }
  else if(node->kind == NODE_DEF_FN)
  {
    member.symbol = node->as.fn_def.symbol;
    member.val = Iris_As(ptr_t, node);
    member.type.kind = TP_FN_PTR;
    member.type.size = Iris_ParserGetSizeOfFromTypeKind(TP_FN_PTR);
    member.type.as.fn = Iris_As(ptr_t, &node->as.fn_def);
  }

  strct->size += Iris_ParserGetSizeOfFromTypeKind(member.type.kind);
  Iris_ArrayPush(*strct, member);
}

static void_t Iris_ParserResolveImprt(Iris* iris, Iris_Module* module, Iris_Node* node)
{
  Iris_Module dep = {0};
  Iris_ExprtSymbol symbol = {0};

  node->unresolved.kind = UNRESOLVED_UNKNONW;
  Iris_As(Iris_Node*, node->as.imprt.var)->unresolved.kind = UNRESOLVED_UNKNONW;
  Iris_As(Iris_Node*, Iris_As(Iris_Node*, node->as.imprt.var)->as.var.val)->unresolved.kind = UNRESOLVED_UNKNONW;

  for(size_t i = 0; i < module->deps.len; i++)
  {
    dep = iris->modules.buff[i];
    for(size_t j = 0; j < dep.exprts.len; j++)
    {
      symbol = dep.exprts.buff[j];
      if(symbol.kind == EXPRT_SYMBOL_MOD)
        Iris_ParserResolveNamespace(&Iris_As(Iris_Node*, Iris_As(Iris_Node*, node->as.imprt.var)->as.var.val)->as.lit.as.strct, symbol.as.node);
    }
  }
}

static void_t Iris_ParserResolveNode(Iris* iris, Iris_Module* module, Iris_Node* node)
{
  Iris_ParserCtx ctx = {0};

  if(node->kind == NODE_BODY)
  {
    ctx.fn = null;
    ctx.local = &node->as.body;
    ctx.global = &node->as.body;
    ctx = Iris_ParserSwitchCtx(module, &ctx);

    for(size_t i = 0; i < node->as.body.nodes.len; i++) Iris_ParserResolveNode(iris, module, node->as.body.nodes.buff[i]);
    
    Iris_ParserRestoreCtx(module, &ctx);
  }
  else if(node->kind == NODE_DEF_FN)
  {
    ctx.fn = &node->as.fn_def;
    ctx.global = &node->as.fn_def.body;
    ctx.local = &node->as.fn_def.body;
    ctx = Iris_ParserSwitchCtx(module, &ctx);
    
    for(size_t i = 0; i < node->as.fn_def.body.nodes.len; i++) Iris_ParserResolveNode(iris, module, node->as.fn_def.body.nodes.buff[i]);

    Iris_ParserRestoreCtx(module, &ctx);
  }
  else if(node->kind == NODE_FN_CALL)
  {
    if(node->unresolved.kind == UNRESOLVED_SYMBOL)
    {
      module->lex.tokens.iter = node->unresolved.index;
      node->unresolved.kind = UNRESOLVED_UNKNONW;
      *node = *Iris_ParserParsePrimaryExpr(iris, module, &module->parser.ctx.local->scope);
    }
    else
    {
      for(size_t i = 0; i < node->as.fn_call.nodes.len; i++) Iris_ParserResolveNode(iris, module, node->as.fn_call.nodes.buff[i]);
    }
  }
  else if(node->kind == NODE_RET)
  {
    Iris_ParserResolveNode(iris, module, node->as.ret);
  }
  else if(node->kind == NODE_VAR)
  {
    Iris_ParserResolveNode(iris, module, node->as.var.val);
  }
  else if(node->kind == NODE_BIN)
  {
    Iris_ParserResolveNode(iris, module, node->as.bin.ls);
    Iris_ParserResolveNode(iris, module, node->as.bin.rs);
  }
  else if(node->kind == NODE_UNARY)
  {
    Iris_ParserResolveNode(iris, module, node->as.unary.operand);
  }
  else if(node->kind == NODE_MEMBER_ACCESS)
  {
    if(node->unresolved.kind == UNRESOLVED_ACCESS)
    {
      module->lex.tokens.iter = node->unresolved.index;
      node->unresolved.kind = UNRESOLVED_UNKNONW;
      *node = *Iris_ParserParseMemberAccess(iris, module);
    }
  }
  else if(node->kind == NODE_IMPRT)
  {
    if(Iris_As(Iris_Node*, node->as.imprt.var)->unresolved.kind == UNRESOLVED_TYPE) Iris_ParserResolveImprt(iris, module, node);
  }
}

void_t Iris_ParserResolve(Iris* iris)
{
  for(size_t i = iris->modules.len - 1; i != 0; i--) 
    Iris_ParserResolveNode(iris, &iris->modules.buff[i], iris->modules.buff[i].parser.root); 
}

void_t Iris_ParserNew(Iris_Module* module)
{
  module->parser.root = null;
  module->parser.ctx.fn = null;
  module->parser.ctx.global = null;
}

void_t Iris_ParserDestroy(Iris_Module* module)
{
  module->parser.root = null;
  module->parser.ctx.fn = null;
  module->parser.ctx.global = null;
}

void_t Iris_ParserParse(Iris* iris, Iris_Module* module)
{
  Iris_Location loc = { .col = 0, .row = 0, .path = module->src.path };
  Iris_Node* node = Iris_ParserNewBodyStmt(iris->mem, &loc, null);
  Iris_ParserCtx ctx = {0};
  
  ctx.fn = null;
  ctx.global = &node->as.body;
  ctx.local = &node->as.body;

  ctx = Iris_ParserSwitchCtx(module, &ctx);
  Iris_ParserParseBodyStmt(iris, module, Iris_ParserTKL(TK_EOF));
  Iris_ParserRestoreCtx(module, &ctx);

  module->parser.root = node;
}

void_t Iris_ParserDump(const Iris_Node* node)
{
  const i32_t depth_step = 2;
  static i32_t depth = 0;

  printf(IRIS_ANSI_DIM "%*s%s" IRIS_ANSI_RES ": ", depth, "", Iris_ParserNodeKindToString(node->kind));

  switch(node->kind)
  {
    case NODE_IMPRT:
    {
      printf("%s:%.*s\n", Iris_ParserImrptKindToString(node->as.imprt.kind), Iris_As(i32_t, node->as.imprt.path.len), node->as.imprt.path.buff);
    } break;
    case NODE_DEF_FN:
    {
      printf("%.*s(argc: %hhu blksz: %li scpsz: %li)\n", 
        Iris_As(i32_t, node->as.fn_def.symbol.len), node->as.fn_def.symbol.buff, 
        node->as.fn_def.args_count,
        node->as.fn_def.body.nodes.len, node->as.fn_def.body.scope.nodes.len);
      depth += depth_step;
      for(size_t i = 0; i < node->as.fn_def.body.nodes.len; i++) Iris_ParserDump(node->as.fn_def.body.nodes.buff[i]);
      depth -= depth_step;
    } break;
    case NODE_FN_CALL:
    {
      if(node->unresolved.kind == UNRESOLVED_SYMBOL)
        printf("%s\n", Iris_ParserUnresolvedKindToString(node->unresolved.kind));
      else
      {
        printf("%.*s\n", Iris_As(i32_t, node->as.fn_call.symbol.len), node->as.fn_call.symbol.buff);
        depth += depth_step;
        for(size_t i = 0; i < node->as.fn_call.nodes.len; i++) Iris_ParserDump(node->as.fn_call.nodes.buff[i]);
        depth -= depth_step;
      }
    } break;
    case NODE_BODY:
    {
      printf("%li\n", node->as.body.nodes.len);
      depth += depth_step;
      for(size_t i = 0; i < node->as.body.nodes.len; i++) Iris_ParserDump(node->as.body.nodes.buff[i]);
      depth -= depth_step;
    } break;
    case NODE_VAR:
    {
      printf("%.*s[%li]\n", Iris_As(i32_t, node->as.var.symbol.len), node->as.var.symbol.buff, node->as.var.offset);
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
      printf("\n");
      Iris_Node* tmp = null;
      depth += depth_step;
      Iris_ParserDump(node->as.branch.cond);
      depth -= depth_step;
      depth += depth_step;
      for(size_t i = 0; i < node->as.branch.body.nodes.len; i++) Iris_ParserDump(node->as.branch.body.nodes.buff[i]);
      depth -= depth_step;
      for(size_t i = 0; i < node->as.branch.next_conds.len; i++)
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
        for(size_t j = 0; j < tmp->as.branch.body.nodes.len; j++) Iris_ParserDump(tmp->as.branch.body.nodes.buff[j]);
        depth -= depth_step;
      }
    } break;
    case NODE_FOR:
    {
      printf("\n");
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
      for(size_t i = 0; i < node->as.loop.body.nodes.len; i++) Iris_ParserDump(node->as.loop.body.nodes.buff[i]);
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
      printf("%.*s[%li]\n", Iris_As(i32_t, node->as.var.symbol.len), node->as.var.symbol.buff, node->as.var.offset);
    } break;
    case NODE_LIT:
    {
      if(node->as.lit.type.kind == TP_I64 || node->as.lit.type.kind == TP_BOOL) 
        printf("%li\n", node->as.lit.as.num.i64);
      else if(node->as.lit.type.kind == TP_F64)
        printf("%.2f\n", node->as.lit.as.num.f64);
    } break;
    case NODE_LIT_ARR:
    {
      printf("\n");
      for(size_t i = 0; i < node->as.lit.as.arr.len; i++)
      {
        depth += depth_step;
        Iris_ParserDump(node->as.lit.as.arr.buff[i]);
        depth -= depth_step;
       }
    } break;
    case NODE_MEMBER_ACCESS:
    {
      if(node->unresolved.kind == UNRESOLVED_ACCESS)
        printf("%s\n", Iris_ParserUnresolvedKindToString(node->unresolved.kind));
      else
      {
        printf("%.*s[%li]:\n", Iris_As(i32_t,node->as.member_access.member.symbol.len), node->as.member_access.member.symbol.buff, node->as.member_access.member.offset);
        depth += depth_step;
        if(node->as.member_access.member.type.kind == TP_FN_PTR) Iris_ParserDump(node->as.member_access.val);
        else Iris_ParserDump(node->as.member_access.member.val);
        depth -= depth_step;
      }
    } break;
    case NODE_FOREIGN:
    {
      printf("%.*s\n", Iris_As(i32_t, node->as.foreign.path.len), node->as.foreign.path.buff);
      for(size_t i = 0; i < node->as.foreign.nodes.len; i++) Iris_ParserDump(node->as.foreign.nodes.buff[i]);
    } break;
    case NODE_LIT_STRCT:
    case NODE_UNKNOWN:
    default:
      printf("\n");
  }
}

const char_t* Iris_ParserNodeKindToString(Iris_NodeKind kind)
{
  switch(kind) 
  {
    case NODE_IMPRT:         return "Imprt";
    case NODE_BODY:          return "Body";
    case NODE_FOREIGN:       return "Foreign";
    case NODE_DEF_FN:        return "DefFn";
    case NODE_VAR:           return "Var";
    case NODE_RET:           return "Ret";
    case NODE_IF:            return "If";
    case NODE_FOR:           return "For";
    case NODE_MEMBER_ACCESS: return "MemberAccess";
    case NODE_BIN:           return "Bin";
    case NODE_UNARY:         return "Unary"; 
    case NODE_FN_CALL:       return "CallFn";
    case NODE_IDENT:         return "Ident";
    case NODE_LIT:           return "Lit";
    case NODE_LIT_ARR:       return "LitArr";
    case NODE_LIT_STRCT:     return "LitStrct";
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
    case TP_VOID:   return "void";
    case TP_BOOL:   return "bool";
    case TP_U8:     return "u8";
    case TP_U16:    return "u16";
    case TP_U32:    return "u32";
    case TP_U64:    return "u64";
    case TP_I8:     return "i8";
    case TP_I16:    return "i16";
    case TP_I32:    return "i32";
    case TP_I64:    return "i64";
    case TP_F32:    return "f32";
    case TP_F64:    return "f64";
    case TP_PTR:    return "ptr";
    case TP_FN_PTR: return "fnptr";
    case TP_STRCT:  return "strct";
    case TP_UNKNOWN:
    default:
      return "Unknown";
  }
}

const char_t* Iris_ParserImrptKindToString(Iris_ImprtKind kind)
{
  switch(kind)
  {
    case IMPRT_LIB: return "Lib";
    case IMPRT_MOD: return "Mod";
    case IMPRT_STD: return "Std";
    case IMPRT_UNKNOWN:
    default:
      return "Unknown";
  }
}

size_t Iris_ParserGetSizeOfFromTypeKind(Iris_TypeKind kind)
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
    case TP_FN_PTR:
    case TP_PTR:    return 8;
    case TP_UNKNOWN:
    default:
      Iris_Panic("Unknown type kind \"%s\"", Iris_ParserTypeKindToString(kind));
  }
}
