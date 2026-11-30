#ifndef H_IRIS_OPC
#define H_IRIS_OPC

#define Iris_OpcodeCreate($name, $id, $type) OPC_##$name = ($id | (1 << ($type + 8)))

typedef enum
{
  OPCID_ADD,
  OPCID_SUB,
  OPCID_MUL,
  OPCID_DIV,
  OPCID_MOD,
  OPCID_OR,
  OPCID_AND,
  OPCID_NOT,
  OPCID_BIT_OR,
  OPCID_BIT_AND,
  OPCID_BIT_NOT,
  OPCID_BIT_XOR,
  OPCID_BIT_LSHT,
  OPCID_BIT_RSHT,
  OPCID_MOV,
  OPCID_LOAD,
  OPCID_LA,
  OPCID_DEREF,
  OPCID_FN,
  OPCID_FN_RET,
  OPCID_FN_CALL,
  OPCID_JMP,
  OPCID_CMP,
} Iris_OpcodeId;

typedef enum 
{
  ADDR_MOD_ADDR,
  ADDR_MOD_SM,
  ADDR_MOD_GM,
  ADDR_MOD_IM,
  ADDR_MOD_IMSM,
  ADDR_MOD_IMGM
} Iris_AddrMod;

typedef enum 
{
  Iris_OpcodeCreate(MOV08,          OPCID_MOV,          10),
  Iris_OpcodeCreate(MOV16,          OPCID_MOV,          11),
  Iris_OpcodeCreate(MOV32,          OPCID_MOV,          12),
  Iris_OpcodeCreate(MOV64,          OPCID_MOV,          13),
  Iris_OpcodeCreate(LOAD08,         OPCID_LOAD,         10),
  Iris_OpcodeCreate(LOAD16,         OPCID_LOAD,         11),
  Iris_OpcodeCreate(LOAD32,         OPCID_LOAD,         12),
  Iris_OpcodeCreate(LOAD64,         OPCID_LOAD,         13),
  Iris_OpcodeCreate(LA,             OPCID_LA,           0),
  Iris_OpcodeCreate(DEREF08,        OPCID_DEREF,        0),
  Iris_OpcodeCreate(DEREF16,        OPCID_DEREF,        1),
  Iris_OpcodeCreate(DEREF32,        OPCID_DEREF,        2),
  Iris_OpcodeCreate(DEREF64,        OPCID_DEREF,        3),
  Iris_OpcodeCreate(ADDI64,         OPCID_ADD,          0),
  Iris_OpcodeCreate(ADDF64,         OPCID_ADD,          1),
  Iris_OpcodeCreate(SUBI64,         OPCID_SUB,          0),
  Iris_OpcodeCreate(SUBF64,         OPCID_SUB,          1),
  Iris_OpcodeCreate(MULI64,         OPCID_MUL,          0),
  Iris_OpcodeCreate(MULF64,         OPCID_MUL,          1),
  Iris_OpcodeCreate(DIVI64,         OPCID_DIV,          0),
  Iris_OpcodeCreate(DIVF64,         OPCID_DIV,          1),
  Iris_OpcodeCreate(MODI64,         OPCID_MOD,          0),
  Iris_OpcodeCreate(MODF64,         OPCID_MOD,          1),
  Iris_OpcodeCreate(ORI64,          OPCID_OR,           0),
  Iris_OpcodeCreate(ORF64,          OPCID_OR,           1),
  Iris_OpcodeCreate(ANDI64,         OPCID_AND,          0),
  Iris_OpcodeCreate(ANDF64,         OPCID_AND,          1),
  Iris_OpcodeCreate(NOTI64,         OPCID_NOT,          0),
  Iris_OpcodeCreate(NOTF64,         OPCID_NOT,          1),
  Iris_OpcodeCreate(BIT_OR,         OPCID_BIT_OR,       0),
  Iris_OpcodeCreate(BIT_AND,        OPCID_BIT_AND,      0),
  Iris_OpcodeCreate(BIT_NOT,        OPCID_BIT_NOT,      0),
  Iris_OpcodeCreate(BIT_XOR,        OPCID_BIT_XOR,      0),
  Iris_OpcodeCreate(BIT_LSHT,       OPCID_BIT_LSHT,     0),
  Iris_OpcodeCreate(BIT_RSHT,       OPCID_BIT_RSHT,     0),
  Iris_OpcodeCreate(FN,             OPCID_FN,           0),
  Iris_OpcodeCreate(FN_CALL,        OPCID_FN_CALL,      0),
  Iris_OpcodeCreate(FN_RET,         OPCID_FN_RET,       0),
  Iris_OpcodeCreate(JMP,            OPCID_JMP,          0),
  Iris_OpcodeCreate(JMPG,           OPCID_JMP,          1),
  Iris_OpcodeCreate(JMPGE,          OPCID_JMP,          2),
  Iris_OpcodeCreate(JMPL,           OPCID_JMP,          3),
  Iris_OpcodeCreate(JMPLE,          OPCID_JMP,          4),
  Iris_OpcodeCreate(JMPE,           OPCID_JMP,          5),
  Iris_OpcodeCreate(JMPNE,          OPCID_JMP,          6),
  Iris_OpcodeCreate(ICMPEQ,         OPCID_CMP,          0),
  Iris_OpcodeCreate(FCMPEQ,         OPCID_CMP,          1),
} Iris_Opcode;

#endif
