#######################################
# Build constants
#######################################

BUILD_DIR = build
INCLUDE_DIR = include
KERNEL_LIBS = libnl-genl-3.0
SRC_DIR = src
MACROS_FILE = $(BUILD_DIR)/macros

#######################################
# Build-time program parameters
#######################################

# Colors
HIGH_CONNECTION_QUALITY_COLOR ?= \#FFFFFF
MEDIUM_CONNECTION_QUALITY_COLOR ?= \#AAAAAA
LOW_CONNECTION_QUALITY_COLOR ?= \#555555
INACTIVE_CONNECTION_COLOR ?= \#000000

# Text style
PANGO_PROPS ?=

#######################################
# Build flags
#######################################

BEAR_ARGS ?=
CFLAGS ?=
MACROS += -D'HIGH_CONNECTION_QUALITY_COLOR="$(HIGH_CONNECTION_QUALITY_COLOR)"' \
    -D'MEDIUM_CONNECTION_QUALITY_COLOR="$(MEDIUM_CONNECTION_QUALITY_COLOR)"' \
    -D'LOW_CONNECTION_QUALITY_COLOR="$(LOW_CONNECTION_QUALITY_COLOR)"' \
    -D'INACTIVE_CONNECTION_COLOR="$(INACTIVE_CONNECTION_COLOR)"' \
    -D'PANGO_PROPS="$(PANGO_PROPS)"'

ifdef CABLE_LABEL
    MACROS += -D'CABLE_LABEL="$(CABLE_LABEL)"'
    BEAR_ARGS += CABLE_LABEL="$(CABLE_LABEL)"
endif
ifdef WIRELESS_LABEL
    MACROS += -D'WIRELESS_LABEL="$(WIRELESS_LABEL)"'
    BEAR_ARGS += WIRELESS_LABEL="$(WIRELESS_LABEL)"
endif
ifdef LABEL_SEPARATOR
	MACROS += -D'LABEL_SEPARATOR="$(LABEL_SEPARATOR)"'
    BEAR_ARGS += LABEL_SEPARATOR="$(LABEL_SEPARATOR)"
endif
ifeq ('$(DISPLAY_SERVER)', 'wayland')
    MACROS += -DSWAYBAR
    BEAR_ARGS += DISPLAY_SERVER="$(DISPLAY_SERVER)"
endif
ifdef DEBUG
	MACROS += -DDEBUG
	BEAR_ARGS += DEBUG=1
	CFLAGS += --debug
else
	MACROS += -DNDEBUG
	CFLAGS += -O3
endif

ifneq ($(file < $(MACROS_FILE)),$(MACROS))
$(shell mkdir --parents '$(BUILD_DIR)')
$(file > $(MACROS_FILE),$(MACROS))
endif

CFLAGS += --all-warnings -Werror $(MACROS) --include-directory=$(INCLUDE_DIR) \
	$(shell pkg-config --cflags $(KERNEL_LIBS))
LDFLAGS = $(shell pkg-config --libs $(KERNEL_LIBS))

#######################################
# Target variables
#######################################

CLANG_COMPILE_COMMANDS = compile_commands.json
EXEC = network-status

#######################################
# Targets
#######################################

.PHONY : clean clear

default : $(EXEC) | $(CLANG_COMPILE_COMMANDS)

$(EXEC) : $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(wildcard $(SRC_DIR)/*.c))
	$(CC) --output=$@ $^ $(LDFLAGS)

# Prerequisites defined in $(BUILD_DIR)/%.d, included below
$(BUILD_DIR)/%.o : $(MACROS_FILE) | $(BUILD_DIR)
	$(CC) $(CFLAGS) --compile --output=$@ $(SRC_DIR)/$(*F).c

-include $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.d,$(wildcard $(SRC_DIR)/*.c))
$(BUILD_DIR)/%.d : $(SRC_DIR)/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) --user-dependencies -MF $@ -MT $(BUILD_DIR)/$(*F).o $<

$(CLANG_COMPILE_COMMANDS) :
	bear -- $(MAKE) $(EXEC) $(BEAR_ARGS)

$(MACROS_FILE) : | $(BUILD_DIR)
	true

$(BUILD_DIR) :
	mkdir --parents $(BUILD_DIR)

clean :
	$(RM) $(BUILD_DIR)/*.d $(BUILD_DIR)/*.o $(CLANG_COMPILE_COMMANDS)

clear : clean
	$(RM) --recursive $(BUILD_DIR) $(EXEC)

install : $(EXEC)
	install -D --mode 755 --target-directory $(PREFIX) $<
