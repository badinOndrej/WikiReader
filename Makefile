# Makefile for WikiReader (PocketBook ARM Linux + Desktop SDL2 Simulator)

OUT = wiki_reader.app
SIM_OUT = wiki_reader_sim

SRC = wiki_reader.cpp app.cpp ui.cpp wiki_api.cpp json.cpp html_parser.cpp storage.cpp layout.cpp math_layout.cpp image_loader.cpp utils.cpp i18n.cpp
SIM_SRC = $(SRC) sim/inkview_sim.cpp

STD = -std=gnu++14
OPT = -O2
WARN = -Wall -Wextra -Wno-unused-parameter

SDKPATH_FILE := sdkpath.txt
SDKDIR := $(shell if [ -f $(SDKPATH_FILE) ]; then cat $(SDKPATH_FILE); fi)
SYSROOT := $(SDKDIR)/usr/arm-obreey-linux-gnueabi/sysroot

PB_CFLAGS = -I$(SYSROOT)/usr/include/libxml2
PB_LDFLAGS = -Wl,--no-as-needed -Wl,--copy-dt-needed-entries -lm -Wl,--as-needed \
             -linkview -lcurl -lxml2 -lsqlite3 -ljpeg -lpng -lz -lpthread

SIM_CFLAGS = -DWIKI_SIMULATOR -Isim -I. \
             $(shell pkg-config --cflags sdl2 SDL2_ttf libcurl libxml-2.0 libpng libjpeg 2>/dev/null)
SIM_LDFLAGS = $(shell pkg-config --libs sdl2 SDL2_ttf libcurl libxml-2.0 libpng libjpeg 2>/dev/null || echo "-lSDL2 -lSDL2_ttf -lcurl -lxml2 -lpng -ljpeg") \
              -lz -ldl -lm -lpthread

all: $(OUT)

$(OUT): $(SRC) app.h ui.h wiki_api.h json.h html_parser.h storage.h layout.h math_layout.h image_loader.h utils.h i18n.h
	@if [ -z "$(strip $(SDKDIR))" ]; then echo "$(SDKPATH_FILE) not found or empty — create it with the SDK base path" >&2; exit 1; fi
	$(SDKDIR)/usr/bin/arm-obreey-linux-gnueabi-g++ $(SRC) -o $(OUT) $(STD) $(OPT) $(WARN) $(PB_CFLAGS) $(PB_LDFLAGS)

sim: $(SIM_OUT)

$(SIM_OUT): $(SIM_SRC) sim/inkview.h sim/sqlite3.h app.h ui.h wiki_api.h json.h html_parser.h storage.h layout.h math_layout.h image_loader.h utils.h i18n.h
	g++ $(SIM_SRC) -o $(SIM_OUT) $(STD) $(OPT) $(WARN) $(SIM_CFLAGS) $(SIM_LDFLAGS)

run-sim: $(SIM_OUT)
	./$(SIM_OUT)

clean:
	rm -f $(OUT) $(SIM_OUT)

.PHONY: all clean sim run-sim
