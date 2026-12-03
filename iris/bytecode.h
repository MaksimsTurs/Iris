#ifndef H_IRIS_BYTECODE
#define H_IRIS_BYTECODE

#include "iris/iris.h"
#include "iris/parser.h"
#include "iris/opcodes.h"
#include "iris/mem.h"
#include "iris/typedef.h"

#include <stddef.h>
#include <stdio.h>

#define IRIS_BYTECODE_DEF_CODE_CAP         256
#define IRIS_BYTECODE_DEF_JMP_ENTRIES_CAP  8

typedef enum
{
  JMP_FN,
  JMP_COND
} Iris_JumpKind;

typedef struct 
{
  size_t offset;
  bool_t is_truthy : 1;
} Iris_JumpCond;

typedef struct
{
  Iris_FnDefStmt* def;
  size_t          offset;
} Iris_JumpFn;

typedef struct
{
  Iris_JumpKind kind;
  union
  {
    Iris_JumpCond cond;
    Iris_JumpFn   fn;
  } as;
} Iris_JumpEntry;

typedef struct
{
  Iris_JumpEntry* buff;
  size_t          cap;
  size_t          len;
} Iris_JumpEntryArray;

typedef struct 
{
  size_t              main_offset;
  Iris_Node*          root;
  Iris_JumpEntryArray jmps;
  i8_t*               buff;
  size_t              cap;
  size_t              len;
} Iris_Bytecode;

void_t Iris_BytecodeNew(Iris_Bytecode* bytecode, Iris_Parser* parser);
void_t Iris_BytecodeGenerate(Iris_Bytecode* bytecode);
void_t Iris_BytecodeDump(const Iris_Bytecode* bytecode);

#endif
