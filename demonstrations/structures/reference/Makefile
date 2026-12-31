CC ?= cc
CFLAGS ?= -O2
PYTHON ?= python3
PKG_CONFIG ?= pkg-config
OUT ?= ../build/reference
compile = $(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic \
          $$($(PKG_CONFIG) --cflags mesh) -I"$(OUT)" public.c
libs = $(LDFLAGS) $$($(PKG_CONFIG) --libs mesh) -lm $(LDLIBS)

.PHONY: all prepare small large check flagship pipeline
all: check flagship pipeline

pipeline: prepare
	$(compile) pipeline.c $(libs) -o "$(OUT)/pipeline"
	"$(OUT)/pipeline"

prepare:
	$(PKG_CONFIG) --atleast-version=1.0 mesh
	mkdir -p "$(OUT)"

small: prepare
	$(compile) corrections.c mechanics.c studies.c campaign.c sensitivity.c $(libs) -o "$(OUT)/check"

check: small
	"$(OUT)/check"

large: prepare
	$(PYTHON) -B bridge.py "$(OUT)"
	$(compile) bridge.c $(libs) -o "$(OUT)/bridge"

flagship: large
	"$(OUT)/bridge" "$(OUT)/expected.txt"
