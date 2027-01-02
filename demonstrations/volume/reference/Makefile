# Install Mesh first and point PKG_CONFIG_PATH at the installed mesh.pc.
CC ?= cc
CFLAGS ?= -O2
PKG_CONFIG ?= pkg-config
OUT ?= ../build/reference

.PHONY: check
check:
	$(PKG_CONFIG) --atleast-version=1.0 mesh
	mkdir -p "$(OUT)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic \
	    $$($(PKG_CONFIG) --cflags mesh) check.c dense.c physical.c exact.c $(LDFLAGS) \
	    $$($(PKG_CONFIG) --libs mesh) $(LDLIBS) -lm -o "$(OUT)/check"
	"$(OUT)/check"
