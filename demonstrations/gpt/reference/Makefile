CC ?= cc
CFLAGS ?= -O2
OUT ?= ../build/reference
PKG_CONFIG ?= pkg-config
CORPUS ?= ../datasets/guide.txt
compile = $(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic -Werror \
          -ffp-contract=off $$($(PKG_CONFIG) --cflags mesh)
libs = $(LDFLAGS) $$($(PKG_CONFIG) --libs mesh) -lm $(LDLIBS)
net = numeric.c model.c head.c feed.c public.c sampling.c run.c checks.c oracle.c inspect.c continuation.c tiles.c schedule.c schedule_check.c

.PHONY: all check pilot routes scales compile
all: check scales routes pilot control practical statistics generate schedules
.PHONY: practical
practical: $(OUT)/network
	"$<" practical "$(CORPUS)"
.PHONY: control
control: $(OUT)/network
	"$<" control "$(CORPUS)"
compile: $(OUT)/network $(OUT)/operators $(OUT)/routes $(OUT)/summary
$(OUT):
	$(PKG_CONFIG) --atleast-version=1.0 mesh
	mkdir -p "$@"
$(OUT)/network: $(net) numeric.h core.h tiles.h | $(OUT)
	$(compile) $(net) $(libs) -o "$@"
$(OUT)/operators: operators.c public.c numeric.h core.h | $(OUT)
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
.PHONY: statistics
EVIDENCE ?= ../specification/evidence
$(OUT)/summary: summary.c numeric.h core.h | $(OUT)
	$(compile) summary.c $(libs) -o "$@"
statistics: $(OUT)/summary
	"$<" "$(EVIDENCE)/pilot.txt" "$(EVIDENCE)/practical.txt" "$(EVIDENCE)/control.txt"
.PHONY: generate
generate: $(OUT)/network
	"$<" generate "$(CORPUS)"
.PHONY: schedules
schedules: $(OUT)/network
	"$<" schedules "$(CORPUS)"

# The practice reference adds a digest provider for its two image types.
study = numeric.c model.c sampling.c head.c feed.c public.c tiles.c schedule.c refine.c \
        ensemble.c snapshots.c trajectory.c interventions.c practice.c
SCENE ?= ../datasets/scene.txt
SHAKESPEARE ?= ../build/shakespeare.txt
.PHONY: practice shakespeare
$(OUT)/practice: $(study) practice.h numeric.h core.h tiles.h refine.h | $(OUT)
	$(compile) $$($(PKG_CONFIG) --cflags libcrypto) $(study) $(libs) \
	    $$($(PKG_CONFIG) --libs libcrypto) -o "$@"
practice shakespeare: $(OUT)/practice
	@set -eu; tmp=$$(mktemp -d); trap 'rm -f "$$tmp/weights"; rmdir "$$tmp"' EXIT; \
	if [ "$@" = practice ]; then \
	    "$<" pairs "$(SCENE)"; "$<" batch "$(SCENE)" "$$tmp/weights"; \
	else "$<" batch "$(SCENE)" "$$tmp/weights" "$(SHAKESPEARE)"; fi; \
	"$<" restore "$$tmp/weights"

# G5-R fixed decoder, LP64 CBLAS and SHA-256. No Mesh dependency on the
# conventional side. Set BLAS=-lopenblas when linking a development install.
BLAS ?= -l:libblas.so.3
rbase = numeric.c sampling.c roundtrip/decoder.c roundtrip/images.c
rflags = $(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic -Werror \
         -ffp-contract=off $$($(PKG_CONFIG) --cflags libcrypto)
rlibs = $(LDFLAGS) $(BLAS) $$($(PKG_CONFIG) --libs libcrypto) -lm $(LDLIBS)
$(OUT)/train: $(rbase) roundtrip/train.c roundtrip/roundtrip.h numeric.h
	mkdir -p "$(OUT)"
	$(rflags) $(rbase) roundtrip/train.c $(rlibs) -o "$@"
rtest = $(rbase) roundtrip/panels.c roundtrip/experiment.c
rheaders = numeric.h roundtrip/roundtrip.h roundtrip/panels.h
$(OUT)/convert: numeric.c roundtrip/images.c roundtrip/convert.c $(rheaders)
	mkdir -p "$(OUT)"
	$(rflags) $(filter %.c,$^) $(rlibs) -o "$@"
$(OUT)/ordinary: $(rtest) roundtrip/ordinary.c $(rheaders)
	mkdir -p "$(OUT)"
	$(rflags) $(filter %.c,$^) $(rlibs) -o "$@"
$(OUT)/structured: $(rtest) roundtrip/structured.c public.c core.h $(rheaders) | $(OUT)
	$(rflags) $$($(PKG_CONFIG) --cflags mesh) $(filter %.c,$^) \
	    $$($(PKG_CONFIG) --libs mesh) $(rlibs) -o "$@"
$(OUT)/changes: $(rbase) roundtrip/changes.c $(rheaders)
	mkdir -p "$(OUT)"
	$(rflags) $(filter %.c,$^) $(rlibs) -o "$@"
.PHONY: roundtrip-build
roundtrip-build: $(OUT)/train $(OUT)/ordinary $(OUT)/convert $(OUT)/structured $(OUT)/changes
CHECKPOINT ?= ../datasets/shakespeare.dense
.PHONY: roundtrip roundtrip-quick roundtrip-replay
roundtrip-quick: roundtrip-build
	sh roundtrip/compare.sh "$(OUT)" "$(CHECKPOINT)" "$(OUT)/quick"
roundtrip-replay: roundtrip-build
	sh roundtrip/compare.sh "$(OUT)" "$(CHECKPOINT)" "$(OUT)/replay" "$(SHAKESPEARE)"
roundtrip: roundtrip-build
	OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 "$(OUT)/train" "$(SHAKESPEARE)" "$(OUT)/trained.dense"
	sh roundtrip/compare.sh "$(OUT)" "$(OUT)/trained.dense" "$(OUT)/full" "$(SHAKESPEARE)"
