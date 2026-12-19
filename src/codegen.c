#include "iris/codegen.h"

#define Iris_CodegenIsComparison(kind)      (kind == OP_EQ || kind == OP_EGT || kind == OP_ELT || kind == OP_GT || kind == OP_LT)
#define Iris_NextTmpL(iris)                 ++iris->codegen.label
#define Iris_Write(iris, text)              fwrite(text, 1, sizeof(text) - 1, iris->codegen.out)
#define Iris_WriteFmt(iris, ...)            fprintf(iris->codegen.out, __VA_ARGS__)
#define Iris_WriteNL(iris, text)            do { Iris_Write(iris, text); Iris_Write(iris, "\n"); } while(false)
#define Iris_WriteFmtNL(iris, ...)          do { Iris_WriteFmt(iris, __VA_ARGS__); Iris_Write(iris, "\n"); } while(false)
#define Iris_WriteTmpL(iris, label)         Iris_WriteFmt(iris, "%%.%li", label);
#define Iris_WriteSymL(iris, sym, is_local) Iris_WriteFmt(iris, "%c%s", is_local ? '%' : '$', sym.buff)
#define Iris_WriteNumLit(iris, lit) do {                                           \
 if(Iris_SemaIsFloat(lit.type.kind))                                               \
    Iris_WriteFmt(iris, "%s%.*s",                                                  \
      lit.type.kind == TP_F32 ? "s_" : "d_",                                       \
      Iris_As(i32_t, lit.as.num.len), lit.as.num.ptr);                             \
  else                                                                             \
    if(lit.type.kind == TP_CHAR)                                                   \
      Iris_WriteFmt(iris, "%hhd", Iris_CodegenEscapeChar(lit.as.num.ptr, null));   \
    else                                                                           \
      Iris_WriteFmt(iris, "%.*s", Iris_As(i32_t, lit.as.num.len), lit.as.num.ptr); \
} while(false)

static char_t Iris_CodegenEscapeChar(char_t* str, size_t* i)
{
  if(*str == '\\')
  {
    if(i) (*i)++;
    str++;
    switch(*str)
    {
      case 'r':  return '\r';
      case 'n':  return '\n';
      case '\\': return '\\';
      case '\'': return '\'';
      case '"':  return '\"';
      default:   Iris_Panic("unknown escape sequence (%hdd)", *str);
    }
  }

  return *str;
}

static const char_t* Iris_CodegenTypeToQbeLoad(const Iris_Type* type)
{
  if(type->kind == TP_I8 && type->is_signed)
    return "loadsb";
  if(type->kind == TP_I8)
    return "loadub";
  if(type->kind == TP_I16 && type->is_signed) 
    return "loadsh";
  if(type->kind == TP_I16)
    return "loaduh";
  if(type->kind == TP_I32 && type->is_signed) 
    return "loadsw";
  if(type->kind == TP_I32)
    return "loaduw";
  if(type->kind == TP_F32)
    return "loads";
  if(type->kind == TP_F64)
    return "loadd";
  if(type->kind == TP_I64 || type->kind == TP_PTR || type->kind == TP_FN_PTR)
    return "loadl";

  Iris_Panic("failed to convert iris type \"%i\" to qbe load instruction", type->kind);
}

static const char_t* Iris_CodegenBinOpToQbeOp(const Iris_Type* type, Iris_OpKind kind)
{
  if(kind == OP_ELT)
  {
    if(Iris_SemaIsInt(type->kind))
    {
      if(type->is_signed)
        return "csle";
      return "cule";
    }
    
    return "cle";
  }
  if(kind == OP_EGT)
  {
    if(Iris_SemaIsInt(type->kind))
    {
      if(type->is_signed)
        return "csge";
      return "cuge";
    }
    
    return "cge";
  }
  if(kind == OP_LT)
  {
    if(Iris_SemaIsInt(type->kind))
    {
      if(type->is_signed)
        return "cslt";
      return "cult";
    }
    
    return "clt";
  }
  if(kind == OP_GT)
  {
    if(Iris_SemaIsInt(type->kind))
    {
      if(type->is_signed)
        return "csgt";
      return "cugt";
    }
    
    return "cgt";
  }
  if(kind == OP_NEQ)
    return "cneq";
  if(kind == OP_EQ)
    return "ceq";
  if(kind == OP_PLUS)
    return "add";
  if(kind == OP_MINUS)
    return "sub";
  if(kind == OP_MUL)
    return "mul";
  if(!type->is_signed && kind == OP_DIV)
    return "udiv";
  if(kind == OP_DIV)
    return "div";
  if(!type->is_signed && kind == OP_MOD)
    return "urem";
  if(kind == OP_MOD)
    return "rem";
  if(kind == OP_BIT_OR)
    return "or";
  if(kind == OP_BIT_XOR)
    return "xor";
  if(kind == OP_BIT_AND)
    return "and";
  if(kind == OP_BIT_RSHT)
    return "shr";
  if(kind == OP_BIT_LSHT)
    return "shl";

  Iris_Panic("failed to convert iris operator \"%i\" for type \"%i\" to qbe operator", kind, type->kind);
}

static const char_t* Iris_CodegenTypeToQbeType(const Iris_Type* type)
{
  switch(type->kind)
  {
    case TP_I8:
    case TP_BOOL:
    case TP_CHAR:   return "b";
    case TP_I16:    return "h";
    case TP_I32:    return "w";
    case TP_I64:
    case TP_PTR:
    case TP_FN_PTR: return "l";
    case TP_F32:    return "s";
    case TP_F64:    return "d";
    case TP_VOID:   return "";
    case TP_STRCT:
    case TP_UNKNOWN:
    default:
      Iris_Panic("failed to convert iris type \"%i\" to qbe type", type->kind);
  }
}

static const char_t* Iris_CodegenTypeToQbeWideType(const Iris_Type* type)
{
  switch(type->kind)
  {
    case TP_I8:
    case TP_BOOL:
    case TP_CHAR:
    case TP_I16:
    case TP_I32:    return "w";
    case TP_I64:
    case TP_PTR:
    case TP_FN_PTR: return "l";
    case TP_F32:    return "s";
    case TP_F64:    return "d";
    case TP_VOID:   return "";
    case TP_STRCT:
    case TP_UNKNOWN:
    default:
      Iris_Panic("failed to convert iris type \"%i\" to qbe type", type->kind);
  }
}

static const char_t* Iris_CodegenTypeToQbeAlloc(const Iris_Type* type)
{
  if(type->size < 8)
    return "alloc8";
  if(type->size < 4)
    return "alloc4";
  return "alloc16";
}

static const char_t* Iris_CodegenTypeToQbeStore(const Iris_Type* type)
{
  switch(type->kind)
  {
    case TP_I8:
    case TP_BOOL:
    case TP_CHAR:   return "storeb";
    case TP_I16:    return "storeh";
    case TP_I32:    return "storew";
    case TP_I64:
    case TP_PTR:
    case TP_FN_PTR: return "storel";
    case TP_F32:    return "stores";
    case TP_F64:    return "stored";
    case TP_VOID:
    case TP_UNKNOWN:
    case TP_STRCT:
    default:
      Iris_Panic("failed to convert iris type \"%i\" to qbe store instruction", type->kind);
  }
}

static size_t Iris_CodegenGenerateExpr(Iris* iris, Iris_Node* node)
{
  Iris_Node* tmp = null;
  Iris_Type ty = {0};
  size_t labels[IRIS_MAX_FN_ARGS] = {0};
  size_t label = 0;
  size_t l1 = 0;
  size_t l2 = 0;
  size_t l3 = 0;

  if(node->kind == NODE_BIN)
  {
    if(node->as.bin.op == OP_ASSIGN)
    {
      tmp = node->as.bin.ls;

      if(tmp->kind == NODE_UNARY && tmp->as.unary.op == OP_DEREF)
      {
        if(Iris_As(Iris_Node*, tmp->as.unary.operand)->kind == NODE_MEMBER_ACCESS)
        {
          l1 = Iris_CodegenGenerateExpr(iris, node->as.bin.rs);
          // TODO: Implement access to nested structure members.
          l2 = Iris_NextTmpL(iris);
          Iris_WriteTmpL(iris, l2);
          Iris_WriteFmt(iris, " =%s add %zu, ", Iris_CodegenTypeToQbeType(&tmp->as.member_access.member.type), tmp->as.member_access.member.offset);
          Iris_WriteSymL(iris, 
            Iris_As(Iris_VarStmt*, Iris_As(Iris_Node*, tmp->as.unary.operand)->as.member_access.var)->symbol, 
            Iris_As(Iris_VarStmt*, Iris_As(Iris_Node*, tmp->as.unary.operand)->as.member_access.var)->is_local);
          Iris_Write(iris, "\n");

          ty = Iris_As(Iris_Node*, tmp->as.unary.operand)->as.member_access.member.type;
          l3 = Iris_NextTmpL(iris);
          Iris_WriteTmpL(iris, l3);
          Iris_WriteFmt(iris, " =%s %s ", Iris_CodegenTypeToQbeType(&ty), Iris_CodegenTypeToQbeLoad(&ty));
          Iris_WriteTmpL(iris, l2);
          Iris_Write(iris, "\n");

          Iris_WriteFmt(iris, "%s ", Iris_CodegenTypeToQbeStore(&tmp->as.unary.type));
          Iris_WriteTmpL(iris, l1);
          Iris_Write(iris, ", ");
          Iris_WriteTmpL(iris, l3);
        }
        else
        {
          l1 = Iris_CodegenGenerateExpr(iris, tmp->as.unary.operand);
          l2 = Iris_CodegenGenerateExpr(iris, node->as.bin.rs);
          Iris_WriteFmt(iris, "%s ", Iris_CodegenTypeToQbeStore(&tmp->as.unary.type));
          Iris_WriteTmpL(iris, l2);
          Iris_Write(iris, ", ");
          Iris_WriteTmpL(iris, l1);
        }
      }
      else
      {
        l1 = Iris_CodegenGenerateExpr(iris, node->as.bin.rs);
       
        if(tmp->kind == NODE_MEMBER_ACCESS)
        {
          // TODO: Implement access to nested structure members.
          l2 = Iris_NextTmpL(iris);
          Iris_WriteTmpL(iris, l2);
          Iris_WriteFmt(iris, " =%s add %zu, ", Iris_CodegenTypeToQbeType(&tmp->as.member_access.member.type), tmp->as.member_access.member.offset);
          Iris_WriteSymL(iris, Iris_As(Iris_VarStmt*, tmp->as.member_access.var)->symbol, Iris_As(Iris_VarStmt*, tmp->as.member_access.var)->is_local);
          Iris_Write(iris, "\n");

          Iris_WriteFmt(iris, "%s ", Iris_CodegenTypeToQbeStore(&tmp->as.member_access.member.type));
          Iris_WriteTmpL(iris, l1);
          Iris_Write(iris, ", ");
          Iris_WriteTmpL(iris, l2);
        }
        else if(tmp->kind == NODE_IDENT)
        {
          Iris_WriteFmt(iris, "%s ", Iris_CodegenTypeToQbeStore(&ty));
          Iris_WriteTmpL(iris, l1);
          Iris_Write(iris, ", ");
          Iris_WriteSymL(iris, tmp->as.var.symbol, tmp->as.var.is_local);
        }
      }

      Iris_Write(iris, "\n");
      label = l1;
    }
    else if(node->as.bin.op == OP_AND || node->as.bin.op == OP_OR)
    {
      l1 = Iris_CodegenGenerateExpr(iris, node->as.bin.ls);
      l2 = Iris_NextTmpL(iris);

      if(node->as.bin.op == OP_OR)
      {
        Iris_WriteFmtNL(iris, "jnz %%.%li, @L%li, @L%li", l1, iris->codegen.ltruethy, l2);
        Iris_WriteFmtNL(iris, "@L%li", l2);
      }
      else
      {
        Iris_WriteFmtNL(iris, "jnz %%.%li, @L%li, @L%li", l1, l2, iris->codegen.lfalsy);
        Iris_WriteFmtNL(iris, "@L%li", l2);
      }

      label = Iris_CodegenGenerateExpr(iris, node->as.bin.rs);
    }
    else
    {
      l1 = Iris_CodegenGenerateExpr(iris, node->as.bin.ls);
      l2 = Iris_CodegenGenerateExpr(iris, node->as.bin.rs);
      l3 = Iris_NextTmpL(iris);
      Iris_WriteTmpL(iris, l3);

      if(Iris_CodegenIsComparison(node->as.bin.op))
        Iris_WriteFmt(iris, " =%s %s%s ", "l", Iris_CodegenBinOpToQbeOp(&node->as.bin.type, node->as.bin.op), Iris_CodegenTypeToQbeType(&node->as.bin.type));
      else
        Iris_WriteFmt(iris, " =%s %s ", "l", Iris_CodegenBinOpToQbeOp(&node->as.bin.type, node->as.bin.op));
      
      Iris_WriteTmpL(iris, l1);
      Iris_Write(iris, ", ");
      Iris_WriteTmpL(iris, l2);
      Iris_Write(iris, "\n");
      label = l3;
    }
  }
  else if(node->kind == NODE_UNARY)
  {
    l1 = Iris_NextTmpL(iris);
    tmp = node->as.unary.operand;

    if(node->as.unary.op == OP_NEG || node->as.unary.op == OP_NOT || node->as.unary.op == OP_DEREF)
    {
      l2 = Iris_CodegenGenerateExpr(iris, tmp);
      Iris_WriteTmpL(iris, l1);
      
      if(node->as.unary.op == OP_NEG)
        Iris_WriteFmt(iris, " =%s neg ", Iris_CodegenTypeToQbeType(&node->as.unary.type));
      else if(node->as.unary.op == OP_NOT)
        Iris_WriteFmt(iris, " =%s ceqw 0, ", Iris_CodegenTypeToQbeType(&node->as.unary.type));
      else
        Iris_WriteFmt(iris, " =%s %s ", Iris_CodegenTypeToQbeType(&node->as.unary.type), Iris_CodegenTypeToQbeLoad(&node->as.unary.type));
      
      Iris_WriteTmpL(iris, l2);
    }
    else
    {
      // TODO: Implement access to nested structure members.
      if(tmp->kind == NODE_MEMBER_ACCESS)
      {
        l1 = Iris_NextTmpL(iris);
        Iris_WriteTmpL(iris, l1);
        Iris_WriteFmt(iris, " =l add %zu, ", tmp->as.member_access.member.offset);
        Iris_WriteSymL(iris, Iris_As(Iris_VarStmt*, tmp->as.member_access.var)->symbol, Iris_As(Iris_VarStmt*, tmp->as.member_access.var)->is_local);
      }
      else
      {
        Iris_WriteTmpL(iris, l1);
        Iris_WriteFmt(iris, " =%s copy ", Iris_CodegenTypeToQbeType(&node->as.unary.type));
        Iris_WriteSymL(iris, tmp->as.var.symbol, tmp->as.var.is_local);
      }
    }

    label = l1;
    Iris_Write(iris, "\n");
  }
  else if(node->kind == NODE_MEMBER_ACCESS || node->kind == NODE_MEMBER_CALL)
  {
    // TODO: Implement access to nested structure members.
    l1 = Iris_NextTmpL(iris);
    Iris_WriteTmpL(iris, l1);
    Iris_WriteFmt(iris, " =l add %zu, ", node->as.member_access.member.offset);
    Iris_WriteSymL(iris, Iris_As(Iris_VarStmt*, node->as.member_access.var)->symbol, Iris_As(Iris_VarStmt*, node->as.member_access.var)->is_local);
    Iris_Write(iris, "\n");

    l2 = Iris_NextTmpL(iris);
    Iris_WriteTmpL(iris, l2);
    Iris_WriteFmtNL(iris, " =%s %s %%.%li", Iris_CodegenTypeToQbeType(&node->as.member_access.member.type), Iris_CodegenTypeToQbeLoad(&node->as.member_access.member.type), l1);
    label = l2;

    if(node->kind == NODE_MEMBER_CALL)
    {
      tmp = node->as.member_access.member.val;
      
      for(size_t i = 0; i < tmp->as.fn_call.args.len; i++)
        labels[i] = Iris_CodegenGenerateExpr(iris, tmp->as.fn_call.args.buff[i]);
      
      if(Iris_As(Iris_FnDefStmt*, tmp->as.fn_call.def)->ret_type.kind != TP_VOID)
      {
        l1 = Iris_NextTmpL(iris);
        Iris_WriteTmpL(iris, l1);
        Iris_WriteFmt(iris, " =%s ", Iris_CodegenTypeToQbeType(&Iris_As(Iris_FnDefStmt*, tmp->as.fn_call.def)->ret_type));
      }
      
      Iris_Write(iris, "call ");
      Iris_WriteTmpL(iris, label);
      Iris_Write(iris, "(");
      
      for(size_t i = 0; i < tmp->as.fn_call.args.len; i++)
      {
        if(i > 0) Iris_Write(iris, ", ");
        ty = Iris_SemaGetType(tmp->as.fn_call.args.buff[i]);
        Iris_WriteFmt(iris, "%s ", Iris_CodegenTypeToQbeWideType(&ty));
        Iris_WriteTmpL(iris, labels[i]);
      }

      label = l1;
      Iris_Write(iris, ")\n");
    }
  }
  else if(node->kind == NODE_FN_CALL)
  {
    for(size_t i = 0; i < node->as.fn_call.args.len; i++)
      labels[i] = Iris_CodegenGenerateExpr(iris, node->as.fn_call.args.buff[i]);

    if(Iris_As(Iris_FnDefStmt*, node->as.fn_call.def)->ret_type.kind != TP_VOID)
    {
      label = Iris_NextTmpL(iris);
      Iris_WriteTmpL(iris, l1);
      Iris_WriteFmt(iris, " =%s ", Iris_CodegenTypeToQbeType(&Iris_As(Iris_FnDefStmt*, node->as.fn_call.def)->ret_type));
    }

    Iris_Write(iris, "call ");
    Iris_WriteSymL(iris, Iris_As(Iris_FnDefStmt*, node->as.fn_call.def)->symbol, false);
    Iris_Write(iris, "(");
    
    for(size_t i = 0; i < node->as.fn_call.args.len; i++)
    {
      if(i > 0) Iris_Write(iris, ", ");
      tmp = node->as.fn_call.args.buff[i];
      ty = Iris_SemaGetType(tmp);
      Iris_WriteFmt(iris, "%s ", Iris_CodegenTypeToQbeWideType(&ty));
      Iris_WriteTmpL(iris, labels[i]);
    }
    
    Iris_WriteNL(iris, ")");
  }
  else if(node->kind == NODE_IDENT)
  {
    tmp = node->as.ident;
    label = Iris_NextTmpL(iris);
    Iris_WriteTmpL(iris, label);
    
    if(tmp->as.var.is_arg)
      Iris_WriteFmt(iris, " =%s copy ", Iris_CodegenTypeToQbeType(&tmp->as.var.type));
    else
      Iris_WriteFmt(iris, " =%s %s ", Iris_CodegenTypeToQbeType(&tmp->as.var.type), Iris_CodegenTypeToQbeLoad(&tmp->as.var.type));
    
    Iris_WriteSymL(iris, tmp->as.var.symbol, tmp->as.var.is_local);
    Iris_Write(iris, "\n");
  }
  else if(node->kind == NODE_LIT_STR)
  {
    label = Iris_NextTmpL(iris);
    Iris_WriteTmpL(iris, label);
    Iris_WriteFmtNL(iris, " =l copy $.%zu", node->as.lit.label);
  }
  else if(node->kind == NODE_LIT)
  {
    label = Iris_NextTmpL(iris);
    Iris_WriteTmpL(iris, label);
    Iris_WriteFmt(iris, " =%s copy ", Iris_CodegenTypeToQbeWideType(&node->as.lit.type));
    Iris_WriteNumLit(iris, node->as.lit);
    Iris_Write(iris, "\n");
  }
  
  return label;
}

static void_t Iris_CodegenGenerateStmt(Iris* iris, Iris_Node* node)
{
  Iris_Node* tmp = null;
  size_t l1 = 0;
  size_t l2 = 0;
  size_t l3 = 0;
  size_t l4 = 0;
  
  if(node->kind == NODE_BODY)
  {
    for(size_t i = 0; i < node->as.body.nodes.len; i++)
    {
      Iris_CodegenGenerateStmt(iris, node->as.body.nodes.buff[i]);
      Iris_CodegenGenerateExpr(iris, node->as.body.nodes.buff[i]);
    }
  }
  else if(node->kind == NODE_DEF_FN && !node->as.fn_def.is_decl)
  {
    Iris_WriteFmt(iris, "export function %s ", Iris_CodegenTypeToQbeType(&node->as.fn_def.ret_type));
    Iris_WriteSymL(iris, node->as.fn_def.symbol, false);
    Iris_Write(iris, "(");
  
    for(size_t i = 0; i < node->as.fn_def.args_count; i++)
    {
      if(i > 0) Iris_Write(iris, ", ");
      tmp = node->as.fn_def.body.nodes.buff[i];
      Iris_WriteFmt(iris ,"%s ", Iris_CodegenTypeToQbeType(&tmp->as.var.type));
      Iris_WriteSymL(iris, tmp->as.var.symbol, true);
    }

    Iris_WriteNL(iris, ") {");
    Iris_WriteNL(iris, "@start");

    for(size_t i = 0; i < node->as.fn_def.body.nodes.len; i++)
    {
      Iris_CodegenGenerateStmt(iris, node->as.fn_def.body.nodes.buff[i]);
      Iris_CodegenGenerateExpr(iris, node->as.fn_def.body.nodes.buff[i]);
    }

    if(node->as.fn_def.ret_type.kind == TP_VOID) Iris_WriteNL(iris, "ret");
    Iris_WriteNL(iris, "}");
  }
  else if(node->kind == NODE_FOR)
  {
    if(node->as.loop.init) Iris_CodegenGenerateStmt(iris, node->as.loop.init);
    l1 = Iris_NextTmpL(iris); // Condition start label.
    l2 = Iris_NextTmpL(iris); // Loop body label.
    l3 = Iris_NextTmpL(iris); // Loop end label.
    iris->codegen.ltruethy = l2;
    iris->codegen.lfalsy = l3;
    Iris_WriteFmtNL(iris, "@L%li", l1);
    
    if(node->as.loop.cond)
    {
      l4 = Iris_CodegenGenerateExpr(iris, node->as.loop.cond);
      Iris_WriteFmtNL(iris, "jnz %%.%li, @L%li, @L%li", l4, l2, l3);
    }
    
    Iris_WriteFmtNL(iris, "@L%li", l2);
    
    if(node->as.loop.body.nodes.len)
    {
      for(size_t i = 1; i < node->as.loop.body.nodes.len; i++)
      {
        Iris_CodegenGenerateStmt(iris, node->as.loop.body.nodes.buff[i]);
        Iris_CodegenGenerateExpr(iris, node->as.loop.body.nodes.buff[i]);
      }
    }

    if(node->as.loop.inc) Iris_CodegenGenerateExpr(iris, node->as.loop.inc);
    Iris_WriteFmtNL(iris, "jmp @L%li", l1);
    Iris_WriteFmtNL(iris, "@L%li", l3);
  }
  else if(node->kind == NODE_IF)
  {
    l1 = Iris_NextTmpL(iris); // Branch true label.
    l2 = Iris_NextTmpL(iris); // Branch false label.
    iris->codegen.ltruethy = l1;
    iris->codegen.lfalsy = l2;
    l3 = Iris_CodegenGenerateExpr(iris, node->as.branch.cond);
    Iris_WriteFmtNL(iris, "jnz %%.%li, @L%li, @L%li", l3, l1, l2);
    Iris_WriteFmtNL(iris, "@L%li", l1);

    for(size_t i = 0; i < node->as.branch.body.nodes.len; i++)
    {
      Iris_CodegenGenerateStmt(iris, node->as.branch.body.nodes.buff[i]);
      Iris_CodegenGenerateExpr(iris, node->as.branch.body.nodes.buff[i]);
    }

    if(node->as.branch.next_conds.len)
    {
      l4 = Iris_NextTmpL(iris);
      Iris_WriteFmtNL(iris, "jmp @L%li", l4);
      Iris_WriteFmtNL(iris, "@L%li", l2);

      for(size_t i = 0; i < node->as.branch.next_conds.len; i++)
      {
        tmp = node->as.branch.next_conds.buff[i];

        if(tmp->as.branch.cond)
        {
          l1 = Iris_NextTmpL(iris); // Next branch true label.
          l2 = Iris_NextTmpL(iris); // Next branch false label.
          iris->codegen.ltruethy = l1;
          iris->codegen.lfalsy = l2;
          l3 = Iris_CodegenGenerateExpr(iris, node->as.branch.cond);
          Iris_WriteFmtNL(iris, "jnz %%.%li, @L%li, @L%li", l3, l1, l2);
          Iris_WriteFmtNL(iris, "@L%li", l1);

          for(size_t j = 0; j < tmp->as.branch.body.nodes.len; j++)
          {
            Iris_CodegenGenerateStmt(iris, tmp->as.branch.body.nodes.buff[j]);
            Iris_CodegenGenerateExpr(iris, tmp->as.branch.body.nodes.buff[j]);
          }

          Iris_WriteFmtNL(iris, "jmp @L%li", l4);
          Iris_WriteFmtNL(iris, "@L%li", l2);
        }
        else
        {
          for(size_t j = 0; j < tmp->as.branch.body.nodes.len; j++)
          {
            Iris_CodegenGenerateStmt(iris, tmp->as.branch.body.nodes.buff[j]);
            Iris_CodegenGenerateExpr(iris, tmp->as.branch.body.nodes.buff[j]);
          }
        }
      }

      Iris_WriteFmtNL(iris, "@L%li", l4);
    }
    else
    {      
      Iris_WriteFmtNL(iris, "@L%li", l2);
    }
  }
  else if(node->kind == NODE_VAR && !node->as.var.is_arg)
  {
    tmp = node->as.var.val;
    Iris_WriteSymL(iris, node->as.var.symbol, node->as.var.is_local);
    Iris_Write(iris, " =l ");
    
    if(node->as.var.type.kind == TP_STRCT)
    {
      Iris_WriteFmtNL(iris, "%s %li", "alloc8", tmp->as.lit.type.size);
      
      for(size_t i = 0; i < tmp->as.lit.as.strct.len; i++)
      {
        l1 = Iris_CodegenGenerateExpr(iris, tmp->as.lit.as.strct.buff[i].val);
        l2 = Iris_NextTmpL(iris);
        Iris_WriteTmpL(iris, l2);
        Iris_WriteFmt(iris, " =%s add ", Iris_CodegenTypeToQbeType(&tmp->as.lit.as.strct.buff[i].type));
        Iris_WriteSymL(iris, node->as.var.symbol, node->as.var.is_local);
        Iris_WriteFmtNL(iris, ", %zu", tmp->as.lit.as.strct.buff[i].offset);
        Iris_WriteFmt(iris, "%s ", Iris_CodegenTypeToQbeStore(&tmp->as.lit.as.strct.buff[i].type));
        Iris_WriteTmpL(iris, l1);
        Iris_Write(iris, ", ");
        Iris_WriteTmpL(iris, l2);
        if(i + 1 < tmp->as.lit.as.strct.len) Iris_Write(iris, "\n");
      }
    }
    else if(tmp->kind == NODE_LIT_STR)
    {
      Iris_WriteFmtNL(iris, "%s 1", "alloc8");
      
      Iris_WriteFmt(iris, "storel .%zu, ", tmp->as.lit.label);
      Iris_WriteSymL(iris, node->as.var.symbol, node->as.var.is_local);
    }
    else if(tmp->kind == NODE_LIT_ARR)
    {
      Iris_WriteFmtNL(iris, "%s %li", Iris_CodegenTypeToQbeAlloc(&node->as.var.type), tmp->as.lit.as.arr.len);

      for(size_t i = 0; i < tmp->as.lit.as.arr.len; i++)
      {
        // TODO: Somehow distinguish between arrays and pointers.
        if(i > 0) Iris_Write(iris, "\n");
        // Copy offset.
        l1 = Iris_NextTmpL(iris);
        Iris_WriteTmpL(iris, l1);
        Iris_WriteFmtNL(iris, " =%s copy %li", Iris_CodegenTypeToQbeType(&node->as.var.type), i * Iris_As(Iris_Type*, node->as.var.type.data)->size);
        // Calc offset.
        l2 = Iris_NextTmpL(iris);
        Iris_WriteTmpL(iris, l2);
        Iris_WriteFmt(iris, " =%s add ", Iris_CodegenTypeToQbeType(&node->as.var.type));
        Iris_WriteTmpL(iris, l1);
        Iris_Write(iris, ", ");
        Iris_WriteSymL(iris, node->as.var.symbol, node->as.var.is_local);
        Iris_WriteNL(iris, "");
        // Store the value into this offset.
        l3 = Iris_CodegenGenerateExpr(iris, tmp->as.lit.as.arr.buff[i]);
        Iris_WriteFmt(iris, "%s ", Iris_CodegenTypeToQbeStore(&node->as.var.type));
        Iris_WriteTmpL(iris, l3);
        Iris_Write(iris, ", ");
        Iris_WriteTmpL(iris, l2);
      }
    }
    else
    {
      Iris_WriteFmtNL(iris, "%s 1", Iris_CodegenTypeToQbeAlloc(&node->as.var.type));
      l1 = Iris_CodegenGenerateExpr(iris, node->as.var.val);
      Iris_WriteFmt(iris, "%s ", Iris_CodegenTypeToQbeStore(&node->as.var.type));
      Iris_WriteTmpL(iris, l1);
      Iris_WriteFmt(iris, ", ");
      Iris_WriteSymL(iris, node->as.var.symbol, node->as.var.is_local);
    } 
    Iris_Write(iris, "\n");
  }
  else if(node->kind == NODE_RET)
  {
    l1 = Iris_CodegenGenerateExpr(iris, node->as.ret);
    Iris_Write(iris, "ret ");
    Iris_WriteTmpL(iris, l1)
    Iris_Write(iris, "\n");
  }
}

static void_t Iris_CodegenGenerateGConstants(Iris* iris, Iris_Node* node)
{
  Iris_StrctMember member = {0};
  Iris_StrctDefStmt* namespace = null;
  Iris_Node* val = null;

  if(node->kind == NODE_LIT_STR)
  {
    node->as.lit.label = Iris_NextTmpL(iris);
    Iris_WriteFmt(iris, "data $.%zu = { ", node->as.lit.label);
    
    for(size_t i = 0; i < node->as.lit.as.str.len; i++)
    {
      if(i > 0) Iris_Write(iris, ", ");
      Iris_WriteFmt(iris, "b %hhd", Iris_CodegenEscapeChar(node->as.lit.as.str.ptr + i, &i));
    }
    
    Iris_WriteNL(iris, ", b 0 }");
  }
  else if(node->kind == NODE_VAR && !node->as.var.is_local)
  {
    val = node->as.var.val;
    Iris_Write(iris, "data ");
    Iris_WriteSymL(iris, node->as.var.symbol, false);
    Iris_Write(iris, " = { ");

    if(node->as.var.is_namespace)
    {
      namespace = val->as.lit.type.data;
      
      for(size_t k = 0; k < namespace->members.len; k++)
      {
        member = namespace->members.buff[k];
        
        if(member.type.kind == TP_STRCT) continue;
        if(k > 0) Iris_Write(iris, ", ");
        
        if(member.type.kind == TP_FN_PTR)
        {
          Iris_WriteFmt(iris, "l ");
          Iris_WriteSymL(iris, Iris_As(Iris_FnDefStmt*, member.type.data)->symbol, false);
        }
        else
        {
          Iris_WriteFmt(iris, "%s ", Iris_CodegenTypeToQbeType(&member.type));
          Iris_WriteNumLit(iris, Iris_As(Iris_Node*, member.val)->as.lit);
        }
      }
    }
    else
    {
      Iris_WriteFmt(iris, "%s ", Iris_CodegenTypeToQbeType(&member.type));
      Iris_WriteNumLit(iris, val->as.lit);
    }

    Iris_WriteNL(iris, " }");      
  }
}

void_t Iris_CodegenMangleSymbols(Iris* iris)
{
  Iris_Module module = {0};
  Iris_String mangled = {0};
  Iris_Node* node = null;

  for(size_t i = 0; i < iris->modules.len; i++)
  {
    module = iris->modules.buff[i];

    for(size_t j = 0; j < module.parser.root->as.body.nodes.len; j++)
    {
      node = module.parser.root->as.body.nodes.buff[j];

      if(node->kind == NODE_VAR)
      {
        mangled = Iris_StringNew(module.name.buff);
        Iris_StringAppend(&mangled, ".");
        Iris_StringAppend(&mangled, node->as.var.symbol.buff);
        node->as.var.symbol = mangled;
      }
      else if(node->kind == NODE_DEF_FN && !node->as.fn_def.is_decl && !Iris_StrnCmp(node->as.fn_def.symbol.buff, "main", 4))
      {
        mangled = Iris_StringNew(module.name.buff);
        Iris_StringAppend(&mangled, ".");
        Iris_StringAppend(&mangled, node->as.fn_def.symbol.buff);
        node->as.fn_def.symbol = mangled;
      }
    }
  }
}

void_t Iris_CodegenGenerate(Iris* iris)
{
  Iris_Node* node = null;
  Iris_Module module = {0};
  Iris_String path = {0};

  Iris_StringAppend(&path, iris->opt.out.buff);
  Iris_StringAppend(&path, ".ssa");

  iris->codegen.out = fopen(path.buff, "w");
  
  if(!iris->codegen.out)
    Iris_Panic("failed to create QBE output file \"%s\"", path.buff);
  
  Iris_CodegenMangleSymbols(iris);

  for(size_t i = 0; i < iris->modules.len; i++)
  {
    module = iris->modules.buff[i];
    Iris_WriteFmtNL(iris, "# Data:[%s]", module.src.path.buff);

    for(size_t j = 0; j < module.parser.root->as.body.nodes.len; j++)
    {
      node = module.parser.root->as.body.nodes.buff[j];

      if(node->kind == NODE_VAR || node->kind == NODE_LIT_STR)
        Iris_CodegenGenerateGConstants(iris, node);
    }
  }

  for(size_t i = 0; i < iris->modules.len; i++)
  {
    module = iris->modules.buff[i];
    Iris_WriteFmtNL(iris, "# Code:[%s]", module.src.path.buff);

    for(size_t j = 0; j < module.parser.root->as.body.nodes.len; j++)
    {
      node = module.parser.root->as.body.nodes.buff[j];

      if(node->kind != NODE_VAR && node->kind != NODE_LIT_STR)
        Iris_CodegenGenerateStmt(iris, node);
    }
  }

  fclose(iris->codegen.out);
}
