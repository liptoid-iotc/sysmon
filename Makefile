# Makefile for sysmon — deep GTK3 system monitor (Carbon dark theme)

CC      ?= gcc
PKGCFG  := pkg-config
GTK_PKG := gtk+-3.0

CFLAGS  += -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter $(shell $(PKGCFG) --cflags $(GTK_PKG))
LDFLAGS += $(shell $(PKGCFG) --libs $(GTK_PKG)) -lm

SRC_DIR := src
OBJ_DIR := build
BIN     := sysmon

SRCS := $(wildcard $(SRC_DIR)/*.c)
OBJS := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(SRCS))

PREFIX      ?= /usr/local
INSTALL_BIN := $(PREFIX)/bin
INSTALL_SHARE := $(PREFIX)/share/sysmon

.PHONY: all clean run install uninstall check-deps

all: check-deps $(BIN) theme.css

check-deps:
	@$(PKGCFG) --exists $(GTK_PKG) || (echo "Error: GTK3 development headers not found. Install with: sudo apt install libgtk-3-dev" && exit 1)

$(BIN): $(OBJS)
	$(CC) $(OBJS) -o $@ $(LDFLAGS)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

# keep a copy of the theme next to the binary so it's found at runtime
# regardless of the current working directory
theme.css: $(SRC_DIR)/theme.css
	cp $(SRC_DIR)/theme.css theme.css

run: all
	./$(BIN)

install: all
	install -d $(INSTALL_BIN) $(INSTALL_SHARE)
	install -m 755 $(BIN) $(INSTALL_BIN)/$(BIN)
	install -m 644 $(SRC_DIR)/theme.css $(INSTALL_SHARE)/theme.css

uninstall:
	rm -f $(INSTALL_BIN)/$(BIN)
	rm -f $(INSTALL_SHARE)/theme.css

clean:
	rm -rf $(OBJ_DIR) $(BIN) theme.css
