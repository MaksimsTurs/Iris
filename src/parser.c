#include "iris/parser.h"

// TODO: Add multiple assigning.
// TODO: Ref can be taken only from variable.
// TODO: Maybe replace ast tree with flat array.
//       [var, var, fndef[2, 4], if[0, 0], for[0, 0], fndef[0, 0]]

static void_t     Iris_ParserParseBodyStmt(Iris* iris, Iris_Module* module);
static Iris_Node* Iris_ParserParseStmtOrExpr(Iris* iris, Iris_Module* module);
static Iris_Node* Iris_ParserParseBinExpr(Iris* iris, Iris_Module* module, Iris_BodyStmt* body, i8_t min_bp);

#define Iris_ParserTKL(...)          ((const Iris_TokenKind[]){ __VA_ARGS__, (Iris_TokenKind)TP_UNKNOWN })
#define Iris_ParserIs($token, $kind) (($token)->kind == $kind)
#define Iris_ParserIsOp($node, $op)  (($node)->op == $op)
#define Iris_ParserIsBinOp($kind)    ($kind != OP_REF && $kind != OP_REF && $kind != OP_DEREF && $kind != OP_NOT && $kind != OP_UNKNOWN)

static bool_t Iris_ParserIsSigned(const Iris_Token* token)
{
  return (Iris_IsSomeToken(token, "u8") || Iris_IsSomeToken(token, "u16") || Iris_IsSomeToken(token, "u32") || Iris_IsSomeToken(token, "u64") || *token->ptr != '-');
}

static bool_t Iris_ParserIsFnCall(Iris_Module* module)
{
  return Iris_ParserIs(Iris_LexerPickToken(module, 0), TK_IDENT) && Iris_ParserIs(Iris_LexerPickToken(module, 1), TK_LPAR);
}

static bool_t Iris_ParserIsIndexAccess(Iris_Module* module)
{
  return Iris_ParserIs(Iris_LexerPickToken(module, 0), TK_IDENT) && Iris_ParserIs(Iris_LexerPickToken(module, 1), TK_LSBRACKET);
}

static bool_t Iris_ParserIsMemberAccess(Iris_Module* module)
{
  return Iris_ParserIs(Iris_LexerPickToken(module, 0), TK_IDENT) && Iris_ParserIs(Iris_LexerPickToken(module, 1), TK_COLON);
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

static Iris_Token* Iris_ParserParseAll(Iris_Module* module, const Iris_TokenKind* kinds)
{
  Iris_Token* token = Iris_LexerPickToken(module, 0);
  Iris_TokenKind kind = TK_UNKNOWN;

  if(!token) return null;
  if(token->kind == TK_EOF) return null;
 
  for(size_t i = 0; (kind = kinds[i]) != -1; i++) if(token->kind == kind) return token;
  
  return null;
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

static Iris_StrctMember* Iris_ParserStrctGetMember(const Iris_StrctMembers* members, const char_t* name, size_t len)
{
  Iris_StrctMember* member = {0};

  for(size_t i = 0; i < members->len; i++)
  {
    member = &members->buff[i];
    if(Iris_StrnCmp(member->symbol.buff, name, Iris_Max(member->symbol.len, len))) return member;
  }

  return null;
}

static Iris_Node* Iris_ParserScopeGet(const Iris_BodyStmt* body, const char_t* name, size_t len, Iris_NodeKind kind, bool_t look_global)
{
  Iris_Node* node = null;

  for(size_t i = 0; i < body->nodes.len; i++)
  {
    node = body->nodes.buff[i];

    if(node->kind == kind)
    {
      if(kind == NODE_DEF_FN && Iris_StrnCmp(node->as.fn_def.symbol.buff, name, Iris_Max(node->as.fn_def.symbol.len, len))) 
        return node;
      else if(kind == NODE_VAR && Iris_StrnCmp(node->as.var.symbol.buff, name, Iris_Max(node->as.var.symbol.len, len)))
        return node;
    }
  }

  if(body->parent && look_global) return Iris_ParserScopeGet(body->parent, name, len, kind, true);

  return null;
}

static const char_t* Iris_ParserNodeKindToString(Iris_NodeKind kind)
{
  switch(kind) 
  {
    case NODE_BODY:          return "Body";
    case NODE_DEF_FN:        return "DefFn";
    case NODE_DEF_STRCT:     return "DefStrct";
    case NODE_VAR:           return "Var";
    case NODE_RET:           return "Ret";
    case NODE_IF:            return "If";
    case NODE_FOR:           return "For";
    case NODE_MEMBER_ACCESS: return "MemberAccess";
    case NODE_INDEX_ACCESS:  return "IndexAccess";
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

static Iris_TypeKind Iris_ParserTokenToTypeKind(const Iris_Token* token)
{
  if(token->kind == TK_IDENT)          return TP_STRCT;
  if(Iris_IsSomeToken(token, "bool"))  return TP_BOOL;
  if(Iris_IsSomeToken(token, "void"))  return TP_VOID;
  if(Iris_IsSomeToken(token, "i8"))    return TP_I8;
  if(Iris_IsSomeToken(token, "i16"))   return TP_I16;
  if(Iris_IsSomeToken(token, "i32"))   return TP_I32;
  if(Iris_IsSomeToken(token, "i64"))   return TP_I64;
  if(Iris_IsSomeToken(token, "f32"))   return TP_F32;
  if(Iris_IsSomeToken(token, "f64"))   return TP_F64;
  if(Iris_HasPrefix(token->ptr, "0x")) return TP_I64;
  if(*token->ptr == '.' || memchr(token->ptr, '.', token->len))
  {
    if(token->len > 7) return TP_F32;
    return TP_F64;
  }

  return TP_I64;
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

static Iris_String Iris_ParserTokenToString(Iris_Arena* arena, Iris_Token* token)
{
  Iris_String str = {0};

  str.len = token->len;
  str.cap = token->len;
  str.buff = Iris_ArenaAlloc(arena, token->len + 1);
  strncpy(str.buff, token->ptr, token->len);
  str.buff[str.len] = '\0';

  return str;
}

static Iris_String Iris_ParserImprtTokenToString(Iris_Arena* arena, Iris_Token* token)
{
  Iris_String name = {0};
  char_t* tmp = token->ptr;
  size_t i = 0;

  for(i = token->len; tmp[i] != '/' && tmp[i] != ':' && i != 0; i--);
  if(tmp[i] == '/' || tmp[i] == ':') i++;

  name.len = token->len - i;
  name.cap = name.len;
  name.buff = Iris_ArenaAlloc(arena, name.len + 1);
  strncpy(name.buff, token->ptr + i, name.len);
  name.buff[name.len] = '\0';

  return name;
}

static char_t* Iris_ParserTKLToString(const Iris_TokenKind* kinds)
{
  static char_t msg[IRIS_PARSER_DIAGNOSTIC_MSG_BUF_SIZE] = {0};
  size_t offset = 0;
  Iris_TokenKind kind = TK_UNKNOWN;
  
  for(size_t i = 0; (kind = kinds[i]) != TK_UNKNOWN; i++)
  {
    if(i > 0)
    {
      strncpy(msg + offset, " or ", 5);
      offset += 4;
    }
   
    msg[offset++] = '"';
    strcpy(msg + offset, Iris_LexerTokenKindToString(kind));
    offset += strlen(Iris_LexerTokenKindToString(kind));
    msg[offset++] = '"';
  }
  
  return msg;
}

static Iris_Token* Iris_ParserExpectAndConsume(Iris_Module* module, const Iris_TokenKind* kinds)
{
  Iris_Token* token = Iris_LexerConsumeToken(module);
  Iris_TokenKind kind = TK_UNKNOWN;
  
  if(kinds) for(size_t i = 0; (kind = kinds[i]) != TK_UNKNOWN; i++) if(token->kind == kinds[i]) return token;
  
  if(token->kind == TK_EOF)
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected %s but got \"%s\"", Iris_ParserTKLToString(kinds), Iris_LexerTokenKindToString(token->kind));
  else
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected %s but got \"%.*s\"", Iris_ParserTKLToString(kinds), Iris_As(i32_t, token->len), token->ptr);
  
  return null;
}

static Iris_Token* Iris_ParserExpectAndPick(Iris_Module* module, size_t offset, const Iris_TokenKind* kinds)
{
  Iris_Token* token = Iris_LexerPickToken(module, offset);
  Iris_TokenKind kind = TK_UNKNOWN;
  
  if(kinds) for(size_t i = 0; (kind = kinds[i]) != TK_UNKNOWN; i++) if(token->kind == kinds[i]) return token;
  
  if(token->kind == TK_EOF)
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected %s but got \"%s\"", Iris_ParserTKLToString(kinds), Iris_LexerTokenKindToString(token->kind));
  else
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected %s but got \"%.*s\"", Iris_ParserTKLToString(kinds), Iris_As(i32_t, token->len), token->ptr);
  
  return null;
}

// TODO: Potentially can be used for synchronizing parsing state
//       when error is occur.
Iris_Attr(unused)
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

static void_t Iris_ParserNodesPush(Iris_Nodes* nodes, Iris_Node* node)
{
  if(!Iris_ArrayHasCap(*nodes)) Iris_ArrayRealloc(*nodes, nodes->cap * 2);
  if(!nodes->buff) Iris_Panic("could not reallocate memory for nodes buffer");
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

static Iris_Node* Iris_ParserNewBodyStmt(Iris_Arena* arena, Iris_Location* loc, ptr_t outer_body)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_BODY);
  node->as.body.parent = outer_body;
  Iris_ArrayNew(node->as.body.nodes, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.body.nodes.buff) Iris_Panic("could not allocate memory for body buffer");
  return node;
}

static Iris_Node* Iris_ParserNewStrctDefStmt(Iris_Arena* arena, Iris_Token* name)
{
  Iris_Node* node = Iris_ParserNewNode(arena, &name->loc, NODE_DEF_STRCT);
  Iris_ArrayNew(node->as.strct_def.members, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.strct_def.members.buff) Iris_Panic("could not allocate memory for struct definition members buffer");
  node->as.strct_def.symbol = Iris_ParserTokenToString(arena, name);
  node->as.strct_def.size = 0;
  return node;
}

static Iris_Node* Iris_ParserNewFnDefStmt(Iris_Arena* arena, Iris_Token* name, ptr_t outer_body)
{
  Iris_Node* node = Iris_ParserNewNode(arena, &name->loc, NODE_DEF_FN);
  Iris_ArrayNew(node->as.fn_def.body.nodes, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.fn_def.body.nodes.buff) Iris_Panic("could not allocate memory for body buffer");
  node->as.fn_def.symbol = Iris_ParserTokenToString(arena, name);
  node->as.fn_def.ret_type.kind = TP_UNKNOWN;
  node->as.fn_def.args_count = 0;
  node->as.fn_def.body.parent = outer_body;
  return node;
}

static Iris_Node* Iris_ParserNewVarStmtString(Iris_Arena* arena, Iris_Location* loc, Iris_String* name, Iris_Type* type)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_VAR);
  node->as.var.symbol = *name;
  node->as.var.val = null;
  if(type) node->as.var.type = *type;
  return node;
}

static Iris_Node* Iris_ParserNewVarStmt(Iris_Arena* arena, Iris_Token* name, Iris_Type* type)
{
  Iris_Node* node = Iris_ParserNewNode(arena, &name->loc, NODE_VAR);
  node->as.var.symbol = Iris_ParserTokenToString(arena, name);
  node->as.var.val = null;
  node->as.var.is_namespace = false;
  node->as.var.is_local = false;
  if(type) node->as.var.type = *type;
  return node;
}

static Iris_Node* Iris_ParserNewIfStmt(Iris_Arena* arena, Iris_Location* loc, ptr_t outer_body)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_IF);
  node->as.branch.body.parent = outer_body;
  Iris_ArrayNew(node->as.branch.body.nodes, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.branch.body.nodes.buff) Iris_Panic("could not allocate memory for body buffer");
  Iris_ArrayNew(node->as.branch.next_conds, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.branch.next_conds.buff) Iris_Panic("could not allocate memory for next conditions buffer");
  return node;
}

static Iris_Node* Iris_ParserNewForStmt(Iris_Arena* arena, Iris_Location* loc, ptr_t outer_body)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_FOR);
  node->as.loop.init = null;
  node->as.loop.cond = null;
  node->as.loop.inc = null;
  node->as.loop.body.parent = outer_body;
  Iris_ArrayNew(node->as.loop.body.nodes, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.loop.body.nodes.buff) Iris_Panic("could not allocate memory for body buffer");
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
  }
  else if(kind == NODE_LIT_ARR)
  {
    Iris_ArrayNew(node->as.lit.as.arr, IRIS_PARSER_DEF_ARR_CAP);
    if(!node->as.lit.as.arr.buff) Iris_Panic("could not allocate memory for array items buffer");
  }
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

static Iris_Node* Iris_ParserNewIndexAccessExpr(Iris_Arena* arena, Iris_Location* loc, ptr_t var, ptr_t index)
{
  Iris_Node* node = Iris_ParserNewNode(arena, loc, NODE_INDEX_ACCESS);
  node->as.index_access.index = index;
  node->as.index_access.var = var;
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

static Iris_Node* Iris_ParserNewFnCallExpr(Iris_Arena* arena, Iris_Token* token)
{
  Iris_Node* node = Iris_ParserNewNode(arena, &token->loc, NODE_FN_CALL);
  node->as.fn_call.symbol = Iris_ParserTokenToString(arena, token);
  Iris_ArrayNew(node->as.fn_call.nodes, IRIS_PARSER_DEF_ARR_CAP);
  if(!node->as.fn_call.nodes.buff) Iris_Panic("could not allocate memory for function arguments buffer");
  return node;
}

static Iris_Node* Iris_ParserParseFnCallExpr(Iris* iris, Iris_Module* module)
{
  Iris_Node* child = null;
  Iris_Token* token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));
  Iris_Node* node = Iris_ParserNewFnCallExpr(iris->mem, token);

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LPAR));
  while(Iris_ParserParseUntil(module, Iris_ParserTKL(TK_RPAR)))
  {
    child = Iris_ParserParseBinExpr(iris, module, module->parser.ctx.local, 0);
    Iris_ParserNodesPush(&node->as.fn_call.nodes, child);
    if(Iris_LexerPickToken(module, 0)->kind == TK_COMMA) Iris_LexerConsumeToken(module);
  }
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RPAR));
  
  return node;
}

// TODO: Add posibility to access nested structures.
static Iris_Node* Iris_ParserParseMemberAccess(Iris* iris, Iris_Module* module, Iris_VarStmt* var)
{
  Iris_Node* node = null;
  Iris_Token* token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));
  Iris_StrctMember* member = null;

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_COLON));
  token = Iris_ParserExpectAndPick(module, 0, Iris_ParserTKL(TK_IDENT));
  member = Iris_ParserStrctGetMember(&Iris_As(Iris_StrctDefStmt*, var->type.as.strct)->members, token->ptr, token->len);

  if(!member)
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_NOT_FOUND, &token->loc, "could not find struct member \"%.*s\"", Iris_As(i32_t, token->len), token->ptr);

  node = Iris_ParserNewNode(iris->mem, &token->loc, NODE_MEMBER_ACCESS);
  node->as.member_access.member = *member;
  node->as.member_access.def = var->type.as.strct;
  if(Iris_ParserIsFnCall(module)) node->as.member_access.member.val = Iris_ParserParseFnCallExpr(iris, module);
  else Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));

  return node;
}

static Iris_Node* Iris_ParserParsePrimaryExpr(Iris* iris, Iris_Module* module, Iris_BodyStmt* body)
{
  Iris_Token* token = Iris_LexerPickToken(module, 0);
  Iris_Node* node = null;
  Iris_Node* child = null;
  Iris_Node* def = null;
  Iris_Type type = {0};

  if(Iris_ParserIs(token, TK_LIT_NUM))
  {
    Iris_LexerConsumeToken(module);
    type.kind = Iris_ParserTokenToTypeKind(token);
    type.is_signed = !!Iris_ParserIsSigned(token);
    type.size = Iris_ParserTypeKindToSize(type.kind);
    node = Iris_ParserNewLitExpr(iris->mem, &token->loc, &type, NODE_LIT);
    node->as.lit.as.num = *token;
  }
  else if(Iris_ParserIs(token, TK_LIT_BOOL))
  {
    Iris_LexerConsumeToken(module);
    type.kind = TP_BOOL;
    type.size = Iris_ParserTypeKindToSize(type.kind);
    node = Iris_ParserNewLitExpr(iris->mem, &token->loc, &type, NODE_LIT);
    node->as.lit.as.num = *token;
  } 
  else if(Iris_ParserIs(token, TK_IDENT))
  {
    if(Iris_ParserIsFnCall(module))
    {
      node = Iris_ParserParseFnCallExpr(iris, module);
    }
    else
    {
      if(!(def = Iris_ParserScopeGet(body, token->ptr, token->len, NODE_VAR, true)))
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_NOT_FOUND, &token->loc, "can not find variable \"%.*s\"", Iris_As(i32_t, token->len), token->ptr);
      
      if(Iris_ParserIsIndexAccess(module))
      {
        Iris_LexerConsumeToken(module);
        Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LSBRACKET));
        node = Iris_ParserNewIndexAccessExpr(iris->mem, &token->loc, &def->as.var, Iris_ParserParseBinExpr(iris, module, body, 0));
        Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RSBRACKET));
      }
      else if(Iris_ParserIsMemberAccess(module))
      {
        node = Iris_ParserParseMemberAccess(iris, module, &def->as.var);
      }
      else
      {
        node = Iris_ParserNewNode(iris->mem, &token->loc, NODE_IDENT);
        node->as.var = def->as.var;
        Iris_LexerConsumeToken(module);
      }
    }
  }
  else if(Iris_ParserIs(token, TK_LSBRACKET))
  {
    node = Iris_ParserNewLitExpr(iris->mem, &token->loc, null, NODE_LIT_ARR);
    
    Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LSBRACKET));
    while((token = Iris_ParserParseUntil(module, Iris_ParserTKL(TK_RSBRACKET))))
    {
      child = Iris_ParserParseBinExpr(iris, module, body, 0);
      Iris_ParserNodesPush(&node->as.lit.as.arr, child);
      if(Iris_LexerPickToken(module, 0)->kind == TK_COMMA) Iris_LexerConsumeToken(module);
    }
    Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RSBRACKET));
  }
  else if(Iris_ParserIs(token, TK_LPAR))
  {
    Iris_LexerConsumeToken(module);
    node = Iris_ParserParseBinExpr(iris, module, body, 0);
    Iris_LexerConsumeToken(module);
  }

  return node;
}

static Iris_Node* Iris_ParserParseUnaryExpr(Iris* iris, Iris_Module* module, Iris_BodyStmt* body)
{
  Iris_Token* token = Iris_LexerPickToken(module, 0);
  Iris_Node* node = null;
  Iris_OpKind op = OP_UNKNOWN;

  if(Iris_ParserIs(token, TK_NOT) || Iris_ParserIs(token, TK_OPERSANT) || Iris_ParserIs(token, TK_STAR) || Iris_ParserIs(token, TK_MINUS))
  {
    Iris_LexerConsumeToken(module);

    if(Iris_ParserIs(token, TK_NOT))
      op = OP_NOT;
    else if(Iris_ParserIs(token, TK_OPERSANT))
      op = OP_REF;
    else if(Iris_ParserIs(token, TK_STAR))
      op = OP_DEREF;
    else if(Iris_ParserIs(token, TK_MINUS))
      op = OP_NEG;
    
    node = Iris_ParserNewUnaryExpr(iris->mem, &token->loc, op, Iris_ParserParsePrimaryExpr(iris, module, body));
  }
  else
    node = Iris_ParserParsePrimaryExpr(iris, module, body);

  return node;
}

static Iris_Node* Iris_ParserParseBinExpr(Iris* iris, Iris_Module* module, Iris_BodyStmt* body, i8_t min_bp)
{
  Iris_Node* ls = Iris_ParserParseUnaryExpr(iris, module, body);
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
      rs = Iris_ParserParseBinExpr(iris, module, body, curr_bp);
      ls = Iris_ParserNewBinExpr(iris->mem, &token->loc, ls, op, rs);
    }
  }

  return ls;
}

static Iris_Type Iris_ParserParseType(Iris* iris, Iris_Module* module)
{
  Iris_Token* typename = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT, TK_TYPE));
  Iris_Token* token = Iris_LexerPickToken(module, 0);
  Iris_Type type = {0};

  type.is_signed = !!Iris_ParserIsSigned(typename);
  type.kind = Iris_ParserTokenToTypeKind(typename);

  if(Iris_ParserIs(token, TK_LSBRACKET) || Iris_ParserIs(token, TK_STAR))
  {
    if(token->kind == TK_LSBRACKET)
    {
      Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LSBRACKET));
      Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RSBRACKET));
    }
    else
      Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_STAR));
    
    type.as.base = Iris_ArenaAlloc(iris->mem, sizeof(Iris_Type));
    Iris_As(Iris_Type*, type.as.base)->kind = type.kind;
    Iris_As(Iris_Type*, type.as.base)->size = Iris_ParserTypeKindToSize(type.kind); 
    type.kind = TP_PTR;
  }

  type.size = Iris_ParserTypeKindToSize(type.kind);

  return type;
}

static Iris_Node* Iris_ParserParseVarStmt(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = null;
  Iris_Node* node = null;
  Iris_Type type = {0};

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_VAR));
  token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));
  
  if(Iris_ParserScopeGet(module->parser.ctx.local, token->ptr, token->len, NODE_VAR, false))
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_REDEFINED, &token->loc, "redefenition of \"%.*s\"", Iris_As(i32_t, token->len), token->ptr);
  
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_COLON));
  type = Iris_ParserParseType(iris, module);
  node = Iris_ParserNewVarStmt(iris->mem, token, &type);
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_ASSIGN));
  node->as.var.is_local = !!module->parser.ctx.fn;
  node->as.var.is_namespace = false;
  node->as.var.is_arg = false;
  node->as.var.val = Iris_ParserParseBinExpr(iris, module, module->parser.ctx.local, 0);

  return node;
}

static Iris_Node* Iris_ParserParseRetStmt(Iris* iris, Iris_Module* module)
{
  Iris_Node* node = null;
  Iris_Token* token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RET));
  node = Iris_ParserNewNode(iris->mem, &token->loc, NODE_RET);
  node->as.ret = Iris_ParserParseBinExpr(iris, module, &module->parser.ctx.fn->body, 0);
  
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
    arg = Iris_ParserNewVarStmt(iris->mem, token, &type);
    arg->as.var.is_local = true;
    arg->as.var.is_namespace = false;
    arg->as.var.is_arg = true;
    Iris_ParserNodesPush(&module->parser.ctx.local->nodes, arg);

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
  Iris_ParserParseBodyStmt(iris, module);
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RBRACE));
}

static Iris_Node* Iris_ParserParseFnDefStmt(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = null;
  Iris_Node* node = null;
  Iris_ParserCtx ctx = {0};

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_FN));
  token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IDENT));
  
  if(Iris_ParserScopeGet(module->parser.ctx.local, token->ptr, token->len, NODE_DEF_FN, true))
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_REDEFINED, &token->loc, "redefenition of function \"%.*s\"", Iris_As(i32_t, token->len), token->ptr);
  
  node = Iris_ParserNewFnDefStmt(iris->mem, token, module->parser.ctx.local);

  ctx.fn = &node->as.fn_def;
  ctx.global = &node->as.fn_def.body;
  ctx.local = &node->as.fn_def.body;
  ctx = Iris_ParserSwitchCtx(module, &ctx);
  
  Iris_ParserParseFnDefStmtArgs(iris, module);
  
  if(Iris_LexerPickToken(module, 0)->kind == TK_SEMI)
  {
    Iris_LexerConsumeToken(module);
    node->as.fn_def.is_type = true;
  }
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
  node = Iris_ParserNewIfStmt(iris->mem, &token->loc, module->parser.ctx.local);
  node->as.branch.cond = token->kind == TK_ELSE ? null : Iris_ParserParseBinExpr(iris, module, module->parser.ctx.local, 0);
  
  ctx.fn = module->parser.ctx.fn;
  ctx.global = module->parser.ctx.global;
  ctx.local = &node->as.branch.body;
  ctx = Iris_ParserSwitchCtx(module, &ctx);
  
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LBRACE));
  Iris_ParserParseBodyStmt(iris, module);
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
  node = Iris_ParserNewIfStmt(iris->mem, &token->loc, module->parser.ctx.local);
  node->as.branch.cond = Iris_ParserParseBinExpr(iris, module, module->parser.ctx.local, 0);
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_SEMI));
  
  ctx.local = &node->as.branch.body;
  ctx.global = module->parser.ctx.global;
  ctx.fn = module->parser.ctx.fn;
  ctx = Iris_ParserSwitchCtx(module, &ctx);

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LBRACE));
  Iris_ParserParseBodyStmt(iris, module);
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RBRACE));
  
  while(Iris_ParserParseAll(module, Iris_ParserTKL(TK_ELIF, TK_ELSE)))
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
  node = Iris_ParserNewForStmt(iris->mem, &token->loc, module->parser.ctx.local);
  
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
    Iris_ParserNodesPush(&module->parser.ctx.local->nodes, node->as.loop.init);
  }
  
  node->as.loop.cond = Iris_ParserParseBinExpr(iris, module, module->parser.ctx.local, 0);
  token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_SEMI));
  
  node->as.loop.inc = Iris_ParserParseBinExpr(iris, module, module->parser.ctx.local, 0);
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_SEMI));
  
  if(node->as.loop.inc)
  {
    if(!Iris_ParserIs(Iris_As(Iris_Node*, node->as.loop.inc), NODE_BIN))                                                                       
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected assign expression but got \"%s\"", Iris_ParserNodeKindToString(Iris_As(Iris_Node*, node->as.loop.inc)->kind));
    else if(Iris_ParserIs(Iris_As(Iris_Node*, node->as.loop.inc), NODE_BIN) && !Iris_ParserIsOp(&Iris_As(Iris_Node*, node->as.loop.inc)->as.bin, OP_ASSIGN))
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "expected assign expression bug got \"%s\"", Iris_ParserOpKindToString(Iris_As(Iris_Node*, node->as.loop.inc)->as.bin.op));
  }

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_LBRACE));
  Iris_ParserParseBodyStmt(iris, module);
  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_RBRACE));

  Iris_ParserRestoreCtx(module, &ctx);

  return node;
}

static Iris_Node* Iris_ParserParseExprtStmt(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_EXPRT));
  Iris_Exprt exprt = {0};

  exprt.node = Iris_ParserParseStmtOrExpr(iris, module);

  if(exprt.node->kind != NODE_DEF_FN && exprt.node->kind != NODE_VAR)
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "only structures, functions and variables can be exported");

  Iris_ArrayPush(module->exprts, exprt);
  if(!module->exprts.buff) Iris_Panic("could not push export into exports table");

  return exprt.node;
}

static Iris_Node* Iris_ParserImprtToStrctDefStmt(Iris* iris, Iris_Exprts* exprts, Iris_Token* name)
{
  Iris_Node* node = Iris_ParserNewStrctDefStmt(iris->mem, name);
  Iris_StrctMember member = {0};

  for(size_t i = 0; i < exprts->len; i++)
  {
    member.offset = node->as.strct_def.size;
    
    if(exprts->buff[i].node->kind == NODE_VAR)
    {
      member.symbol = exprts->buff[i].node->as.var.symbol;
      member.type = exprts->buff[i].node->as.var.type;
      member.val = exprts->buff[i].node->as.var.val;
    }
    else
    {
      member.symbol = exprts->buff[i].node->as.fn_def.symbol;
      member.val = exprts->buff[i].node;
      member.type.as.fn = &exprts->buff[i].node->as.fn_def;
      member.type.kind = TP_FN_PTR;
      member.type.size = Iris_ParserTypeKindToSize(member.type.kind);
    }
    
    node->as.strct_def.size += member.type.size;
    Iris_ArrayPush(node->as.strct_def.members, member);
    if(!node->as.strct_def.members.buff) Iris_Panic("could not add member into namespacee");
  }

  return node;
}

// TODO: Add importing of standart library.
static void_t Iris_ParserParseImprtStmt(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = null;
  Iris_Node* node = null;
  Iris_Node* tmp = null;
  Iris_Module imported = {0};
  Iris_Type type = {0};
  Iris_String path = {0};
  Iris_String name = {0};
  Iris_NativeLibrary lib = {0};
  size_t dep = 0;

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_IMPRT));
  token = Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_MODULE));

  if(Iris_HasPrefix(token->ptr, "std:"))
  {}
  else if(Iris_HasPrefix(token->ptr, "native:sys:") || Iris_HasPrefix(token->ptr, "native:"))
  {
    lib.is_sys = Iris_HasPrefix(token->ptr, "native:sys:");
    lib.path = lib.is_sys ? Iris_ParserImprtTokenToString(iris->mem, token) : Iris_ParserTokenToString(iris->mem, token);
    Iris_ArrayPush(iris->libs, lib);
    if(!iris->libs.buff) Iris_Panic("could not expand libraries buffer");
  }
  else
  {
    name = Iris_ParserImprtTokenToString(iris->mem, token);
    path = Iris_ParserTokenToString(iris->mem, token);
    
    if(Iris_StrnCmp(path.buff, module->src.path.buff, Iris_Max(path.len, module->src.path.len)))
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_IMPRT, &token->loc, "cyclic import of \"%.*s\"", Iris_As(i32_t, path.len), path.buff);

    dep = Iris_ModuleLoad(iris, &path);
    if(!module->deps.buff) Iris_Panic("could not expand dependencies buffer");
    Iris_ArrayPush(module->deps, dep);
    imported = iris->modules.buff[dep];

    tmp = Iris_ParserImprtToStrctDefStmt(iris, &imported.exprts, token);
    type.as.strct = &tmp->as.strct_def;
    type.size = Iris_As(Iris_StrctDefStmt*, type.as.strct)->size;
    type.kind = TP_STRCT;

    node = Iris_ParserNewVarStmtString(iris->mem, &token->loc, &name, &type);
    node->as.var.val = Iris_ParserNewLitExpr(iris->mem, &token->loc, &type, NODE_LIT_STRCT);
    node->as.var.is_namespace = true;
    Iris_As(Iris_Node*, node->as.var.val)->as.lit.as.strct = Iris_As(Iris_StrctDefStmt*, type.as.strct)->members;
    Iris_ParserNodesPush(&module->parser.ctx.global->nodes, node);
  }

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_SEMI));
}

static void_t Iris_ParserParseBodyStmt(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = null;
  Iris_Node* child = null;

  while((token = Iris_ParserParseUntil(module, Iris_ParserTKL(TK_RBRACE, TK_EOF))))
  {
    child = Iris_ParserParseStmtOrExpr(iris, module);
    Iris_ParserNodesPush(&module->parser.ctx.local->nodes, child);
  }
}

static Iris_Node* Iris_ParserParseStmtOrExpr(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = Iris_LexerPickToken(module, 0);
  Iris_Node* node = null;
  
  if(Iris_ParserIs(token, TK_IMPRT))
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_SYNTAX, &token->loc, "\"imprt\" statement must be on the top of the file");
  else if(Iris_ParserIs(token, TK_EXPRT))
    return Iris_ParserParseExprtStmt(iris, module);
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
    node = Iris_ParserParseBinExpr(iris, module, module->parser.ctx.local, 0);

  Iris_ParserExpectAndConsume(module, Iris_ParserTKL(TK_SEMI));
  
  return node;
}

static void_t Iris_ParserParseTopLevelStmt(Iris* iris, Iris_Module* module)
{
  Iris_Token* token = Iris_LexerPickToken(module, 0);

  while((token = Iris_ParserParseAll(module, Iris_ParserTKL(TK_IMPRT))))
    if(Iris_ParserIs(token, TK_IMPRT)) Iris_ParserParseImprtStmt(iris, module);  
}

static void_t Iris_ParserResolveRecursive(Iris_Node* node, Iris_BodyStmt* body)
{
  Iris_Node* tmp = null;
  Iris_Node* decl = null;

  if(node->kind == NODE_BODY)
  {
    for(size_t i = 0; i < node->as.body.nodes.len; i++)
      Iris_ParserResolveRecursive(node->as.body.nodes.buff[i], &node->as.body);
  }
  else if(node->kind == NODE_DEF_FN)
  {
    for(size_t i = 0; i < node->as.fn_def.body.nodes.len; i++)
      Iris_ParserResolveRecursive(node->as.fn_def.body.nodes.buff[i], &node->as.fn_def.body); 
  }
  else if(node->kind == NODE_IF)
  {
    Iris_ParserResolveRecursive(node->as.branch.cond, body);
    for(size_t i = 0; i < node->as.branch.body.nodes.len; i++)
      Iris_ParserResolveRecursive(node->as.branch.body.nodes.buff[i], &node->as.branch.body);
    for(size_t i = 0; i < node->as.branch.next_conds.len; i++)
    {
      tmp = node->as.branch.next_conds.buff[i];

      if(tmp->as.branch.cond)
        Iris_ParserResolveRecursive(tmp->as.branch.cond, body);

      for(size_t j = 0; j < tmp->as.branch.body.nodes.len; j++)
        Iris_ParserResolveRecursive(tmp->as.branch.body.nodes.buff[j], &tmp->as.branch.body);
    }
  }
  else if(node->kind == NODE_FOR)
  {
    Iris_ParserResolveRecursive(node->as.loop.init, &node->as.loop.body);
    Iris_ParserResolveRecursive(node->as.loop.cond, &node->as.loop.body);
    Iris_ParserResolveRecursive(node->as.loop.inc, &node->as.loop.body);
    for(size_t i = 0; i < node->as.loop.body.nodes.len; i++)
      Iris_ParserResolveRecursive(node->as.loop.body.nodes.buff[i], &node->as.loop.body);
  }
  else if(node->kind == NODE_RET)
  {
    if(node->as.ret) Iris_ParserResolveRecursive(node->as.ret, body);
  }
  else if(node->kind == NODE_VAR)
  {
    if(node->as.var.val) Iris_ParserResolveRecursive(node->as.var.val, body);
  }
  else if(node->kind == NODE_UNARY)
  {
    Iris_ParserResolveRecursive(node->as.unary.operand, body);
  }
  else if(node->kind == NODE_BIN)
  {
    Iris_ParserResolveRecursive(node->as.bin.ls, body);
    Iris_ParserResolveRecursive(node->as.bin.rs, body);
  }
  else if(node->kind == NODE_LIT_ARR)
  {
    for(size_t i = 0; i < node->as.lit.as.arr.len; i++) Iris_ParserResolveRecursive(node->as.lit.as.arr.buff[i], body);
  }
  else if(node->kind == NODE_FN_CALL)
  {
    decl = Iris_ParserScopeGet(body, node->as.fn_call.symbol.buff, node->as.fn_call.symbol.len, NODE_DEF_FN, true);
    node->as.fn_call.def = decl;

    if(!decl)
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_NOT_FOUND, &node->loc, "could not found function \"%.*s\"",
        Iris_As(i32_t, node->as.fn_call.symbol.len), node->as.fn_call.symbol.buff);
    for(size_t i = 0; i < node->as.fn_call.nodes.len; i++)
      Iris_ParserResolveRecursive(node->as.fn_call.nodes.buff[i], body);
  }
}

void_t Iris_ParserResolve(Iris_Module* module)
{
  Iris_ParserResolveRecursive(module->parser.root, &module->parser.root->as.body);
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
  Iris_ParserParseTopLevelStmt(iris, module);
  Iris_ParserParseBodyStmt(iris, module);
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
    case NODE_DEF_FN:
    {
      printf("%.*s\n", Iris_As(i32_t, node->as.fn_def.symbol.len), node->as.fn_def.symbol.buff);
      depth += depth_step;
      for(size_t i = 0; i < node->as.fn_def.body.nodes.len; i++) Iris_ParserDump(node->as.fn_def.body.nodes.buff[i]);
      depth -= depth_step;
    } break;
    case NODE_DEF_STRCT:
    {
      printf("%.*s[%zu]\n", Iris_As(i32_t, node->as.strct_def.symbol.len), node->as.strct_def.symbol.buff, node->as.strct_def.size);
    } break;
    case NODE_FN_CALL:
    {
      printf("%.*s\n", Iris_As(i32_t, node->as.fn_call.symbol.len), node->as.fn_call.symbol.buff);
      depth += depth_step;
      for(size_t i = 0; i < node->as.fn_call.nodes.len; i++) Iris_ParserDump(node->as.fn_call.nodes.buff[i]);
      depth -= depth_step;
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
      printf("%.*s[is_local:%i, is_namespace:%i]\n", 
        Iris_As(i32_t, node->as.var.symbol.len), node->as.var.symbol.buff, 
        node->as.var.is_local, node->as.var.is_namespace);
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
      printf("%.*s\n", Iris_As(i32_t, node->as.var.symbol.len), node->as.var.symbol.buff);
    } break;
    case NODE_LIT:
    {
      printf("%.*s\n", Iris_As(i32_t, node->as.lit.as.num.len), node->as.lit.as.num.ptr);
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
      Iris_StrctDefStmt* def = node->as.member_access.def;
      printf("%.*s:%.*s[%li]:\n", 
        Iris_As(i32_t, def->symbol.len), def->symbol.buff, 
        Iris_As(i32_t, node->as.member_access.member.symbol.len), node->as.member_access.member.symbol.buff, 
        node->as.member_access.member.offset);
      if(node->as.member_access.member.type.kind == TP_FN_PTR)
      {
        depth += depth_step;
        Iris_ParserDump(node->as.member_access.member.val);
        depth -= depth_step;
      }
    } break;
    case NODE_INDEX_ACCESS:
    {
      Iris_VarStmt* var = node->as.index_access.var;
      printf("%.*s[]\n", Iris_As(i32_t, var->symbol.len), var->symbol.buff);
      depth += depth_step;
      Iris_ParserDump(node->as.index_access.index);
      depth -= depth_step;
    } break;
    case NODE_LIT_STRCT:
    {
      Iris_StrctDefStmt* strct = node->as.lit.type.as.strct;
      printf("%.*s[size:%li]:\n", Iris_As(i32_t, strct->symbol.len), strct->symbol.buff, node->as.lit.type.size);
      for(size_t i = 0; i < node->as.lit.as.strct.len; i++)
      {
        depth += depth_step;
        Iris_ParserDump(node->as.lit.as.strct.buff[i].val);
        depth -= depth_step;
      }
    } break;
    case NODE_UNKNOWN:
    default:
      printf("\n");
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

const char_t* Iris_ParserTypeToString(const Iris_Type* type)
{
  if(type->kind == TP_VOID)   return "void";
  if(type->kind == TP_PTR)    return "ptr";
  if(type->kind == TP_FN_PTR) return "fnptr";
  if(type->kind == TP_BOOL)   return "bool";
  if(type->kind == TP_F32)    return "f32";
  if(type->kind == TP_F64)    return "f64";
  if(type->kind == TP_I8 && !type->is_signed)
    return "u8";
  if(type->kind == TP_I16 && !type->is_signed)
    return "u16";
  if(type->kind == TP_I32 && !type->is_signed)
    return "u32";
  if(type->kind == TP_I64 && !type->is_signed)
    return "u64";
  if(type->kind == TP_I8)     return "i8";
  if(type->kind == TP_I16)    return "i16";
  if(type->kind == TP_I32)    return "i32";
  if(type->kind == TP_I64)    return "i64";
  Iris_Panic("could not convert type \"%i\" to string", type->kind);
}

size_t Iris_ParserTypeKindToSize(Iris_TypeKind kind)
{
  switch(kind)
  {
    case TP_VOID:
    case TP_STRCT:  return 0;
    case TP_BOOL:
    case TP_I8:     return 1;
    case TP_I16:    return 2;
    case TP_I32:
    case TP_F32:    return 4;
    case TP_PTR:
    case TP_FN_PTR:
    case TP_I64:
    case TP_F64:    return 8;
    case TP_UNKNOWN:
    default:
      Iris_Panic("Unknown type kind");
  }
}
