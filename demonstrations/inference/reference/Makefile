CC ?= cc
CFLAGS ?= -O2
PKG_CONFIG ?= pkg-config
OUT ?= ../build/reference

check: CASES = feeders.c controls.c
operations: CASES = -DINFERENCE_OPERATIONS investigation.c recovery.c
migration: CASES = -DINFERENCE_MIGRATION migration.c
.PHONY: check operations migration
check operations migration:
	$(PKG_CONFIG) --atleast-version=1.0 mesh
	mkdir -p "$(OUT)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic \
	    $$($(PKG_CONFIG) --cflags mesh) public.c $(CASES) $(LDFLAGS) \
	    $$($(PKG_CONFIG) --libs mesh) $(LDLIBS) -o "$(OUT)/$@"
	"$(OUT)/$@"
