#include "iris/codegen.h"
#include "iris/utils.h"

#define Iris_Write($codegen, ...)                 do { fprintf(($codegen)->out, __VA_ARGS__); } while(false)
#define Iris_WriteLn($codegen, ...)               do { fprintf(($codegen)->out, __VA_ARGS__); fprintf(($codegen)->out, "\n"); } while(false)
#define Iris_WriteLabel($codegen, $is_local, $id) Iris_Write($codegen, $is_local ? "%%.%lli ": "$.%lli ", $id);

const char_t* Iris_CodegenGetStoreInstrFromType(const Iris_Type* type)
{
  switch(type->kind)
  {
    case TP_I8:
    case TP_BOOL:
      return "storeb";
    case TP_I16:
      return "storeh";
    case TP_I32:
      return "storew";
    case TP_I64:
    case TP_PTR:
    case TP_FN_PTR:
      return "storel";
    case TP_F32:
      return "stores";
    case TP_F64:
      return "stored";
    case TP_VOID:
    case TP_UNKNOWN:
    case TP_STRCT:
    default:
      Iris_Panic("TODO");
  }
}

const char_t* Iris_CodegenGetAlignmentFromType(const Iris_Type* type)
{
  switch(type->kind)
  {
    case TP_BOOL:
    case TP_I8:
    case TP_I16:
    case TP_I32:
    case TP_F32:
      return "alloc4";
    case TP_I64:
    case TP_PTR:
    case TP_FN_PTR:
    case TP_F64:
      return "alloc8";
    case TP_VOID:
    case TP_UNKNOWN:
    case TP_STRCT:
    default:
      Iris_Panic("TODO");
  }
}

const char_t* Iris_CodegenGetSizeOpFromType(const Iris_Type* type)
{
  switch(type->kind)
  {
    case TP_I8:
    case TP_BOOL:
      return "b";
    case TP_I16:
      return "h";
    case TP_I32:
      return "w";
    case TP_I64:
    case TP_PTR:
    case TP_FN_PTR:
      return "l";
    case TP_F32:
      return "s";
    case TP_F64:
      return "d";
    case TP_VOID:
      return "";
    case TP_UNKNOWN:
    case TP_STRCT:
    default:
      Iris_Panic("TODO");
  }
}

const char_t* Iris_CodegenBinOpToQBEOp(Iris_OpKind kind)
{
  if(kind == OP_PLUS)     return "add";
  if(kind == OP_MINUS)    return "sub";
  if(kind == OP_MUL)      return "mul";
  if(kind == OP_DIV)      return "div";
  if(kind == OP_MOD)      return "rem";
  if(kind == OP_BIT_AND)  return "and";
  if(kind == OP_BIT_OR)   return "or";
  if(kind == OP_BIT_RSHT) return "shr";
  if(kind == OP_BIT_LSHT) return "shl";
  Iris_Panic("unknown operator \"%i\"", kind);
}

static size_t count = 0;

size_t Iris_CodegenGenerateExpr(Iris_Codegen* codegen, Iris_Node* node, bool_t is_local)
{
  size_t labels[256] = {0};
  size_t ls = 0;
  size_t rs = 0;
  size_t len = 0;

  if(node->kind == NODE_BIN)
  {
    ls = Iris_CodegenGenerateExpr(codegen, node->as.bin.ls, is_local);
    rs = Iris_CodegenGenerateExpr(codegen, node->as.bin.rs, is_local);
    Iris_WriteLabel(codegen, is_local, count);
    Iris_WriteLn(codegen, "=%s %s %%.%lli, %%.%lli", "l", Iris_CodegenBinOpToQBEOp(node->as.bin.op), ls, rs);
  }
  else if(node->kind == NODE_MEMBER_ACCESS)
  {
    if(node->as.member_access.member.type.kind == TP_FN_PTR)
    {
      return Iris_CodegenGenerateExpr(codegen, node->as.member_access.member.val, is_local);
    }
  }
  else if(node->kind == NODE_LIT)
  {
    Iris_WriteLabel(codegen, is_local, count);
    Iris_Write(codegen, "=%s ", Iris_CodegenGetSizeOpFromType(&node->as.lit.type));
    if(is_local)
    {
      if(Iris_SemanticIsFloat(node->as.lit.type.kind)) Iris_WriteLn(codegen, "copy d_%.*s", node->as.lit.as.num.len, node->as.lit.as.num.ptr);
      else Iris_WriteLn(codegen, "copy %.*s", node->as.lit.as.num.len, node->as.lit.as.num.ptr);
    }
  }
  else if(node->kind == NODE_IDENT)
  {
    Iris_WriteLabel(codegen, is_local, count);
    Iris_Write(codegen, "=%s ", Iris_CodegenGetSizeOpFromType(&node->as.var.type));

    if(is_local)
      Iris_WriteLn(codegen, "copy %%%.*s", node->as.var.symbol.len, node->as.var.symbol.buff);
    else
      Iris_WriteLn(codegen, "loadw $%.*s", node->as.var.symbol.len, node->as.var.symbol.buff);
  }
  else if(node->kind == NODE_FN_CALL)
  {
    for(size_t i = 0; i < node->as.fn_call.nodes.len; i++)
    {
      ls = Iris_CodegenGenerateExpr(codegen, node->as.fn_call.nodes.buff[i], is_local);
      labels[len++] = ls; 
    }

    Iris_Write(codegen, " %%.%lli =%s call $%.*s", count, "l", node->as.fn_call.symbol.len, node->as.fn_call.symbol.buff);
    Iris_Write(codegen, "(");
    for(size_t i = 0; i < len; i++)
    {
      Iris_Write(codegen, "%s %%.%lli", "w", labels[i]);
      if(i + 1 < len) Iris_Write(codegen, ", ");
    }
    Iris_WriteLn(codegen, ")");
  }
  
  return count++;
}

void_t Iris_CodegenGenerateStmt(Iris_Codegen* codegen, Iris_Node* node)
{
  Iris_Node* tmp = null;
  size_t label = 0;

  if(node->kind == NODE_DEF_STRCT) return;
  else if(node->kind == NODE_BODY)
  {
    for(size_t i = 0; i < node->as.body.nodes.len; i++)
    {
      Iris_CodegenGenerateStmt(codegen, node->as.body.nodes.buff[i]);
      Iris_CodegenGenerateExpr(codegen, node->as.body.nodes.buff[i], !!node->as.body.parent);
    }
  }
  else if(node->kind == NODE_DEF_FN)
  {
    Iris_Write(codegen, "function %s $%.*s", Iris_CodegenGetSizeOpFromType(&node->as.fn_def.ret_type), node->as.fn_def.symbol.len, node->as.fn_def.symbol.buff);
    Iris_Write(codegen, "(");
  
    for(size_t i = 0; i < node->as.fn_def.args_count; i++)
    {
      tmp = node->as.fn_def.body.nodes.buff[i];
      Iris_Write(codegen, "%s %%%.*s", Iris_CodegenGetSizeOpFromType(&tmp->as.var.type), tmp->as.var.symbol.len, tmp->as.var.symbol.buff);
      if(i + 1 < node->as.fn_def.args_count) Iris_Write(codegen, ", ");
    }

    Iris_WriteLn(codegen, ")");
    Iris_WriteLn(codegen, "{");
    Iris_WriteLn(codegen, " @start");

    for(size_t i = 0; i < node->as.fn_def.body.nodes.len; i++)
    {
      Iris_CodegenGenerateStmt(codegen, node->as.fn_def.body.nodes.buff[i]);
      Iris_CodegenGenerateExpr(codegen, node->as.fn_def.body.nodes.buff[i], false);
    }

    if(node->as.fn_def.ret_type.kind == TP_VOID) Iris_WriteLn(codegen, " ret");

    Iris_WriteLn(codegen, "}");
  }
  else if(node->kind == NODE_VAR)
  {
    if(node->as.var.val)
    {
      if(node->as.var.is_namespace)
        return;
      else if(node->as.var.is_local)
      {
        Iris_WriteLn(codegen, " %%%.*s =l %s 1", node->as.var.symbol.len, node->as.var.symbol.buff, Iris_CodegenGetAlignmentFromType(&node->as.var.type));
        label = Iris_CodegenGenerateExpr(codegen, node->as.var.val, true);
        Iris_WriteLn(codegen, " %s %%.%lli, %%%.*s", Iris_CodegenGetStoreInstrFromType(&node->as.var.type), label, node->as.var.symbol.len, node->as.var.symbol.buff);
      }
      else
      {
        Iris_WriteLn(codegen, "data $%.*s = { %s 0 }", 
          node->as.var.symbol.len, node->as.var.symbol.buff,
          Iris_CodegenGetSizeOpFromType(&node->as.var.type));
        label = Iris_CodegenGenerateExpr(codegen, node->as.var.val, false);
        Iris_WriteLn(codegen, "%s %%.%lli, %%%.*s", Iris_CodegenGetStoreInstrFromType(&node->as.var.type), label, node->as.var.symbol.len, node->as.var.symbol.buff);
      }
    }
  }
  else if(node->kind == NODE_RET)
  {
    label = Iris_CodegenGenerateExpr(codegen, node->as.ret, true);
    Iris_WriteLn(codegen, " ret %%.%lli", label);
  }
}

void_t Iris_CodegenNew(Iris_Codegen* codegen)
{
  codegen->out = fopen("out.ssa", "w");
}

void_t Iris_CodegenGenerate(Iris* iris, Iris_Codegen* codegen)
{
  for(size_t i = 0; i < iris->modules.len; i++)
    Iris_CodegenGenerateStmt(codegen, iris->modules.buff[i].parser.root);
  fclose(codegen->out);
  system(Iris_StringToCString(&iris->cmd_qbe));
}
