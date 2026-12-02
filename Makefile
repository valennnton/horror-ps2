# Makefile (PS2SDK). Compilar:  make        -> horror.elf
# Con Docker:  docker run -it --rm -v "$PWD:/src" -w /src ps2dev/ps2dev:latest make
#
# Ruta de los datos en tiempo de ejecución (carpeta con meshes/, textures/, audio/):
#   make GAME_ROOT='"host:"'              (PCSX2 con host filesystem / ps2client)
#   make GAME_ROOT='"mass:/ps2_level/"'   (USB; requiere cargar usbd.irx + usbhdfsd.irx)
GAME_ROOT ?= "host:"

EE_BIN  = horror.elf
EE_OBJS = main.o player.o game.o
EE_INCS += -I. -Iengine
EE_CXXFLAGS += -O2 -Wall -fno-exceptions -fno-rtti -fno-threadsafe-statics -DGAME_ROOT='$(GAME_ROOT)'
EE_LIBS = -lgskit_toolkit -lgskit -ldmakit -lpad -laudsrv -lpng -lz -lm -lc -lkernel
EE_LDFLAGS += -L$(PS2SDK)/ports/lib

all: $(EE_BIN)

clean:
	rm -f $(EE_BIN) $(EE_OBJS)

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
