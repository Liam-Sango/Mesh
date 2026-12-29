# Run from a copy of this directory against a Make-installed static library.
PREFIX ?= /usr/local
BUILD_DIR ?= build
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic
LIBRARY ?= $(PREFIX)/lib/libmesh.a
# A quoted PREFIX can contain spaces. Make also needs them escaped when
# parsing the archive prerequisite, before it invokes the compiler.
empty :=
space := $(empty) $(empty)
ARCHIVE := $(subst $(space),\ ,$(LIBRARY))
CLIENTS := $(shell cut -f1 catalogue.tsv | grep '^[a-z]')
ifeq ($(strip $(CLIENTS)),)
$(error Missing or empty catalogue.tsv)
endif
PROGRAMS := $(addprefix $(BUILD_DIR)/,$(CLIENTS:.c=))

.PHONY: all check
all: $(PROGRAMS)
check: all
	@set -e; for program in $(PROGRAMS); do "$$program"; done

$(BUILD_DIR)/integration/application: integration/vector_adapter.c integration/vector_adapter.h
ifneq ($(OS),Windows_NT)
$(BUILD_DIR)/integration/workers: THREADFLAGS = -pthread
endif
$(PROGRAMS): $(BUILD_DIR)/%: %.c common/example.h $(ARCHIVE)
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -I"$(PREFIX)/include" $(CFLAGS) $(THREADFLAGS) $(filter %.c,$^) $(LDFLAGS) "$(LIBRARY)" $(LDLIBS) -lm -o "$@"
