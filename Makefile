# BananaOS Companion: the pages for GBA and DS games, as a library and the app.
#   make          build/libcompanion.a, and the app: build/companion
#   make package  the app as the Store installs it: dist/bananaos-companion-<version>.zip (tools/package.sh)
#   make test     the library, every test, and the guides' check (tests/run.sh)
# A cross build sets CXX, CC, AR and PKG_CONFIG. Needs freetype and zlib.
CXX ?= g++
CC ?= gcc
AR ?= ar
PKG_CONFIG ?= pkg-config
CXXFLAGS ?= -O2
CFLAGS ?= -O2
override CXXFLAGS += -std=c++17 -Wall -Wno-unused-function -Isrc -MMD -MP $(shell $(PKG_CONFIG) --cflags freetype2 libdrm)
override CFLAGS += -Wall -MMD -MP
# (a function or table nothing uses is left out of the program: the drawing and theme code is BananaOS's whole)
override CXXFLAGS += -ffunction-sections -fdata-sections
override CFLAGS += -ffunction-sections -fdata-sections
override LDFLAGS += -Wl,--gc-sections
LIBS = $(shell $(PKG_CONFIG) --libs freetype2 zlib libdrm) -lpthread

B = build
SRC = $(wildcard src/*.cpp src/nds/*.cpp src/gba/*.cpp rnds/*.cpp)
CSRC = $(wildcard src/*.c)
OBJ = $(SRC:%.cpp=$(B)/%.o) $(CSRC:%.c=$(B)/%.c.o)
LIB = $(B)/libcompanion.a
TESTS = pokemon nds-rom nds-townmap guide nds-pages nds-ram gba-rom gba-exp nds-romfile nds-logic gba-live complink soft-base gba-pages app gamecomp games
# (made by hand when their data changes: they read the player's own ROMs)
GENS = nds-rom-dump gba-map-dump gba-hidden-items gba-items-gen gba-expitems-gen

all: $(LIB) $(B)/companion

$(LIB): $(OBJ)
	rm -f $@
	$(AR) rcs $@ $(OBJ)

# (the C++ runtime in it: the handheld's need not be the one it was built with)
$(B)/companion: $(B)/app/main.o $(B)/app/home.o $(LIB)
	$(CXX) $(LDFLAGS) -static-libstdc++ -static-libgcc -o $@ $(B)/app/main.o $(B)/app/home.o $(LIB) $(LIBS)
$(B)/app/main.o $(B)/app/home.o: override CXXFLAGS += -DCOMPANION_VERSION='"$(shell cat VERSION)"'
$(B)/app/main.o $(B)/app/home.o: VERSION

$(B)/%.o: %.cpp Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

$(B)/%.c.o: %.c Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

$(B)/tests/%: tests/%.cpp $(LIB) Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LIB) $(LIBS)

tests: $(TESTS:%=$(B)/tests/%-test)
generators: $(GENS:%=$(B)/tests/%)

test: all tests generators
	sh tests/run.sh

clean:
	rm -rf $(B) tests/out

package:
	sh tools/package.sh

-include $(OBJ:.o=.d) $(B)/app/main.d $(B)/app/home.d $(wildcard $(B)/tests/*.d)
.PHONY: package all tests generators test clean
