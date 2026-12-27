CC          := clang
SRC_DIR     := src
TARGET      ?= runtime
MODE        ?= debug
BUILD_DIR   := build
OUT_DIR     := $(BUILD_DIR)/$(TARGET)/$(MODE)
OBJ_DIR     := $(OUT_DIR)/obj
BIN_DIR     := $(OUT_DIR)/bin
JOBS        ?= 8
MAKEFLAGS   += --no-print-directory -j$(JOBS)

ifneq ($(JOBS),1)
endif

ifeq ($(TARGET),runtime)
TARGET_NAME ?= cx
else ifeq ($(TARGET),editor)
TARGET_NAME ?= cx-ed
endif

TARGET_OUTPUT := $(BIN_DIR)/$(TARGET_NAME)

# Platform specific configuration
ifeq ($(OS),Windows_NT)
CMD_RUN        = .\$(subst /,\,$(1))
CMD_MKDIR      = if not exist "$(1)" (mkdir "$(1)")
CMD_RMDIR      = if exist "$(1)" rmdir /q /s "$(1)"
LDLIBS         += user32 opengl32 gdi32 dwmapi
SANITIZER_OPTS += address
SHELL          := cmd.exe
.SHELLFLAGS    := /C
TARGET_OUTPUT  := $(addsuffix .exe,$(TARGET_OUTPUT))
CFLAGS         += -DPLATFORM_WIN32 -D_CRT_SECURE_NO_WARNINGS -DCX_WIN32_DWM
else
CMD_RUN        = ./$(1)
CMD_MKDIR      := mkdir -p $(1)
CMD_RMDIR      := rm -rf $(1)
LDLIBS         += m GL X11
SANITIZER_OPTS += address,undefined,leak,alignment,nonnull-attribute,pointer-overflow,return
LDFLAGS_debug  += -rdynamic
endif

CFLAGS += \
	-ffp-contract=off \
	-fno-common \
	-fstrict-flex-arrays=3 \
	-Wall -Wextra \
	-Waggregate-return \
	-Walloca \
	-Wbad-function-cast \
	-Wcast-align \
	-Wcast-qual \
	-Wconversion \
	-Wdate-time \
	-Wdisabled-optimization \
	-Wdouble-promotion \
	-Wenum-conversion \
	-Wfloat-equal \
	-Wformat=2 \
	-Winline \
	-Wmissing-declarations \
	-Wmissing-prototypes \
	-Wnested-externs \
	-Wnull-dereference \
	-Wold-style-definition \
	-Wpacked \
	-Wpointer-arith \
	-Wredundant-decls \
	-Wshadow \
	-Wsign-conversion \
	-Wstrict-aliasing \
	-Wstrict-overflow=2 \
	-Wstrict-prototypes \
	-Wundef \
	-Wunreachable-code \
	-Wunused \
	-Wwrite-strings \
	-Wvla \
	-MMD -MP \
	-std=c99 -pedantic-errors

	#-Wswitch-default \
	#-Wswitch-enum \
	#-Wpadded \

CFLAGS_release += \
	-DNDEBUG \
	-fdata-sections \
	-ffunction-sections \
	-fno-asynchronous-unwind-tables \
	-fno-exceptions \
	-fno-unwind-tables \
	-flto \
	-O2

CFLAGS_debug += \
	-fsanitize=$(SANITIZER_OPTS) \
	-fno-omit-frame-pointer \
	-g3 \
	-ggdb \
	-O0

LDFLAGS_release += \
	-flto \
	-s \
	-Wl,--gc-sections \
	-Wl,-Map=$(TARGET_OUTPUT).map

LDFLAGS_debug += \
	-fsanitize=$(SANITIZER_OPTS)

# Do not compile platform-specific code individually:
# We include these types of files in platform-agnostic translation units.
# For example for Windows builds, the file 'foo.win32.c' will be included and built
# as part of the 'foo.c' translation unit.
SRC_IGNORE_WILDCARDS += *.posix.*  # POSIX
SRC_IGNORE_WILDCARDS += *.x11.*    # X11 Window System
SRC_IGNORE_WILDCARDS += *.win32.*    # Windows
SRC_IGNORE_WILDCARDS += *.gl.*     # OpenGL

SRC_ALL        := $(wildcard $(SRC_DIR)/*.c)
SRC_FILTER_OUT := $(foreach x, $(SRC_IGNORE_WILDCARDS), $(wildcard $(SRC_DIR)/$(x)))
SRC            := $(filter-out $(SRC_FILTER_OUT), $(SRC_ALL))

ifeq ($(TARGET),runtime)
SRC := $(filter-out $(SRC_DIR)/cx_ed_app.c, $(SRC))
else ifeq ($(TARGET),editor)
SRC := $(filter-out $(SRC_DIR)/cx_rt_app.c, $(SRC))
endif

OBJ := $(SRC:$(SRC_DIR)/%.c=$(OBJ_DIR)/%.o)

LDLIBS := $(addprefix -l,$(LDLIBS))

default: all

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c | $(OBJ_DIR)
	@$(CC) $(CFLAGS) $(CFLAGS_$(MODE)) -c $< -o $@

$(TARGET_OUTPUT): $(OBJ) | $(BIN_DIR)
	@$(CC) $^ $(LDFLAGS) $(LDFLAGS_$(MODE)) $(LDLIBS) -o $@

$(OBJ_DIR):
	@$(call CMD_MKDIR,$(OBJ_DIR))

$(BIN_DIR):
	@$(call CMD_MKDIR,$(BIN_DIR))

.PHONY: all clean run release release-run debug-run gdb compile_commands

all: $(TARGET_OUTPUT)

clean:
	@$(call CMD_RMDIR,$(BUILD_DIR))

run: $(TARGET_OUTPUT)
	@$(call CMD_RUN,$(TARGET_OUTPUT))

release:
	@$(MAKE) MODE=release all

release-run:
	@$(MAKE) run MODE=release

debug:
	@$(MAKE) MODE=debug all

debug-run:
	@$(MAKE) run MODE=debug

# build debug target, run through gdb, and show backtrace when gdb breaks
# (`set confirm off` disabled confirmation checks inside gdb)

debug-gdb:
	@$(MAKE) debug
	gdb -ex "set confirm off" -ex run -ex bt --args ./$(TARGET_OUTPUT)

# generate compile_commands.json compilation database for clangd lsp tooling

compile_commands:
	@bear -- make clean debug
	@bear --append -- make TARGET=editor debug

# dependency includes

-include $(OBJ:.o=.d)
