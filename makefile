# Build target
#   editor:  Build the cx editor application (default)
#   runtime: Build the cx runtime application
TARGET    ?= editor

# Build mode configuration
#   debug:   Build target in debug configuration (default)
#   release: Build target in release configuration
MODE      ?= debug

CC        := clang
SRC_DIR   ?= src
BUILD_DIR ?= build
OUT_DIR   ?= $(BUILD_DIR)/$(TARGET)_$(MODE)
OBJ_DIR   ?= $(OUT_DIR)/obj
BIN_DIR   ?= $(OUT_DIR)/bin

JOBS      ?= 8
MAKEFLAGS += -j$(JOBS)

CFLAGS += \
    -I$(SRC_DIR) \
	-ffp-contract=off \
	-fno-common \
	-fstrict-flex-arrays=3 \
	-Wall \
	-Wextra \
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
	-MMD \
	-MP \
	-std=c99 \
	-pedantic-errors \
	-Wswitch-default \
	-Wswitch-enum

CFLAGS_RELEASE += \
	-DNDEBUG \
	-fdata-sections \
	-ffunction-sections \
	-fno-asynchronous-unwind-tables \
	-fno-exceptions \
	-fno-unwind-tables \
	-flto \
	-O2

CFLAGS_DEBUG += \
	-fno-omit-frame-pointer \
	-g3 \
	-O0

CFLAGS_WINDOWS += \
    -DCX_PLATFORM_WIN32 \
    -D_CRT_SECURE_NO_WARNINGS \
    -DCX_WIN32_DWM

CFLAGS_WINDOWS_RELEASE +=

CFLAGS_WINDOWS_DEBUG += \
    -fsanitize=address

CFLAGS_LINUX += \
    -DCX_PLATFORM_LINUX

CFLAGS_LINUX_RELEASE +=

CFLAGS_LINUX_DEBUG += \
    -fsanitize=address,undefined,leak,alignment,nonnull-attribute,pointer-overflow,return

LDFLAGS_RELEASE += \
	-flto \
	-s \
	-Wl,--gc-sections \
	-Wl,-Map=$(TARGET_OUTPUT).map

LDFLAGS_DEBUG +=

LDFLAGS_WINDOWS +=

LDFLAGS_WINDOWS_RELEASE +=

LDFLAGS_WINDOWS_DEBUG += \
    -fsanitize=address

LDFLAGS_LINUX += \
    -rdynamic

LDFLAGS_LINUX_RELEASE +=

LDFLAGS_LINUX_DEBUG += \
    -fsanitize=address,undefined,leak,alignment,nonnull-attribute,pointer-overflow,return

LDLIBS_WINDOWS += \
    dwmapi \
	gdi32 \
	opengl32 \
	user32

LDLIBS_LINUX += \
    m \
	GL \
	X11

# Target-specific

ifeq ($(TARGET),editor)
    TARGET_APP_FILENAME ?= cx
    TARGET_SRC_DIR      := editor
else ifeq ($(TARGET),runtime)
    TARGET_APP_FILENAME ?= cxrt
    TARGET_SRC_DIR      := runtime
else
    $(error Invalid TARGET value: '$(TARGET)'. Valid values are 'editor' and 'runtime')
endif

TARGET_SRC_DIR := $(SRC_DIR)/$(TARGET_SRC_DIR)

# Build mode-specific

ifeq ($(MODE),release)
    CFLAGS  += $(CFLAGS_RELEASE)
    LDFLAGS += $(LDFLAGS_RELEASE)
else ifeq ($(MODE),debug)
    CFLAGS  += $(CFLAGS_DEBUG)
    LDFLAGS += $(LDFLAGS_DEBUG)
else
    $(error Invalid MODE value: '$(MODE)'. Valid values are 'release' and 'debug')
endif

# Platform-specific

SRC_FILTER_TAGS_ALL = posix win32 x11

ifeq ($(OS),Windows_NT)
    PLATFORM := Windows
else
    PLATFORM := $(shell uname -s)
endif

ifeq ($(PLATFORM),Windows)
    CFLAGS  += $(CFLAGS_WINDOWS)
    LDFLAGS += $(LDFLAGS_WINDOWS)
    LDLIBS  += $(LDLIBS_WINDOWS)
    ifeq ($(MODE),release)
        CFLAGS  += $(CFLAGS_WINDOWS_RELEASE)
        LDFLAGS += $(LDFLAGS_WINDOWS_RELEASE)
    else ifeq ($(MODE),debug)
        CFLAGS  += $(CFLAGS_WINDOWS_DEBUG)
        LDFLAGS += $(LDFLAGS_WINDOWS_DEBUG)
    endif
    SRC_FILTER_TAGS     += win32
    CMD_RUN              = .\$(subst /,\,$(1))
    CMD_MKDIR            = if not exist "$(1)" (mkdir "$(1)")
    CMD_RMDIR            = if exist "$(1)" rmdir /q /s "$(1)"
    TARGET_APP_FILENAME := $(addsuffix .exe,$(TARGET_APP_FILENAME))
else
    CFLAGS  += $(CFLAGS_LINUX)
    LDFLAGS += $(LDFLAGS_LINUX)
    LDLIBS  += $(LDLIBS_LINUX)
    ifeq ($(MODE),release)
        CFLAGS  += $(CFLAGS_LINUX_RELEASE)
        LDFLAGS += $(LDFLAGS_LINUX_RELEASE)
    else ifeq ($(MODE),debug)
        CFLAGS  += $(CFLAGS_LINUX_DEBUG)
        LDFLAGS += $(LDFLAGS_LINUX_DEBUG)
    endif
    SRC_FILTER_TAGS    += posix x11
    CMD_RUN             = ./$(1)
    CMD_MKDIR          := mkdir -p $(1)
    CMD_RMDIR          := rm -rf $(1)
endif

CFLAGS += -I$(TARGET_SRC_DIR)
LDLIBS := $(addprefix -l,$(LDLIBS))

SRC_COMMON = $(wildcard $(SRC_DIR)/*.c)
SRC_TARGET = $(wildcard $(TARGET_SRC_DIR)/*.c)
SRC_ALL    = $(SRC_COMMON) $(SRC_TARGET)
SRC_FILTERED_BY_TAG = \
	$(foreach tag,$(SRC_FILTER_TAGS),$(filter %.$(tag).c,$(SRC_ALL)))
SRC_UNTAGGED = \
    $(filter-out $(foreach tag,$(SRC_FILTER_TAGS_ALL),%.$(tag).c),$(SRC_ALL))
SRC = $(SRC_UNTAGGED) $(SRC_FILTERED_BY_TAG)
OBJ := $(SRC:$(SRC_DIR)/%.c=$(OBJ_DIR)/%.o)

TARGET_OUTPUT := $(BIN_DIR)/$(TARGET_APP_FILENAME)

# Build target application
default: $(TARGET_OUTPUT)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	@$(call CMD_MKDIR,$(@D))
	@$(CC) $(CFLAGS) -c $< -o $@

$(TARGET_OUTPUT): $(OBJ)
	@$(call CMD_MKDIR,$(@D))
	@$(CC) $^ $(LDFLAGS) $(LDLIBS) -o $@

.PHONY: clean run 

# Delete all build artefacts
clean:
	@$(call CMD_RMDIR,$(BUILD_DIR))

# Run the target application
run: $(TARGET_OUTPUT)
	$(call CMD_RUN,$(TARGET_OUTPUT) $(ARGS))

# dependency includes

-include $(OBJ:.o=.d)
