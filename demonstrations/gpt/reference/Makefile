CC ?= cc
CFLAGS ?= -O2
OUT ?= ../build/reference
PKG_CONFIG ?= pkg-config
CORPUS ?= ../datasets/guide.txt
compile = $(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic -Werror \
          -ffp-contract=off $$($(PKG_CONFIG) --cflags mesh)
libs = $(LDFLAGS) $$($(PKG_CONFIG) --libs mesh) -lm $(LDLIBS)
net = model.c head.c feed.c public.c run.c checks.c

.PHONY: all check pilot routes scales compile
all: check scales routes pilot control practical
.PHONY: practical
practical: $(OUT)/network
	"$<" practical "$(CORPUS)"
.PHONY: control
control: $(OUT)/network
	"$<" control "$(CORPUS)"
compile: $(OUT)/network $(OUT)/operators $(OUT)/routes
$(OUT):
	$(PKG_CONFIG) --atleast-version=1.0 mesh
	mkdir -p "$@"
$(OUT)/network: $(net) core.h | $(OUT)
	$(compile) $(net) $(libs) -o "$@"
$(OUT)/operators: operators.c public.c core.h | $(OUT)
	$(compile) operators.c public.c $(libs) -o "$@"
$(OUT)/routes: $(wildcard routes*.c) $(wildcard routes*.h) | $(OUT)
	$(compile) routes*.c $(libs) -o "$@"
check: $(OUT)/network
	"$<" check "$(CORPUS)"
pilot: $(OUT)/network
	"$<" pilot "$(CORPUS)"
scales: $(OUT)/operators
	"$<"
routes: $(OUT)/routes
	"$<"
