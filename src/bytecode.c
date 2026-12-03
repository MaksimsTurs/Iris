#include "iris/bytecode.h"

#define Iris_BytecodeIsPrimitiveNode($node) (($node)->type == NODE_NUMLIT || ($node)->type == NODE_BOOLLIT || ($node)->type == NODE_NULLLIT || ($node)->type == NODE_INFINITYLIT)
#define Iris_BytecodeIsArg($var) (!($var).val)

static void_t Iris_BytecodeGenerateExpr(Iris_Bytecode* bytecode, Iris_Node* node);

static Iris_Opcode Iris_BytecodeGetFalsyJump(Iris_OpKind kind)
{
  if(kind == OP_EQ)  return OPC_JMPNE;
  if(kind == OP_NEQ) return OPC_JMPE;
  if(kind == OP_EGT) return OPC_JMPL;
  if(kind == OP_ELT) return OPC_JMPG;
  if(kind == OP_GT)  return OPC_JMPL;
  if(kind == OP_LT)  return OPC_JMPG;
  Iris_Panic("unknown comparison operator %i", kind);
}

static Iris_Opcode Iris_BytecodeGetTruthyJump(Iris_OpKind kind)
{
  if(kind == OP_EQ)  return OPC_JMPE;
  if(kind == OP_NEQ) return OPC_JMPNE;
  if(kind == OP_EGT) return OPC_JMPGE;
  if(kind == OP_ELT) return OPC_JMPLE;
  if(kind == OP_GT)  return OPC_JMPG;
  if(kind == OP_LT)  return OPC_JMPL;
  Iris_Panic("unknown comparison operator %i", kind);
}

static Iris_Opcode Iris_BytecodeNegetaJump(Iris_Opcode opcode)
{
  if(opcode == OPC_JMPE)  return OPC_JMPNE;
  if(opcode == OPC_JMPNE) return OPC_JMPE;
  if(opcode == OPC_JMPG)  return OPC_JMPL;
  if(opcode == OPC_JMPL)  return OPC_JMPG;
  if(opcode == OPC_JMPGE) return OPC_JMPLE;
  if(opcode == OPC_JMPLE) return OPC_JMPGE;
  Iris_Panic("unknown comparison operator %i", opcode);
}

static Iris_Opcode Iris_BytecodeGetDerefOpcodeFromType(const Iris_Type* type)
{
  if(type->kind == TP_I8   ||
     type->kind == TP_U8   ||
     type->kind == TP_BOOL) return OPC_DEREF08;
  if(type->kind == TP_I16  ||
     type->kind == TP_U16)  return OPC_DEREF16;
  if(type->kind == TP_I32 ||
     type->kind == TP_U32 ||
     type->kind == TP_F32)  return OPC_DEREF32;
  if(type->kind == TP_I64 ||
     type->kind == TP_U64 ||
     type->kind == TP_F64 ||
     type->kind == TP_PTR)  return OPC_DEREF64;
  Iris_Panic("unknown type kind %i", type->kind);
}

static Iris_Opcode Iris_BytecodeGetMovOpcodeFromType(const Iris_Type* type)
{
  if(type->kind == TP_I8   ||
     type->kind == TP_U8   ||
     type->kind == TP_BOOL) return OPC_MOV08;
  if(type->kind == TP_I16  ||
     type->kind == TP_U16)  return OPC_MOV16;
  if(type->kind == TP_I32 ||
     type->kind == TP_U32 ||
     type->kind == TP_F32)  return OPC_MOV32;
  if(type->kind == TP_I64 ||
     type->kind == TP_U64 ||
     type->kind == TP_F64 ||
     type->kind == TP_PTR)  return OPC_MOV64;
  Iris_Panic("unknown type kind %i", type->kind);
}

static Iris_Opcode Iris_BytecodeGetLoadOpcodeFromType(const Iris_Type* type)
{
  if(type->kind == TP_I8   ||
     type->kind == TP_U8   ||
     type->kind == TP_BOOL) return OPC_LOAD08;
  if(type->kind == TP_I16  ||
     type->kind == TP_U16)  return OPC_LOAD16;
  if(type->kind == TP_I32 ||
     type->kind == TP_U32 ||
     type->kind == TP_F32)  return OPC_LOAD32;
  if(type->kind == TP_I64 ||
     type->kind == TP_U64 ||
     type->kind == TP_F64 ||
     type->kind == TP_PTR)  return OPC_LOAD64;
  Iris_Panic("unknown type kind %i", type->kind);
}

static Iris_AddrMod Iris_BytecodeGetAddrModeForVar(const Iris_VarStmt* var)
{
  if(var->is_global)       return ADDR_MOD_GM;
  else if(!var->is_global) return ADDR_MOD_SM;
  Iris_Panic("can not get addressing mode for variable \"%.*s\"", Iris_As(i32_t, var->symbol.len), var->symbol.buff);
}

static Iris_Opcode Iris_BytecodeOpTypeToOpcode(Iris_OpKind opr)
{
  if(opr == OP_REF)      return OPC_LA;
  if(opr == OP_BIT_AND)  return OPC_BIT_AND;
  if(opr == OP_BIT_OR)   return OPC_BIT_OR;
  if(opr == OP_BIT_XOR)  return OPC_BIT_XOR;
  if(opr == OP_BIT_LSHT) return OPC_BIT_LSHT;
  if(opr == OP_BIT_RSHT) return OPC_BIT_RSHT;
  Iris_Panic("unknown operator %i", opr);
}

static Iris_Opcode Iris_BytecodeGetOpOpcodeForType(Iris_OpKind opr, Iris_TypeKind type)
{
  if(type == TP_I64 || type == TP_PTR)
  {
    if(opr == OP_PLUS)       return OPC_ADDI64;
    if(opr == OP_MINUS)      return OPC_SUBI64;
    if(opr == OP_MUL)        return OPC_MULI64;
    if(opr == OP_DIV)        return OPC_DIVI64;
    if(opr == OP_MOD)        return OPC_MODI64;
    if(opr == OP_NOT)        return OPC_NOTI64;
    if(opr == OP_EGT)        return OPC_ICMPEQ;
    if(opr == OP_ELT)        return OPC_ICMPEQ;
    if(opr == OP_GT)         return OPC_ICMPEQ;
    if(opr == OP_LT)         return OPC_ICMPEQ;
    if(opr == OP_NEQ)        return OPC_ICMPEQ;
    if(opr == OP_EQ)         return OPC_ICMPEQ;
  }
  else if(type == TP_F64)
  {
    if(opr == OP_PLUS)       return OPC_ADDF64;
    if(opr == OP_MINUS)      return OPC_SUBF64;
    if(opr == OP_MUL)        return OPC_MULF64;
    if(opr == OP_DIV)        return OPC_DIVF64;
    if(opr == OP_MOD)        return OPC_MODF64;
    if(opr == OP_NOT)        return OPC_NOTF64;
    if(opr == OP_EQ)         return OPC_FCMPEQ;
  }

  return Iris_BytecodeOpTypeToOpcode(opr);
}

static const char_t* Iris_BytecodeAddrModToString(Iris_AddrMod mode)
{
  switch(mode)
  {
    case ADDR_MOD_ADDR: return "addr";
    case ADDR_MOD_GM:   return "gm";
    case ADDR_MOD_SM:   return "sm";
    case ADDR_MOD_IM:   return "im";
    case ADDR_MOD_IMSM: return "imsm";
    case ADDR_MOD_IMGM: return "imgm";
    default:
      Iris_Panic("unknown addressing mode %i", mode);
  }
}

static const i8_t* Iris_BytecodeOpcToString(Iris_Opcode opcode)
{
  switch(opcode) 
  {
    case OPC_FN:          return "fn";
    case OPC_FN_CALL:     return "call";
    case OPC_FN_RET:      return "ret";
    case OPC_MOV08:       return "mov08";
    case OPC_MOV16:       return "mov16";
    case OPC_MOV32:       return "mov32";
    case OPC_MOV64:       return "mov64";
    case OPC_LOAD08:      return "load08";
    case OPC_LOAD16:      return "load16";
    case OPC_LOAD32:      return "load32";
    case OPC_LOAD64:      return "load64";
    case OPC_LA:          return "la";
    case OPC_DEREF08:     return "deref08";
    case OPC_DEREF16:     return "deref16";
    case OPC_DEREF32:     return "deref32";
    case OPC_DEREF64:     return "deref64";
    case OPC_ADDI64:      return "iadd64";
    case OPC_ADDF64:      return "fadd64";
    case OPC_SUBI64:      return "isub64";
    case OPC_SUBF64:      return "fsub64";
    case OPC_DIVI64:      return "idiv64";
    case OPC_DIVF64:      return "fdiv64";
    case OPC_MULI64:      return "imul64";
    case OPC_MULF64:      return "fmul64";
    case OPC_MODF64:      return "fmod64";
    case OPC_MODI64:      return "imod64";
    case OPC_NOTF64:      return "fnot64";
    case OPC_NOTI64:      return "inot64";
    case OPC_ANDI64:      return "iand64";
    case OPC_ANDF64:      return "fand64";
    case OPC_ORI64:       return "ior64";
    case OPC_ORF64:       return "for64";
    case OPC_BIT_AND:     return "band";
    case OPC_BIT_OR:      return "bor";
    case OPC_BIT_NOT:     return "bnot";
    case OPC_BIT_XOR:     return "bxor";
    case OPC_BIT_LSHT:    return "lsht";
    case OPC_BIT_RSHT:    return "rsht";
    case OPC_JMP:         return "jmp";
    case OPC_JMPG:        return "jmpg";
    case OPC_JMPGE:       return "jmpge";
    case OPC_JMPL:        return "jmpl";
    case OPC_JMPLE:       return "jmple";
    case OPC_JMPE:        return "jmpe";
    case OPC_JMPNE:       return "jmpne";
    case OPC_ICMPEQ:      return "icmp";
    case OPC_FCMPEQ:      return "fcmp";
    default:
      return "Unknown";
  }
}

static bool_t Iris_BytecodeIsCondition(Iris_OpKind opr)
{
  return opr == OP_EQ || opr == OP_NEQ || opr == OP_EGT || opr == OP_ELT || opr == OP_GT || opr == OP_LT;
}

static bool_t Iris_BytecodeIsBindingOp(Iris_OpKind opr)
{
  return opr == OP_AND || opr == OP_OR;
}

static void_t Iris_JumpAddEntry(Iris_JumpEntryArray* jmps, Iris_JumpEntry* entry)
{
  if(jmps->len >= jmps->cap) Iris_ArrayRealloc(*jmps, jmps->cap * 2);
  if(!jmps->buff) Iris_Panic("could not expand jmps table buffer");
  Iris_ArrayPush(*jmps, *entry);
}

static void_t Iris_JumpRemoveEntryFrom(Iris_JumpEntryArray* jmps, size_t index)
{
  Iris_JumpEntry tmp = {0};
  if(!jmps->len) return;
  tmp = jmps->buff[jmps->len - 1];
  jmps->buff[index] = tmp;
  jmps->len--;
}

Iris_Attr(unused)
static Iris_JumpEntry* Iris_JMPGetFnEntry(Iris_JumpEntryArray* jmps, const Iris_Token* name)
{
  Iris_JumpEntry* entry = null;

  for(size_t i = 0; i < jmps->len; i++)
  {
    entry = Iris_ArrayAt(*jmps, i);
    if(entry->kind == JMP_FN && Iris_StrnCmp(name->ptr, entry->as.fn.def->symbol.buff, Iris_Max(name->len, entry->as.fn.def->symbol.len))) return entry;
  }

  return null;
}

static void_t Iris_BytecodeWriteOpcode(Iris_Bytecode* bytecode, Iris_Opcode opcode)
{
  if(bytecode->len >= bytecode->cap) Iris_ArrayRealloc(*bytecode, bytecode->cap * 2);
  if(!bytecode->buff) Iris_Panic("could not expand code buffer");
  *Iris_As(Iris_Opcode*, (bytecode->buff + bytecode->len)) = opcode;
  bytecode->len += sizeof(Iris_Opcode);
}

static void_t Iris_BytecodePatchOpcode(Iris_Bytecode* bytecode, size_t offset, Iris_Opcode opcode)
{
  if(bytecode->len >= bytecode->cap) Iris_ArrayRealloc(*bytecode, bytecode->cap * 2);
  if(!bytecode->buff) Iris_Panic("could not expand code buffer");
  *Iris_As(Iris_Opcode*, (bytecode->buff + offset)) = opcode;
}

static void_t Iris_BytecodeWriteAddrMod(Iris_Bytecode* bytecode, Iris_AddrMod mode)
{
  if(bytecode->len >= bytecode->cap) Iris_ArrayRealloc(*bytecode, bytecode->cap * 2);
  if(!bytecode->buff) Iris_Panic("could not expand code buffer");
  *Iris_As(Iris_AddrMod*, (bytecode->buff + bytecode->len)) = mode;
  bytecode->len += sizeof(Iris_AddrMod);
}

static void_t Iris_BytecodeWriteInt64(Iris_Bytecode* bytecode, i64_t num)
{
  if(bytecode->len >= bytecode->cap) Iris_ArrayRealloc(*bytecode, bytecode->cap * 2);
  if(!bytecode->buff) Iris_Panic("could not expand code buffer");
  *Iris_As(i64_t*, (bytecode->buff + bytecode->len)) = num;
  bytecode->len += sizeof(num);
}

static void_t Iris_BytecodeWriteOffset(Iris_Bytecode* bytecode, size_t num)
{
  if(bytecode->len >= bytecode->cap) Iris_ArrayRealloc(*bytecode, bytecode->cap * 2);
  if(!bytecode->buff) Iris_Panic("could not expand code buffer");
  *Iris_As(size_t*, (bytecode->buff + bytecode->len)) = num;
  bytecode->len += sizeof(num);
}


Iris_Attr(unused)
static void_t Iris_BytecodeWriteInt32(Iris_Bytecode* bytecode, i32_t num)
{
  if(bytecode->len >= bytecode->cap) Iris_ArrayRealloc(*bytecode, bytecode->cap * 2);
  if(!bytecode->buff) Iris_Panic("could not expand code buffer");
  *Iris_As(i32_t*, (bytecode->buff + bytecode->len)) = num;
  bytecode->len += sizeof(num);
}

Iris_Attr(unused)
static void_t Iris_BytecodeWriteInt16(Iris_Bytecode* bytecode, i16_t num)
{
  if(bytecode->len >= bytecode->cap) Iris_ArrayRealloc(*bytecode, bytecode->cap * 2);
  if(!bytecode->buff) Iris_Panic("could not expand code buffer");
  *Iris_As(i16_t*, (bytecode->buff + bytecode->len)) = num;
  bytecode->len += sizeof(num);
}

Iris_Attr(unused)
static void_t Iris_BytecodeWriteInt8(Iris_Bytecode* bytecode, i8_t num)
{
  if(bytecode->len >= bytecode->cap) Iris_ArrayRealloc(*bytecode, bytecode->cap * 2);
  if(!bytecode->buff) Iris_Panic("could not expand code buffer");
  *Iris_As(i8_t*, (bytecode->buff + bytecode->len)) = num;
  bytecode->len += sizeof(num);
}

static void_t Iris_BytecodeWriteFloat64(Iris_Bytecode* bytecode, f64_t num)
{
  if(bytecode->len >= bytecode->cap) Iris_ArrayRealloc(*bytecode, bytecode->cap * 2);
  if(!bytecode->buff) Iris_Panic("could not expand code buffer");
  *Iris_As(f64_t*, (bytecode->buff + bytecode->len)) = num;
  bytecode->len += sizeof(num);
}

static void_t Iris_BytecodePatchInt64(Iris_Bytecode* bytecode, size_t offset, size_t num)
{
  if(offset > bytecode->len) Iris_Panic("can not path \"Int64\" on offset \"%li\", code len is \"%li\"", offset, bytecode->len);
  *Iris_As(size_t*, (bytecode->buff + offset)) = num;
}

static void_t Iris_BytecodePatchJumps(Iris_Bytecode* bytecode, size_t jump_offset, bool_t truthy)
{
  for(size_t i = 0; i < bytecode->jmps.len; i++)
  {
    if(truthy)
    {
      if(bytecode->jmps.buff[i].kind == JMP_COND && bytecode->jmps.buff[i].as.cond.is_truthy)
      {
        Iris_BytecodePatchInt64(bytecode, bytecode->jmps.buff[i].as.cond.offset, jump_offset);
        Iris_JumpRemoveEntryFrom(&bytecode->jmps, i);
        i--;
      }
    }
    else
    {
      if(bytecode->jmps.buff[i].kind == JMP_COND && !bytecode->jmps.buff[i].as.cond.is_truthy)
      {
        Iris_BytecodePatchInt64(bytecode, bytecode->jmps.buff[i].as.cond.offset, jump_offset);
        Iris_JumpRemoveEntryFrom(&bytecode->jmps, i);
        i--;
      }
    }
  }
}

static void_t Iris_BytecodeGenerateCondition(Iris_Bytecode* bytecode, Iris_OpKind bind_op, Iris_Node* node)
{
  Iris_JumpEntry entry = {0};

  if(node->kind == NODE_BIN)
  {
    if(Iris_BytecodeIsCondition(node->as.bin.op))
    {
      Iris_BytecodeGenerateExpr(bytecode, node->as.bin.ls);
      Iris_BytecodeGenerateExpr(bytecode, node->as.bin.rs);
      Iris_BytecodeWriteOpcode(bytecode, Iris_BytecodeGetOpOpcodeForType(node->as.bin.op, node->as.bin.type.kind));
      Iris_BytecodeWriteOpcode(bytecode, bind_op == OP_AND ? Iris_BytecodeGetFalsyJump(node->as.bin.op) : Iris_BytecodeGetTruthyJump(node->as.bin.op));
      entry.as.cond.offset = bytecode->len;
      entry.as.cond.is_truthy = bind_op == OP_AND ? false : true;
      Iris_JumpAddEntry(&bytecode->jmps, &entry);
      Iris_BytecodeWriteInt64(bytecode, -1);
    }
    else
    {
      Iris_BytecodeGenerateExpr(bytecode, node);
    }
  }
  else
  {
    Iris_BytecodeGenerateExpr(bytecode, node);
  }
}

static void_t Iris_BytecodeGenerateExpr(Iris_Bytecode* bytecode, Iris_Node* node)
{
  if(node->kind == NODE_UNARY)
  {
    Iris_VarStmt var = {0};  
    if(node->as.unary.op == OP_DEREF)
    {
      Iris_BytecodeGenerateExpr(bytecode, node->as.unary.operand);
      Iris_BytecodeWriteOpcode(bytecode, Iris_BytecodeGetDerefOpcodeFromType(&node->as.unary.type));
    }
    else if(node->as.unary.op == OP_REF)
    {
      var = Iris_As(Iris_Node*, node->as.unary.operand)->as.var;
      Iris_BytecodeWriteOpcode(bytecode, Iris_BytecodeGetOpOpcodeForType(node->as.unary.op, node->as.unary.type.kind));
      Iris_BytecodeWriteAddrMod(bytecode, Iris_BytecodeGetAddrModeForVar(&var));
      Iris_BytecodeWriteOffset(bytecode, var.offset);
    }
    else if(node->as.unary.op == OP_NOT)
    {
      Iris_BytecodeGenerateExpr(bytecode, node->as.unary.operand);
      Iris_BytecodeWriteOpcode(bytecode, Iris_BytecodeGetOpOpcodeForType(node->as.unary.op, node->as.unary.type.kind));
    }
  }
  else if(node->kind == NODE_BIN)
  {
    Iris_VarStmt var = {0};
    Iris_JumpEntry entry = {0};
    if(node->as.bin.op == OP_ASSIGN)
    {
      if(Iris_As(Iris_Node*, node->as.bin.ls)->kind == NODE_UNARY)
      {
        Iris_BytecodeGenerateExpr(bytecode, node->as.bin.rs);
        Iris_BytecodeGenerateExpr(bytecode, node->as.bin.ls);
      }
      else
      {
        var = Iris_As(Iris_Node*, node->as.bin.ls)->as.var;
        Iris_BytecodeGenerateExpr(bytecode, node->as.bin.rs);
        Iris_BytecodeWriteOpcode(bytecode, Iris_BytecodeGetMovOpcodeFromType(&var.type));
        Iris_BytecodeWriteAddrMod(bytecode, Iris_BytecodeGetAddrModeForVar(&var));
        Iris_BytecodeWriteOffset(bytecode, var.offset);
      }
    }
    else if(node->as.bin.op == OP_AND || node->as.bin.op == OP_OR)
    {
      Iris_BytecodeGenerateCondition(bytecode, node->as.bin.op, node->as.bin.ls);
      Iris_BytecodeGenerateCondition(bytecode, node->as.bin.op, node->as.bin.rs);
    }
    else if(Iris_BytecodeIsCondition(node->as.bin.op))
    {
      Iris_BytecodeGenerateExpr(bytecode, node->as.bin.ls);
      Iris_BytecodeGenerateExpr(bytecode, node->as.bin.rs);
      Iris_BytecodeWriteOpcode(bytecode, Iris_BytecodeGetOpOpcodeForType(node->as.bin.op, node->as.bin.type.kind));
      Iris_BytecodeWriteOpcode(bytecode, Iris_BytecodeGetFalsyJump(node->as.bin.op));
      entry.kind = JMP_COND;
      entry.as.cond.offset = bytecode->len;
      entry.as.cond.is_truthy = false;
      Iris_JumpAddEntry(&bytecode->jmps, &entry);
      Iris_BytecodeWriteInt64(bytecode, -2);
    }
    else
    {
      Iris_BytecodeGenerateExpr(bytecode, node->as.bin.ls);
      Iris_BytecodeGenerateExpr(bytecode, node->as.bin.rs);
      Iris_BytecodeWriteOpcode(bytecode, Iris_BytecodeGetOpOpcodeForType(node->as.bin.op, node->as.bin.type.kind));
    }
  }
  else if(node->kind == NODE_FN_CALL)
  {
    Iris_JumpEntry* entry = null;
    // entry = Iris_JMPGetFnEntry(&bytecode->jmps, &node->as.fn_call.symbol);
    for(size_t i = 0; i < node->as.fn_call.nodes.len; i++) Iris_BytecodeGenerateExpr(bytecode, node->as.fn_call.nodes.buff[i]);
    Iris_BytecodeWriteOpcode(bytecode, OPC_FN_CALL);
    Iris_BytecodeWriteOffset(bytecode, entry->as.fn.offset);
  }
  else if(node->kind == NODE_IDENT)
  {
    if(node->as.var.type.kind == TP_PTR)
    {
      Iris_BytecodeWriteOpcode(bytecode, OPC_LA);
      Iris_BytecodeWriteAddrMod(bytecode, Iris_BytecodeGetAddrModeForVar(&node->as.var));
      Iris_BytecodeWriteOffset(bytecode, node->as.var.offset);
    }
    else
    {
      Iris_BytecodeWriteOpcode(bytecode, Iris_BytecodeGetLoadOpcodeFromType(&node->as.var.type));
      Iris_BytecodeWriteAddrMod(bytecode, Iris_BytecodeGetAddrModeForVar(&node->as.var));
      Iris_BytecodeWriteOffset(bytecode, node->as.var.offset);
    }
  }
  else if(node->kind == NODE_LIT_ARR)
  {
    for(size_t i = 0; i < node->as.lit.as.arr.len; i++) Iris_BytecodeGenerateExpr(bytecode, node->as.lit.as.arr.buff[i]);
  }
  else if(node->kind == NODE_LIT)
  {
    Iris_BytecodeWriteOpcode(bytecode, Iris_BytecodeGetLoadOpcodeFromType(&node->as.lit.type));
    Iris_BytecodeWriteAddrMod(bytecode, ADDR_MOD_IM);
    switch(node->as.lit.type.kind)
    {
      case TP_BOOL:
      case TP_U8:
      case TP_U16:
      case TP_U32:
      case TP_U64:
      case TP_I8:
      case TP_I16:
      case TP_I32:
      case TP_I64:
      case TP_PTR:
      case TP_FN_PTR:
        Iris_BytecodeWriteInt64(bytecode, node->as.lit.as.num.i64);
        break;
      case TP_F32:
      case TP_F64:
        Iris_BytecodeWriteFloat64(bytecode, node->as.lit.as.num.f64);
        break;
      case TP_UNKNOWN:
      case TP_VOID:
      case TP_STRCT:
      default: {}
    }
  }
}

static void_t Iris_BytecodeGenerateStmt(Iris_Bytecode* bytecode, Iris_Node* node)
{
  if(node->kind == NODE_BODY)
  {
    for(size_t i = 0; i < node->as.body.nodes.len; i++) {
      Iris_BytecodeGenerateStmt(bytecode, node->as.body.nodes.buff[i]);
      Iris_BytecodeGenerateExpr(bytecode, node->as.body.nodes.buff[i]);
    }
  }
  else if(node->kind == NODE_DEF_FN)
  {
    Iris_JumpEntry entry = {0};
    Iris_VarStmt arg = {0};
    entry.as.fn.def = &node->as.fn_def;
    entry.as.fn.offset = bytecode->len;
    Iris_JumpAddEntry(&bytecode->jmps, &entry);
    Iris_BytecodeWriteOpcode(bytecode, OPC_FN);
    Iris_BytecodeWriteOffset(bytecode, node->as.fn_def.body.memsize);
    for(size_t i = 0; i < node->as.fn_def.args_count; i++)
    {
      arg = Iris_As(Iris_Node*, node->as.body.nodes.buff[i])->as.var;
      Iris_BytecodeWriteOpcode(bytecode, Iris_BytecodeGetMovOpcodeFromType(&arg.type));
      Iris_BytecodeWriteAddrMod(bytecode, ADDR_MOD_SM);
      Iris_BytecodeWriteOffset(bytecode, arg.offset);
    }
    for(size_t i = 0; i < node->as.fn_def.body.nodes.len; i++) {
      Iris_BytecodeGenerateStmt(bytecode, node->as.fn_def.body.nodes.buff[i]);
      Iris_BytecodeGenerateExpr(bytecode, node->as.fn_def.body.nodes.buff[i]);
    }
    Iris_BytecodeWriteOpcode(bytecode, OPC_FN_RET);
  }
  else if(node->kind == NODE_RET)
  {
    if(node->as.ret) Iris_BytecodeGenerateExpr(bytecode, node->as.ret);
  }
  else if(node->kind == NODE_VAR)
  {
    Iris_Node* val = null;
    if(!Iris_BytecodeIsArg(node->as.var))
    {
      val = Iris_As(Iris_Node*, node->as.var.val);
      if(val->kind == NODE_LIT_ARR)
      {
        for(size_t i = 0; i < val->as.lit.as.arr.len; i++)
        {
          Iris_BytecodeGenerateExpr(bytecode, val->as.lit.as.arr.buff[i]);
          Iris_BytecodeWriteOpcode(bytecode, Iris_BytecodeGetMovOpcodeFromType(&node->as.var.type));
          Iris_BytecodeWriteAddrMod(bytecode, Iris_BytecodeGetAddrModeForVar(&node->as.var));
          Iris_BytecodeWriteOffset(bytecode, node->as.var.offset + (node->as.var.type.size * i));
        }
      }
      else
      {
        Iris_BytecodeGenerateExpr(bytecode, node->as.var.val);
        Iris_BytecodeWriteOpcode(bytecode, Iris_BytecodeGetMovOpcodeFromType(&node->as.var.type));
        Iris_BytecodeWriteAddrMod(bytecode, Iris_BytecodeGetAddrModeForVar(&node->as.var));
        Iris_BytecodeWriteOffset(bytecode, node->as.var.offset);
      }
    }
  }
  else if(node->kind == NODE_IF)
  {
    // TODO: Do condition generation better.
    Iris_IfStmt elif = {0};
    size_t jump_offset = 0;
    size_t last_jump_offset = 0;
    Iris_BytecodeGenerateExpr(bytecode, node->as.branch.cond);
    Iris_BytecodePatchJumps(bytecode, bytecode->len, true);
    if(Iris_As(Iris_Node*, node->as.branch.cond)->kind == NODE_BIN && Iris_BytecodeIsBindingOp(Iris_As(Iris_Node*, node->as.branch.cond)->as.bin.op)) jump_offset = bytecode->len - 12;
    for(size_t i = 0; i < node->as.branch.body.nodes.len; i++) {
      Iris_BytecodeGenerateStmt(bytecode, node->as.branch.body.nodes.buff[i]);
      Iris_BytecodeGenerateExpr(bytecode, node->as.branch.body.nodes.buff[i]);
    }
    if(Iris_As(Iris_Node*, node->as.branch.cond)->kind == NODE_BIN && Iris_BytecodeIsBindingOp(Iris_As(Iris_Node*, node->as.branch.cond)->as.bin.op))
    {
      Iris_BytecodePatchOpcode(bytecode, jump_offset, Iris_BytecodeNegetaJump(*Iris_As(Iris_Opcode*, bytecode->buff + jump_offset)));
      Iris_BytecodePatchInt64(bytecode, jump_offset + 4, bytecode->len);
    }
    Iris_BytecodePatchJumps(bytecode, bytecode->len, false);
    if(node->as.branch.next_conds.len > 0 && !Iris_As(Iris_Node*, node->as.branch.next_conds.buff[0])->as.branch.cond)
    {
      Iris_BytecodeWriteOpcode(bytecode, OPC_JMP);
      jump_offset = bytecode->len;
      Iris_BytecodeWriteInt64(bytecode, -1);
      Iris_BytecodePatchInt64(bytecode, last_jump_offset + 4, bytecode->len);
      elif = Iris_As(Iris_Node*, node->as.branch.next_conds.buff[0])->as.branch;
      for(size_t i = 0; i < elif.next_conds.len; i++) {
        Iris_BytecodeGenerateStmt(bytecode, elif.next_conds.buff[i]);
        Iris_BytecodeGenerateExpr(bytecode, elif.next_conds.buff[i]);
      }
      Iris_BytecodePatchInt64(bytecode, jump_offset, bytecode->len);
    }
  }
  else if(node->kind == NODE_FOR)
  {
    // TODO: Don't work with complex conditions. Do condition generation better.
    size_t jump_offset = 0;
    Iris_BytecodeGenerateStmt(bytecode, node->as.loop.init);
    jump_offset = bytecode->len;
    Iris_BytecodeGenerateExpr(bytecode, node->as.loop.cond);
    Iris_BytecodeGenerateExpr(bytecode, node->as.loop.inc);
    for(size_t i = 0; i < node->as.loop.body.nodes.len; i++) {
      Iris_BytecodeGenerateStmt(bytecode, node->as.loop.body.nodes.buff[i]);
      Iris_BytecodeGenerateExpr(bytecode, node->as.loop.body.nodes.buff[i]);
    }
    Iris_BytecodeWriteOpcode(bytecode, OPC_JMP);
    Iris_BytecodeWriteOffset(bytecode, jump_offset);
    Iris_BytecodePatchJumps(bytecode, bytecode->len, false);
  }
}

 
void_t Iris_BytecodeNew(Iris_Bytecode* bytecode, Iris_Parser* parser)
{
  bytecode->root = parser->root;
  Iris_ArrayNew(*bytecode, IRIS_BYTECODE_DEF_CODE_CAP);
  if(!bytecode->buff) Iris_Panic("could not allocate buffer for code");
  Iris_ArrayNew(bytecode->jmps, IRIS_BYTECODE_DEF_JMP_ENTRIES_CAP);
  if(!bytecode->jmps.buff) Iris_Panic("could not allocate buffer for jump table");
}

void_t Iris_BytecodeGenerate(Iris_Bytecode* bytecode)
{
  Iris_BytecodeGenerateStmt(bytecode, bytecode->root);
}

void_t Iris_BytecodeDump(const Iris_Bytecode* bytecode)
{
  ptr_t ip = bytecode->buff;
  size_t a = 0;
  Iris_Opcode code = 0;
  Iris_AddrMod mod = 0;

  printf("Size of bytecode: %li\n", bytecode->len);

  while((Iris_As(i8_t*, ip) - bytecode->buff) < Iris_As(i64_t, bytecode->len))
  {
    code = *(Iris_Opcode*)ip;
    printf("%03li: \e[2m%s\e[0m ", (i8_t*)ip - bytecode->buff, Iris_BytecodeOpcToString(code));
    ip += sizeof(code);

    switch(code) 
    {
      case OPC_MOV08:
      case OPC_MOV16:
      case OPC_MOV32:
      case OPC_MOV64:
        mod = *(Iris_AddrMod*)ip;
        ip += sizeof(Iris_AddrMod);
        printf("%s", Iris_BytecodeAddrModToString(mod));
        a = *(size_t*)ip;
        ip += sizeof(size_t);

        if(mod == ADDR_MOD_IMSM)    
        {
          printf(" %li %x\n", a, *(i8_t*)ip);
          if(code == OPC_MOV08)      ip += 1;
          else if(code == OPC_MOV16) ip += 2;
          else if(code == OPC_MOV32) ip += 4;
          else if(code == OPC_MOV64) ip += 8;
        }
        else if(mod == ADDR_MOD_ADDR) printf("\n");
        else if(mod == ADDR_MOD_SM) printf(" %li\n", a);
        
        break;
      case OPC_LOAD08:
      case OPC_LOAD16:
      case OPC_LOAD32:
      case OPC_LOAD64:
        mod = *(Iris_AddrMod*)ip;
        ip += sizeof(Iris_AddrMod);
        printf("%s", Iris_BytecodeAddrModToString(mod));

        if(mod == ADDR_MOD_IM)
        {
          printf(" %x\n", *(i8_t*)ip); 
        }
        else if(mod == ADDR_MOD_SM)
        {
          printf(" %li\n", *(size_t*)ip); 
        }
        
        if(code == OPC_LOAD08)      ip += 1;
        else if(code == OPC_LOAD16) ip += 2;
        else if(code == OPC_LOAD32) ip += 4;
        else if(code == OPC_LOAD64) ip += 8;
        break;
      case OPC_LA:
        mod = *(Iris_AddrMod*)ip;
        ip += sizeof(Iris_AddrMod);
        printf("%s %li\n", Iris_BytecodeAddrModToString(mod), *(size_t*)ip);
        ip += sizeof(size_t);
        break;
      case OPC_FN:
        a = *(size_t*)ip;
        ip += sizeof(a);
        printf("%li\n", a);
        break;
      case OPC_FN_CALL:
        a = *(size_t*)ip;
        ip += sizeof(a);
        printf("%li\n", a);
        break;
      case OPC_JMP:
      case OPC_JMPE:
      case OPC_JMPG:
      case OPC_JMPL:
      case OPC_JMPNE:
      case OPC_JMPLE:
      case OPC_JMPGE:
        a = *(size_t*)ip;
        ip += sizeof(size_t);
        printf("%li\n", a);
        break;
      case OPC_DEREF08:
      case OPC_DEREF16:
      case OPC_DEREF32:
      case OPC_DEREF64:
      case OPC_ICMPEQ:
      case OPC_FCMPEQ:
      case OPC_FN_RET:
      case OPC_ADDI64:
      case OPC_ADDF64:
      case OPC_ANDF64:
      case OPC_ANDI64:
      case OPC_BIT_AND:
      case OPC_BIT_LSHT:
      case OPC_BIT_NOT:
      case OPC_BIT_OR:
      case OPC_BIT_RSHT:
      case OPC_BIT_XOR:
      case OPC_SUBI64:
      case OPC_SUBF64:
      case OPC_DIVF64:
      case OPC_DIVI64:
      case OPC_MODF64:
      case OPC_MODI64:
      case OPC_MULF64:
      case OPC_MULI64:
      case OPC_NOTF64:
      case OPC_NOTI64:
      case OPC_ORF64:
      case OPC_ORI64:
      default: printf("\n");
    }
  }
}
