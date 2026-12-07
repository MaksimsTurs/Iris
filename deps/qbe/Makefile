.POSIX:
.SUFFIXES: .o .c

PREFIX = /usr/local
BINDIR = $(PREFIX)/bin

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
RV64OBJ  := rv64/targ.o
RV64OBJ  += rv64/abi.o 
RV64OBJ  += rv64/isel.o 
RV64OBJ  += rv64/emit.o
OBJ      = $(COMMOBJ) $(AMD64OBJ) $(ARM64OBJ) $(RV64OBJ)

SRCALL   = $(OBJ:.o=.c)

CC       = clang
CFLAGS   := -std=c99 -march=native -mtune=native
CFLAGS   += -Wall -Wextra -Wpedantic
CFLAGS   += -flto=full -O2 -fomit-frame-pointer -fstrict-aliasing -funroll-loops -fvectorize -fno-plt -fno-semantic-interposition -fno-math-errno -fvisibility=hidden

qbe: $(OBJ)
	$(CC) $(LDFLAGS) $(CFLAGS) $(OBJ) -o $@

.c.o:
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ): all.h ops.h
$(AMD64OBJ): amd64/all.h
$(ARM64OBJ): arm64/all.h
$(RV64OBJ): rv64/all.h
main.o: config.h

config.h:
	@case `uname` in                               \
	*Darwin*)                                      \
		case `uname -m` in                     \
		*arm64*)                               \
			echo "#define Deftgt T_arm64_apple";\
			;;                             \
		*)                                     \
			echo "#define Deftgt T_amd64_apple";\
			;;                             \
		esac                                   \
		;;                                     \
	*)                                             \
		case `uname -m` in                     \
		*aarch64*|*arm64*)                     \
			echo "#define Deftgt T_arm64"; \
			;;                             \
		*riscv64*)                             \
			echo "#define Deftgt T_rv64";  \
			;;                             \
		*)                                     \
			echo "#define Deftgt T_amd64_sysv";\
			;;                             \
		esac                                   \
		;;                                     \
	esac > $@

clean:
	rm -f *.o */*.o

clean-gen: clean
	rm -f config.h

check: qbe
	tools/test.sh all

check-x86_64: qbe
	TARGET=x86_64 tools/test.sh all

check-arm64: qbe
	TARGET=arm64 tools/test.sh all

check-rv64: qbe
	TARGET=rv64 tools/test.sh all

check-amd64_win: qbe
	TARGET=amd64_win tools/test.sh all

src:
	@echo $(SRCALL)

80:
	@for F in $(SRCALL);                       \
	do                                         \
		awk "{                             \
			gsub(/\\t/, \"        \"); \
			if (length(\$$0) > $@)     \
				printf(\"$$F:%d: %s\\n\", NR, \$$0); \
		}" < $$F;                          \
	done

wc:
	@wc -l $(SRCALL)

.PHONY: clean clean-gen check check-arm64 check-rv64 check-amd64_win src 80 wc install uninstall
