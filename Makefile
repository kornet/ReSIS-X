# ReSIS-X — Windows (MinGW-w64) and POSIX (CLI only)
#
# Needs system zlib (headers + libz):
#   MSYS2 MinGW64:  pacman -S mingw-w64-x86_64-zlib
#   Debian/Ubuntu:  sudo apt install zlib1g-dev
#   macOS:          brew install zlib
#
# Override search path if needed:
#   make ZLIB_CFLAGS="-I/path/include" ZLIB_LIBS="-L/path/lib -lz"

CC       ?= gcc
PREFIX   ?= /usr/local
BINDIR   ?= $(PREFIX)/bin

CPPFLAGS += -Iinclude -Isrc $(ZLIB_CFLAGS)
CFLAGS   ?= -O2 -Wall -Wextra
CFLAGS   += -finput-charset=UTF-8 -fexec-charset=UTF-8

LDFLAGS  ?=

# Detect Windows / MinGW vs POSIX hosts.
ifeq ($(OS),Windows_NT)
  PLATFORM := windows
else
  UNAME_S := $(shell uname -s 2>/dev/null || echo Unknown)
  ifneq (,$(findstring MINGW,$(UNAME_S)))
    PLATFORM := windows
  else ifneq (,$(findstring MSYS,$(UNAME_S)))
    PLATFORM := windows
  else ifneq (,$(findstring CYGWIN,$(UNAME_S)))
    PLATFORM := windows
  else
    PLATFORM := posix
  endif
endif

COMMON_OBJS := src/sis.o src/master_palette.o src/sis_plat.o

ifeq ($(PLATFORM),windows)
  EXE    := .exe
  LDLIBS ?= $(ZLIB_LIBS) -lz -lcomdlg32
  ALL_TARGETS := resis-convert$(EXE) resis-view$(EXE)
else
  EXE    :=
  LDLIBS ?= $(ZLIB_LIBS) -lz
  ALL_TARGETS := resis-convert$(EXE)
endif

.PHONY: all clean install decode viewer

all: $(ALL_TARGETS)

decode: resis-convert$(EXE)
viewer: resis-view$(EXE)

resis-convert$(EXE): src/resis-convert.o $(COMMON_OBJS)
ifeq ($(PLATFORM),windows)
	$(CC) $(LDFLAGS) -municode -o $@ $^ $(LDLIBS)
else
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)
endif

resis-view$(EXE): src/resis-view.o $(COMMON_OBJS)
	$(CC) $(LDFLAGS) -mwindows -municode -o $@ $^ $(LDLIBS)

src/%.o: src/%.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

install: resis-convert$(EXE)
	install -d $(DESTDIR)$(BINDIR)
	install -m 755 resis-convert$(EXE) $(DESTDIR)$(BINDIR)/resis-convert$(EXE)

clean:
	rm -f src/*.o resis-convert$(EXE) resis-view$(EXE) resis-convert resis-view
