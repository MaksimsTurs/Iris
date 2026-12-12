.POSIX:
.SUFFIXES: .o .c

COMMOBJ := main.o 
COMMOBJ += util.o 
COMMOBJ += parse.o 
COMMOBJ += abi.o 
COMMOBJ += cfg.o 
COMMOBJ += mem.o 
COMMOBJ += ssa.o 
COMMOBJ += alias.o 
COMMOBJ += load.o
COMMOBJ += copy.o 
COMMOBJ += fold.o 
COMMOBJ += gvn.o 
COMMOBJ += gcm.o 
COMMOBJ += simpl.o 
COMMOBJ += ifopt.o 
COMMOBJ += live.o 
COMMOBJ += spill.o
COMMOBJ += rega.o
COMMOBJ += emit.o

AMD64OBJ := amd64/targ.o 
AMD64OBJ += amd64/sysv.o 
AMD64OBJ += amd64/isel.o 
AMD64OBJ += amd64/emit.o
AMD64OBJ += amd64/winabi.o

ARM64OBJ := arm64/targ.o 
ARM64OBJ += arm64/abi.o
ARM64OBJ += arm64/isel.o
ARM64OBJ += arm64/emit.o

RV64OBJ := rv64/targ.o
RV64OBJ += rv64/abi.o 
RV64OBJ += rv64/isel.o 
RV64OBJ += rv64/emit.o

OBJ = $(COMMOBJ) $(AMD64OBJ) $(ARM64OBJ) $(RV64OBJ)

SRCALL = $(OBJ:.o=.c)

CC = clang

CFLAGS := -std=c99 -march=native -mtune=native -static
CFLAGS += -Wall
CFLAGS += -Wextra
CFLAGS += -Wpedantic
CFLAGS += -O3 -flto

qbe: $(OBJ)
	$(CC) $(LDFLAGS) $(CFLAGS) $(OBJ) -o $@
	strip --strip-all qbe

clean:
	rm -f *.o */*.o

.c.o:
	$(CC) $(CFLAGS) -c $< -o $@

.PHONY: clean 
