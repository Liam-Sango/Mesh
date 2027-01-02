CC ?= cc
CFLAGS ?= -O2
PKG_CONFIG ?= pkg-config
OUT ?= ../build/reference
flags = $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic -Werror -ffp-contract=off
compile = $(CC) $(flags) $$($(PKG_CONFIG) --cflags mesh)
libs = $(LDFLAGS) $$($(PKG_CONFIG) --libs mesh) -lm $(LDLIBS)
cases = records joins scenarios routes flagship

.PHONY: all compile $(cases)
all: $(cases)
compile: $(addprefix $(OUT)/,$(cases))
$(OUT):
	$(PKG_CONFIG) --atleast-version=1.0 mesh
	mkdir -p "$@"
$(OUT)/scenarios: scenarios.c | $(OUT)
	$(compile) $< $(libs) -o "$@"
$(OUT)/%: %.c support.c support.h | $(OUT)
	$(compile) $< support.c $(libs) -o "$@"
$(cases): %: $(OUT)/%
	"$<" $(if $(filter records,$@),../datasets/sales.csv ../datasets/activity.csv)
