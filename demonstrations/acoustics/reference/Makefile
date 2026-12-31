# Install Mesh first and point PKG_CONFIG_PATH at the installed mesh.pc.
CC ?= cc
CFLAGS ?= -O2
PKG_CONFIG ?= pkg-config
OUT ?= ../build/reference

.PHONY: check legacy physical flagship
check: legacy physical experiment

legacy:
	$(PKG_CONFIG) --atleast-version=1.0 mesh
	mkdir -p "$(OUT)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic \
	    $$($(PKG_CONFIG) --cflags mesh) check.c dense.c $(LDFLAGS) \
	    $$($(PKG_CONFIG) --libs mesh) $(LDLIBS) -o "$(OUT)/check"
	"$(OUT)/check"

physical flagship:
	$(PKG_CONFIG) --atleast-version=1.0 mesh
	mkdir -p "$(OUT)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic \
	    $(if $(filter flagship,$@),-DAC_FLAGSHIP) \
	    $$($(PKG_CONFIG) --cflags mesh) array.c strip.c $(LDFLAGS) \
	    $$($(PKG_CONFIG) --libs mesh) $(LDLIBS) -o "$(OUT)/$@"
	"$(OUT)/$@"

.PHONY: experiment
experiment:
	$(PKG_CONFIG) --atleast-version=1.0 mesh
	mkdir -p "$(OUT)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic \
	    $$($(PKG_CONFIG) --cflags mesh) experiment.c first_order.c spectrum.c preview.c strip.c $(LDFLAGS) \
	    $$($(PKG_CONFIG) --libs mesh) $(LDLIBS) -o "$(OUT)/experiment"
	"$(OUT)/experiment"
