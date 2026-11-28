EE_BIN = horror.elf
EE_OBJS = main.o player.o
EE_LIBS = -lgsKit -ldmakit -lgskit -laudsrv -lpad -lkernel -lc

all: $(EE_BIN)

clean:
	rm -f *.o *.elf

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal