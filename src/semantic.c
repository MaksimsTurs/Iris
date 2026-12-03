#include "iris/semantic.h"

static void_t Iris_SemanticCheckNode(Iris_Parser* parser, Iris_Node* node);

static bool_t Iris_SemanticIsInteger(Iris_TypeKind kind)
{
  return(
    kind == TP_U8  || kind == TP_U16  || kind == TP_U32 || kind == TP_U64 ||
    kind == TP_I8  || kind == TP_I16  || kind == TP_I32 || kind == TP_I64 ||
    kind == TP_PTR || kind == TP_BOOL
  );
}

static bool_t Iris_SemanticIsFloat(Iris_TypeKind kind)
{
  return kind == TP_F32 || kind == TP_F64;
}

static bool_t Iris_SemanticIsCompatibleWithOp(Iris_TypeKind kind, Iris_OpKind op, bool_t is_ident)
{
  switch(op)
  {
    case OP_DEREF:
      return kind == TP_PTR;
    case OP_REF:
      return is_ident;
    case OP_BIT_AND:
    case OP_BIT_NOT:
    case OP_BIT_OR:
    case OP_BIT_XOR:
    case OP_BIT_LSHT:
    case OP_BIT_RSHT:
      return Iris_SemanticIsInteger(kind);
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
      return Iris_SemanticIsInteger(kind) || Iris_SemanticIsFloat(kind);
    case OP_UNKNOWN:
      Iris_Panic("can not check type compatability for op \"%s\"", Iris_ParserOpKindToString(OP_UNKNOWN));
      break;
    default:
      return false;
  }
}

static Iris_Type Iris_SemanticGetType(const Iris_Node* node)
{
  if(node->kind == NODE_VAR)
    return node->as.var.type;
  if(node->kind == NODE_BIN)
    return node->as.bin.type;
  if(node->kind == NODE_UNARY) 
    return node->as.unary.type;
  if(node->kind == NODE_IDENT) 
    return node->as.var.type;
  if(node->kind == NODE_LIT || node->kind == NODE_LIT_ARR)
    return node->as.lit.type;
  if(node->kind == NODE_RET)
  {
    if(!node->as.ret) return (Iris_Type){ .kind = TP_VOID };
    return Iris_SemanticGetType(node->as.ret);
  }
  return (Iris_Type){ .kind = TP_UNKNOWN };
}

static Iris_Type Iris_SemanticTryGetType(Iris_Parser* parser, Iris_Node* node)
{
  Iris_Type type = Iris_SemanticGetType(node);
  if(type.kind == TP_UNKNOWN) Iris_SemanticCheckNode(parser, node);
  type = Iris_SemanticGetType(node);
  if(type.kind == TP_UNKNOWN)
    Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "can not get type");
  return type;
}

static void_t Iris_SemanticCheckNode(Iris_Parser* parser, Iris_Node* node)
{
  if(node->kind == NODE_BODY)
  {
    for(size_t i = 0; i < node->as.body.nodes.len; i++) Iris_SemanticCheckNode(parser, node->as.body.nodes.buff[i]);
  }
  else if(node->kind == NODE_DEF_FN)
  {
    Iris_Node* maybe_ret = null;
    Iris_Type type = {0};
    for(size_t i = 0; i < node->as.fn_def.body.nodes.len; i++) Iris_SemanticCheckNode(parser, node->as.fn_def.body.nodes.buff[i]);
    if(Iris_ArrayAtBack(node->as.fn_def.body.nodes))
    {
      maybe_ret = *Iris_ArrayAtBack(node->as.fn_def.body.nodes);
      if(maybe_ret->kind != NODE_RET) maybe_ret = null;
    }

    if((!maybe_ret || (maybe_ret && !maybe_ret->as.ret)) && node->as.fn_def.ret_type.kind != TP_VOID)
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "return value with type \"%s\" does not match return type \"%s\" of a function \"%.*s\"",
        Iris_ParserTypeKindToString(TP_VOID), Iris_ParserTypeKindToString(node->as.fn_def.ret_type.kind),
        Iris_As(i32_t, node->as.fn_def.symbol.len), node->as.fn_def.symbol.buff);

    if(maybe_ret)
    {
      type = Iris_SemanticTryGetType(parser, maybe_ret);
      if(type.kind != node->as.fn_def.ret_type.kind)
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "return value with type \"%s\" does not match return type \"%s\" of a function \"%.*s\"",
          Iris_ParserTypeKindToString(type.kind), Iris_ParserTypeKindToString(node->as.fn_def.ret_type.kind),
          Iris_As(i32_t, node->as.fn_def.symbol.len), node->as.fn_def.symbol.buff);
    }
  } 
  else if(node->kind == NODE_VAR)
  {
    Iris_Type type = {0};
    if(node->as.var.val)
    {
      type = Iris_SemanticTryGetType(parser, node->as.var.val);
      if(node->as.var.type.kind != type.kind)
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "can not store value of type \"%s\" into variable with type \"%s\", use \"as\" to convert the value",
          Iris_ParserTypeKindToString(node->as.var.type.kind), Iris_ParserTypeKindToString(type.kind));
    }
  }
  else if(node->kind == NODE_UNARY)
  {
    Iris_Type type = Iris_SemanticTryGetType(parser, node->as.unary.operand);
    if(!Iris_SemanticIsCompatibleWithOp(type.kind, node->as.unary.op, Iris_As(Iris_Node*, node->as.unary.operand)->kind == NODE_IDENT))
      Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "can not use operator \"%s\" with type \"%s\"",
        Iris_ParserOpKindToString(node->as.bin.op), Iris_ParserTypeKindToString(type.kind));
    node->as.unary.type = type;
  }
  else if(node->kind == NODE_BIN)
  {
    Iris_VarStmt var = {0};
    Iris_Type lt = Iris_SemanticTryGetType(parser, node->as.bin.ls);
    Iris_Type rt = Iris_SemanticTryGetType(parser, node->as.bin.rs);
    if(node->as.bin.op == OP_ASSIGN)
    {
      var = Iris_As(Iris_Node*, node->as.bin.ls)->as.var;
      if(var.type.kind != rt.kind)
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "can not store value of type \"%s\" into variable with type \"%s\", use \"as\" to convert the value",
          Iris_ParserTypeKindToString(rt.kind), Iris_ParserTypeKindToString(lt.kind));
    }
    else
    {
      if(lt.kind != rt.kind)
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "incompatible types \"%s\" and \"%s\", use \"as\" to convert one of them",
          Iris_ParserTypeKindToString(lt.kind), Iris_ParserTypeKindToString(rt.kind));
      if(!Iris_SemanticIsCompatibleWithOp(lt.kind, node->as.bin.op, Iris_As(Iris_Node*, node->as.bin.ls)->kind == NODE_IDENT))
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "can not use operator \"%s\" with type \"%s\"",
          Iris_ParserOpKindToString(node->as.bin.op), Iris_ParserTypeKindToString(lt.kind));
      if(!Iris_SemanticIsCompatibleWithOp(rt.kind, node->as.bin.op, Iris_As(Iris_Node*, node->as.bin.rs)->kind == NODE_IDENT))
        Iris_Diagnostic(IRIS_ERR, IRIS_ERR_TYPE, &node->loc, "can not use operator \"%s\" with type \"%s\"",
          Iris_ParserOpKindToString(node->as.bin.op), Iris_ParserTypeKindToString(rt.kind));
      if(lt.kind == TP_PTR)      node->as.bin.type = lt;
      else if(rt.kind == TP_PTR) node->as.bin.type = rt;
      else                       node->as.bin.type = lt;
    }
  }
}

void_t Iris_SemanticCheck(Iris_Parser *parser)
{
  Iris_SemanticCheckNode(parser, parser->root);
}
