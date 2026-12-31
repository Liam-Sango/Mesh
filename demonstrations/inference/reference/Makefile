CC ?= cc
CFLAGS ?= -O2
PKG_CONFIG ?= pkg-config
OUT ?= ../build/reference

.PHONY: check
check:
	$(PKG_CONFIG) --atleast-version=1.0 mesh
	mkdir -p "$(OUT)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic \
	    $$($(PKG_CONFIG) --cflags mesh) public.c feeders.c controls.c $(LDFLAGS) \
	    $$($(PKG_CONFIG) --libs mesh) $(LDLIBS) -o "$(OUT)/check"
	"$(OUT)/check"
