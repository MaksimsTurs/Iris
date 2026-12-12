#include "iris/sema.h"
#include "iris/iris.h"

static void_t Iris_SemaAnalyseNode(Iris_Parser* parser, Iris_Node* node);

static Iris_Type Iris_SemaTryGetType(Iris_Parser* parser, Iris_Node* node)
{
  Iris_Type type = Iris_SemaGetType(node);
  if(type.kind == TP_UNKNOWN) Iris_SemaAnalyseNode(parser, node);
  type = Iris_SemaGetType(node);
  if(type.kind == TP_UNKNOWN)
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "can not get type");
  return type;
}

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
      Iris_Panic("can not check type compatability for op \"%s\"", Iris_ParserOpKindToString(OP_UNKNOWN));
      break;
    default:
      return false;
  }
}

static bool_t Iris_SemaIsPrimitiveMatch(const Iris_Type* lt, const Iris_Type* rt)
{
  switch(rt->kind)
  {
    case TP_I8:
    case TP_BOOL:
      return lt->kind == TP_I8 || lt->kind == TP_BOOL;
    case TP_I16:
      return lt->kind == TP_I8 || lt->kind == TP_BOOL || lt->kind == TP_I16;
    case TP_I32:
      return lt->kind == TP_I8 || lt->kind == TP_BOOL || lt->kind == TP_I16 || lt->kind == TP_I32;
    case TP_I64:
    case TP_PTR:
    case TP_FN_PTR:
      return lt->kind == TP_I8 || lt->kind == TP_BOOL || lt->kind == TP_I16 || lt->kind == TP_I32 || lt->kind == TP_I64 || lt->kind == TP_PTR || lt->kind == TP_FN_PTR;
    case TP_F32:
      return lt->kind == TP_F32;
    case TP_F64:
      return lt->kind == TP_F32 || lt->kind == TP_F64;
    case TP_STRCT:
    case TP_VOID:
    case TP_UNKNOWN:
    default:
      return false;
  }
}

static bool_t Iris_SemaTypeMatch(const Iris_Type* lt, const Iris_Type* rt)
{
  return Iris_SemaIsPrimitiveMatch(lt, rt);
}

static void_t Iris_SemaAnalyseNode(Iris_Parser* parser, Iris_Node* node)
{
  Iris_Node* tmp = null;
  Iris_Type lt = {0};
  Iris_Type rt = {0};
  
  if(node->kind == NODE_BODY)
  {
    for(size_t i = 0; i < node->as.body.nodes.len; i++) Iris_SemaAnalyseNode(parser, node->as.body.nodes.buff[i]);
  }
  else if(node->kind == NODE_DEF_FN && !node->as.fn_def.is_type)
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
  else if(node->kind == NODE_VAR)
  {
    if(node->as.var.val)
    {
      lt = Iris_SemaTryGetType(parser, node->as.var.val);
      
      if(!Iris_SemaTypeMatch(&lt, &node->as.var.type))
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "can not store value of type \"%s\" into variable with type \"%s\"",
          Iris_ParserTypeToString(&lt), Iris_ParserTypeToString(&node->as.var.type));
    }
  }
  else if(node->kind == NODE_RET)
  {
    if(node->as.ret) Iris_SemaAnalyseNode(parser, node->as.ret);
  }
  else if(node->kind == NODE_FN_CALL)
  {}
  else if(node->kind == NODE_UNARY)
  {
    tmp = node->as.unary.operand;
    lt = Iris_SemaTryGetType(parser, tmp);

    if(!Iris_SemaIsCompatibleWithOp(lt.kind, node->as.unary.op, tmp->kind == NODE_IDENT))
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
    lt = Iris_SemaTryGetType(parser, node->as.bin.ls);
    rt = Iris_SemaTryGetType(parser, node->as.bin.rs);
    
    if(node->as.bin.op == OP_ASSIGN)
    {
      tmp = node->as.bin.ls;

      if(!Iris_SemaTypeMatch(&rt, &tmp->as.var.type))
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &tmp->loc, "can not store value of type \"%s\" into variable with type \"%s\"",
          Iris_ParserTypeToString(&rt), Iris_ParserTypeToString(&tmp->as.var.type));
    }
    else
    {
      if(!Iris_SemaTypeMatch(&lt, &rt))
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "incompatible types \"%s\" and \"%s\"",
          Iris_ParserTypeToString(&lt), Iris_ParserTypeToString(&rt));
      if(!Iris_SemaIsCompatibleWithOp(lt.kind, node->as.bin.op, Iris_As(Iris_Node*, node->as.bin.ls)->kind == NODE_IDENT))
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "can not use operator \"%s\" with type \"%s\"",
          Iris_ParserOpKindToString(node->as.bin.op), Iris_ParserTypeToString(&lt));
      if(!Iris_SemaIsCompatibleWithOp(rt.kind, node->as.bin.op, Iris_As(Iris_Node*, node->as.bin.rs)->kind == NODE_IDENT))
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
  for(size_t i = 0; i < iris->modules.len; i++) Iris_SemaAnalyseNode(&iris->modules.buff[i].parser, iris->modules.buff[i].parser.root);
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
  if(node->kind == NODE_IDENT)
    return node->as.var.type;
  if(node->kind == NODE_LIT || node->kind == NODE_LIT_ARR || node->kind == NODE_LIT_STRCT)
    return node->as.lit.type;
  if(node->kind == NODE_BIN)
    return node->as.bin.type;
  if(node->kind == NODE_UNARY) 
    return node->as.unary.type;
  return (Iris_Type){ .kind = TP_UNKNOWN };
}
