#include "iris/sema.h"

static bool_t Iris_SemaTypeMatch(const Iris_Type* lt, const Iris_Type* rt);
static void_t Iris_SemaAnalyseNode(Iris_Parser* parser, Iris_Node* node);

static bool_t Iris_SemaIsCompatibleWithOp(Iris_TypeKind kind, Iris_OpKind op, bool_t is_ident)
{
  switch(op)
  {
    case OP_DEREF:
      return kind == TP_I64 || kind == TP_PTR;
    case OP_REF:
      return is_ident;
    case OP_BIT_AND:
    case OP_BIT_NOT:
    case OP_BIT_OR:
    case OP_BIT_XOR:
    case OP_BIT_LSHT:
    case OP_BIT_RSHT:
      return Iris_SemaIsInt(kind);
    case OP_PLUS:
    case OP_MINUS:
    case OP_MUL:
    case OP_DIV:
    case OP_MOD:
    case OP_NOT:
    case OP_ASSIGN:
    case OP_NEQ:
    case OP_EQ:
    case OP_EGT:
    case OP_ELT:
    case OP_GT:
    case OP_LT:
    case OP_AND:
    case OP_OR:
    case OP_NEG:
      return Iris_SemaIsInt(kind) || Iris_SemaIsFloat(kind);
    case OP_UNKNOWN:
      Iris_Panic("can not check type compatibility for \"%s\" operation", Iris_ParserOpKindToString(OP_UNKNOWN));
    default:
      return false;
  }
}

static bool_t Iris_SemaStructTypeMatch(const Iris_Type* lt, const Iris_Type* rt)
{
  const Iris_StrctDefStmt* lt_strct = lt->data;
  const Iris_StrctDefStmt* rt_strct = rt->data;
  Iris_StrctMember lt_member = {0};
  Iris_StrctMember rt_member = {0};

  if(lt_strct->members.len != rt_strct->members.len) return false;

  for(size_t i = 0; i < lt_strct->members.len; i++)
  {
    lt_member = lt_strct->members.buff[i];
    rt_member = rt_strct->members.buff[i];

    // TODO: Implement type checking for function signatures.
    if(lt_member.type.kind == TP_FN_PTR)
    {}
    else
    {
      if(!Iris_SemaTypeMatch(&lt_member.type, &rt_member.type)) return false;
    }
  }

  return true;
}

static bool_t Iris_SemaTypeMatch(const Iris_Type* lt, const Iris_Type* rt)
{
  switch(lt->kind)
  {
    case TP_I8:
    case TP_BOOL:
    case TP_CHAR:
      return rt->kind == TP_I8 || rt->kind == TP_BOOL || rt->kind == TP_CHAR;
    case TP_I16:
      return rt->kind == TP_I8 || rt->kind == TP_BOOL || rt->kind == TP_CHAR || rt->kind == TP_I16;
    case TP_I32:
      return rt->kind == TP_I8 || rt->kind == TP_BOOL || rt->kind == TP_CHAR || rt->kind == TP_I16 || rt->kind == TP_I32;
    case TP_I64:
    case TP_PTR:
    case TP_FN_PTR:
      return rt->kind == TP_I8 || rt->kind == TP_BOOL || rt->kind == TP_CHAR || rt->kind == TP_I16 || rt->kind == TP_I32 || rt->kind == TP_I64 || rt->kind == TP_PTR || rt->kind == TP_FN_PTR;
    case TP_F32:
      return rt->kind == TP_F32;
    case TP_F64:
      return rt->kind == TP_F32 || rt->kind == TP_F64;
    case TP_STRCT:
      if(rt->kind != TP_STRCT) return false;
      return Iris_SemaStructTypeMatch(lt, rt);
    case TP_VOID:
      return rt->kind == TP_VOID;
    case TP_UNKNOWN:
    default:
      return false;
  }
}

static void_t Iris_SemaAnalyseNode(Iris_Parser* parser, Iris_Node* node)
{
  Iris_FnDefStmt* fndef = null;
  Iris_Node* tmp = null;
  Iris_Type lt = {0};
  Iris_Type rt = {0};
  
  if(node->kind == NODE_BODY)
  {
    for(size_t i = 0; i < node->as.body.nodes.len; i++) Iris_SemaAnalyseNode(parser, node->as.body.nodes.buff[i]);
  }
  else if(node->kind == NODE_DEF_FN && !node->as.fn_def.is_decl)
  {
    for(size_t i = 0; i < node->as.fn_def.body.nodes.len; i++) Iris_SemaAnalyseNode(parser, node->as.fn_def.body.nodes.buff[i]);
   
    if(Iris_ArrayAtBack(node->as.fn_def.body.nodes))
    {
      tmp = *Iris_ArrayAtBack(node->as.fn_def.body.nodes);
      lt = Iris_SemaGetType(tmp);

      if((tmp->kind == NODE_RET && tmp->as.ret && !Iris_SemaTypeMatch(&lt, &node->as.fn_def.ret_type)) ||
         (tmp->kind == NODE_RET && !tmp->as.ret && node->as.fn_def.ret_type.kind != TP_VOID))
         Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &tmp->loc, "function \"%s\" return type \"%s\" does not match type of return statement \"%s\"", 
          node->as.fn_def.symbol.buff, Iris_ParserTypeToString(&node->as.fn_def.ret_type), Iris_ParserTypeToString(&lt));
      else if(tmp->kind != NODE_RET && node->as.fn_def.ret_type.kind != TP_VOID)
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &tmp->loc, "function \"%s\" return type is \"%s\" but is missing a return statement", 
          node->as.fn_def.symbol.buff, Iris_ParserTypeToString(&node->as.fn_def.ret_type));
    }
    else
    {
      if(node->as.fn_def.ret_type.kind != TP_VOID)
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "function \"%s\" return type is \"%s\" but is missing a return statement", 
          node->as.fn_def.symbol.buff, Iris_ParserTypeToString(&node->as.fn_def.ret_type));
    }
  }
  else if(node->kind == NODE_VAR && !node->as.var.is_arg && !node->as.var.is_namespace)
  {
    tmp = node->as.var.val;
    Iris_SemaAnalyseNode(parser, tmp);
    lt = Iris_SemaGetType(tmp);

    if(!Iris_SemaTypeMatch(&node->as.var.type, &lt))
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "can not store value of type \"%s\" into variable with type \"%s\"",
        Iris_ParserTypeToString(&lt), Iris_ParserTypeToString(&node->as.var.type));
  }
  else if(node->kind == NODE_IF)
  {
    if(node->as.branch.cond) Iris_SemaAnalyseNode(parser, node->as.branch.cond);
    for(size_t i = 0; i < node->as.branch.body.nodes.len; i++) Iris_SemaAnalyseNode(parser, node->as.branch.body.nodes.buff[i]);
    for(size_t i = 0; i < node->as.branch.next_conds.len; i++) Iris_SemaAnalyseNode(parser, node->as.branch.next_conds.buff[i]);
  }
  else if(node->kind == NODE_FOR)
  {
    if(node->as.loop.init) Iris_SemaAnalyseNode(parser, node->as.loop.init);
    if(node->as.loop.cond) Iris_SemaAnalyseNode(parser, node->as.loop.cond);
    if(node->as.loop.inc) Iris_SemaAnalyseNode(parser, node->as.loop.inc);
    for(size_t i = 0; i < node->as.loop.body.nodes.len; i++) Iris_SemaAnalyseNode(parser, node->as.loop.body.nodes.buff[i]);
  }
  else if(node->kind == NODE_RET)
  {
    if(node->as.ret) Iris_SemaAnalyseNode(parser, node->as.ret);
  }
  else if(node->kind == NODE_LIT_STRCT)
  {
    for(size_t i = 0; i < node->as.lit.as.strct.len; i++) Iris_SemaAnalyseNode(parser, node->as.lit.as.strct.buff[i].val);
  }
  else if(node->kind == NODE_FN_CALL || node->kind == NODE_MEMBER_CALL)
  {
    if(node->kind == NODE_MEMBER_CALL)
      node = node->as.member_access.member.val;
    fndef = node->as.fn_call.def;

    if(Iris_As(ssize_t, fndef->body.nodes.len - node->as.fn_call.args.len) < 0)
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "function %s accept %d count of arguments, but was passed %li", 
        fndef->symbol.buff, 0, node->as.fn_call.args.len);

    for(size_t i = 0; i < node->as.fn_call.args.len; i++)
    {
      Iris_SemaAnalyseNode(parser, node->as.fn_call.args.buff[i]);
      lt = Iris_As(Iris_Node*, fndef->body.nodes.buff[i])->as.var.type;
      rt = Iris_SemaGetType(node->as.fn_call.args.buff[i]);
      
      if(!Iris_SemaTypeMatch(&lt, &rt))
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "incompatible type for argument %zu of function %s", i + 1, fndef->symbol.buff);
    }
  }
  else if(node->kind == NODE_UNARY)
  {
    bool_t is_ident = false;

    tmp = node->as.unary.operand;
    Iris_SemaAnalyseNode(parser, tmp);
    lt = Iris_SemaGetType(tmp);
    is_ident = tmp->kind == NODE_IDENT || tmp->kind == NODE_MEMBER_ACCESS;

    if(!Iris_SemaIsCompatibleWithOp(lt.kind, node->as.unary.op, is_ident))
    {
      if(node->as.unary.op == OP_REF)
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "references can only be taken from variables");
      else
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "can not use operator \"%s\" with type \"%s\"",
          Iris_ParserOpKindToString(node->as.unary.op), Iris_ParserTypeToString(&lt));
    }

    node->as.unary.type = lt;
  }
  else if(node->kind == NODE_BIN)
  {
    Iris_SemaAnalyseNode(parser, node->as.bin.ls);
    Iris_SemaAnalyseNode(parser, node->as.bin.rs);
    lt = Iris_SemaGetType(node->as.bin.ls);
    rt = Iris_SemaGetType(node->as.bin.rs);
    
    if(node->as.bin.op == OP_ASSIGN)
    {
      tmp = node->as.bin.ls;
      lt = Iris_SemaGetType(tmp);

      if(tmp->kind == NODE_UNARY && tmp->as.unary.op == OP_DEREF)
        lt = *Iris_As(Iris_Type*, tmp->as.unary.type.data);

      if(!Iris_SemaTypeMatch(&lt, &rt))
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &tmp->loc, "can not store value of type \"%s\" into variable with type \"%s\"",
          Iris_ParserTypeToString(&rt), Iris_ParserTypeToString(&lt));
    }
    else
    {
      bool_t is_ident = Iris_As(Iris_Node*, node->as.bin.ls)->kind == NODE_IDENT || Iris_As(Iris_Node*, node->as.bin.ls)->kind == NODE_MEMBER_ACCESS;
      
      if(!Iris_SemaTypeMatch(&lt, &rt))
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "incompatible types \"%s\" and \"%s\"",
          Iris_ParserTypeToString(&lt), Iris_ParserTypeToString(&rt));
      if(!Iris_SemaIsCompatibleWithOp(lt.kind, node->as.bin.op, is_ident))
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "can not use operator \"%s\" with type \"%s\"",
          Iris_ParserOpKindToString(node->as.bin.op), Iris_ParserTypeToString(&lt));
      if(!Iris_SemaIsCompatibleWithOp(rt.kind, node->as.bin.op, is_ident))
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "can not use operator \"%s\" with type \"%s\"",
          Iris_ParserOpKindToString(node->as.bin.op), Iris_ParserTypeToString(&rt));

      if(lt.kind == TP_PTR)
        node->as.bin.type = lt;
      else if(rt.kind == TP_PTR)
        node->as.bin.type = rt;
      else
        node->as.bin.type = lt;
    }
  }
}

void_t Iris_SemaAnalyse(Iris* iris)
{
  for(size_t i = 0; i < iris->modules.len; i++)
    Iris_SemaAnalyseNode(&iris->modules.buff[i].parser, iris->modules.buff[i].parser.root);
}

Iris_Type Iris_SemaGetType(const Iris_Node* node)
{
  if(node->kind == NODE_VAR)
    return node->as.var.type;
  if(node->kind == NODE_RET)
  {
    if(!node->as.ret) 
      return (Iris_Type){ .kind = TP_VOID, .size = 0 };
    return Iris_SemaGetType(node->as.ret);
  }
  if(node->kind == NODE_FN_CALL)
    return Iris_As(Iris_Node*, node->as.fn_call.def)->as.fn_def.ret_type;
  if(node->kind == NODE_MEMBER_ACCESS)
    return node->as.member_access.member.type;
  if(node->kind == NODE_MEMBER_CALL)
    return Iris_As(Iris_FnDefStmt*, node->as.member_access.member.type.data)->ret_type;
  if(node->kind == NODE_IDENT)
    return Iris_As(Iris_Node*, node->as.ident)->as.var.type;
  if(node->kind == NODE_LIT || node->kind == NODE_LIT_STR || node->kind == NODE_LIT_ARR || node->kind == NODE_LIT_STRCT)
    return node->as.lit.type;
  if(node->kind == NODE_BIN)
    return node->as.bin.type;
  if(node->kind == NODE_UNARY) 
    return node->as.unary.type;
  return (Iris_Type){ .kind = TP_UNKNOWN };
}
