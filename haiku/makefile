# SciTE for Haiku (native Be API)
#   pkgman install lexilla_devel
#   make -C haiku            build into bin/
#   make -C haiku package    out/scite-VERSION-1-x86_64.hpkg
#   make -C haiku install    into ~/config/non-packaged, with a Deskbar entry
# The global property files must stay next to the program.

TOP := ..
BIN := $(TOP)/bin
OBJ := $(TOP)/obj
APP := $(BIN)/SciTE
SYSHDR := /boot/system/develop/headers

CXXFLAGS := -std=c++17 -O2 -Wall -DNDEBUG -DHAIKU -D__unix__ \
	-include stdexcept -include system_error \
	-I. -I$(TOP)/src -I$(TOP)/scintilla/include -I$(TOP)/scintilla/src -I$(TOP)/scintilla/haiku \
	-I$(TOP)/lexilla/access -I$(SYSHDR)/lexilla -I$(TOP)/lua/src
CFLAGS := -O2 -w -DNDEBUG -DLUA_USE_POSIX -DLUA_USE_DLOPEN
LDLIBS := -llexilla -lbe -ltracker

SOURCES := $(wildcard $(TOP)/haiku/*.cxx) $(wildcard $(TOP)/src/*.cxx) \
	$(TOP)/lexilla/access/LexillaAccess.cxx $(TOP)/scintilla/call/ScintillaCall.cxx \
	$(wildcard $(TOP)/scintilla/src/*.cxx) $(wildcard $(TOP)/scintilla/haiku/*.cxx)
CSOURCES := $(filter-out %/lua.c %/luac.c %/onelua.c,$(wildcard $(TOP)/lua/src/*.c))
OBJECTS := $(addprefix $(OBJ)/,$(notdir $(SOURCES:.cxx=.o) $(CSOURCES:.c=.o)))

vpath %.cxx $(sort $(dir $(SOURCES)))
vpath %.c $(sort $(dir $(CSOURCES)))

all: $(APP) data

$(OBJ) $(BIN):
	mkdir -p $@

$(OBJ)/%.o: %.cxx | $(OBJ)
	$(CXX) $(CXXFLAGS) -MMD -c $< -o $@

$(OBJ)/%.o: %.c | $(OBJ)
	$(CC) $(CFLAGS) -MMD -c $< -o $@

$(APP): $(OBJECTS) SciTE.rdef icon.rdef | $(BIN)
	$(CXX) -o $@ $(OBJECTS) $(LDLIBS)
	rc -o $(OBJ)/SciTE.rsrc SciTE.rdef icon.rdef
	xres -o $@ $(OBJ)/SciTE.rsrc
	mimeset -f $@

data: | $(BIN)
	cp $(TOP)/src/*.properties $(TOP)/doc/* $(BIN)/

APPDIR := /boot/home/config/non-packaged/apps/SciTE
MENUDIR := /boot/home/config/settings/deskbar/menu/Applications

install: all
	mkdir -p $(APPDIR) $(MENUDIR) /boot/home/config/non-packaged/bin
	cp -a $(BIN)/. $(APPDIR)/
	ln -sf $(APPDIR)/SciTE /boot/home/config/non-packaged/bin/SciTE
	ln -sf $(APPDIR)/SciTE $(MENUDIR)/SciTE

package: all
	sh package.sh

clean:
	rm -rf ../obj ../bin

-include $(OBJECTS:.o=.d)
.PHONY: all data install package clean
