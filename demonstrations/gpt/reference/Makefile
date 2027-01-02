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
$(OUT)/practice: $(study) session.h practice.h numeric.h core.h tiles.h refine.h | $(OUT)
	$(compile) $$($(PKG_CONFIG) --cflags libcrypto) $(study) $(libs) \
	    $$($(PKG_CONFIG) --libs libcrypto) -o "$@"
practice shakespeare: $(OUT)/practice
	@set -eu; tmp=$$(mktemp -d); trap 'rm -f "$$tmp/weights"; rmdir "$$tmp"' EXIT; \
	if [ "$@" = practice ]; then \
	    "$<" pairs "$(SCENE)"; "$<" batch "$(SCENE)" "$$tmp/weights"; \
	else "$<" batch "$(SCENE)" "$$tmp/weights" "$(SHAKESPEARE)"; fi; \
	"$<" restore "$$tmp/weights"

# Combined round trip. Only the long trainer and its parity test use LP64 CBLAS.
# Set BLAS=-lopenblas when linking a development install.
BLAS ?= -l:libblas.so.3
rflags = $(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic -Werror \
         -ffp-contract=off $$($(PKG_CONFIG) --cflags libcrypto)
rlibs = $(LDFLAGS) $$($(PKG_CONFIG) --libs libcrypto) -lm $(LDLIBS)
rbase = numeric.c roundtrip/images.c
rheaders = numeric.h session.h $(wildcard roundtrip/*.h)
reader = $(rbase) sampling.c ensemble.c roundtrip/experiment.c roundtrip/mass.c
scheduled = public.c tiles.c refine.c feed.c
rmesh = $$($(PKG_CONFIG) --cflags mesh) -ffunction-sections -fdata-sections
meshlibs = -Wl,--gc-sections $$($(PKG_CONFIG) --libs mesh)
rtrace = -DGPT_ROUNDTRIP -DGPT_EXTENDED_MASS
$(OUT)/train: numeric.c snapshots.c roundtrip/images.c roundtrip/mass.c roundtrip/decoder.c roundtrip/train.c $(rheaders)
	mkdir -p "$(OUT)"
	$(rflags) $(filter %.c,$^) $(BLAS) $(rlibs) -o "$@"
$(OUT)/convert: $(rbase) roundtrip/convert.c $(rheaders)
	mkdir -p "$(OUT)"
	$(rflags) $(filter %.c,$^) $(rlibs) -o "$@"
$(OUT)/ordinary: $(reader) roundtrip/expanded.c $(rheaders)
	mkdir -p "$(OUT)"
	$(rflags) $(rtrace) -DGPT_CONVENTIONAL $(filter %.c,$^) $(rlibs) -o "$@"
$(OUT)/mesh: $(reader) $(scheduled) $(rheaders) practice.h core.h tiles.h refine.h | $(OUT)
	$(rflags) $(rtrace) $(rmesh) $(filter %.c,$^) $(meshlibs) $(rlibs) -o "$@"
$(OUT)/image-check: $(rbase) snapshots.c public.c ../tests/combined_images.c $(rheaders) core.h practice.h | $(OUT)
	$(rflags) $(rmesh) $(filter %.c,$^) $(meshlibs) $(rlibs) -o "$@"
$(OUT)/train-check: $(rbase) roundtrip/decoder.c roundtrip/mass.c ensemble.c $(scheduled) \
                    ../tests/combined_train.c $(rheaders) practice.h core.h tiles.h refine.h | $(OUT)
	$(rflags) -DGPT_EXTENDED_MASS $(rmesh) $(filter %.c,$^) $(meshlibs) $(BLAS) $(rlibs) -o "$@"

CHECKPOINT ?= ../datasets/shakespeare.cpu
.PHONY: roundtrip-build
roundtrip-build: $(OUT)/train $(OUT)/ordinary $(OUT)/convert $(OUT)/mesh $(OUT)/image-check $(OUT)/train-check $(OUT)/mass-check $(OUT)/repeat-check
$(OUT)/mass-check: numeric.c roundtrip/mass.c ../tests/combined_mass.c numeric.h roundtrip/mass.h | $(OUT)
	$(rflags) $(filter %.c,$^) -lm -o "$@"
$(OUT)/repeat-check: $(reader) $(scheduled) ../tests/combined_repeat.c $(rheaders) practice.h core.h tiles.h refine.h | $(OUT)
	$(rflags) $(rtrace) $(rmesh) $(filter %.c,$^) -Wl,--wrap=tile_planned $(meshlibs) $(rlibs) -o "$@"

.PHONY: roundtrip-tests roundtrip-quick roundtrip-replay roundtrip
roundtrip-tests: roundtrip-build
	"$(OUT)/mass-check"
	python3 -B ../tests/combined_expanded.py
	python3 -B ../tests/combined_images.py "$(OUT)" "$(CHECKPOINT)"
roundtrip-quick: roundtrip-build
	python3 -Bu ../tests/combined_replay.py "$(OUT)" "$(CHECKPOINT)" --compare-checkout
roundtrip-replay: roundtrip-build
	OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 "$(OUT)/train-check" "$(CHECKPOINT)" "$(SHAKESPEARE)"
	python3 -Bu ../tests/combined_replay.py "$(OUT)" "$(CHECKPOINT)" --corpus "$(SHAKESPEARE)" --compare-checkout
roundtrip: roundtrip-build
	OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 "$(OUT)/train" "$(SHAKESPEARE)" "$(OUT)/trained.cpu" "$(OUT)/state"
	python3 -Bu ../tests/combined_replay.py "$(OUT)" "$(OUT)/trained.cpu" --corpus "$(SHAKESPEARE)"

.PHONY: roundtrip-state
roundtrip-state: $(OUT)/train
	OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 python3 -B ../tests/combined_training.py \
	    "$(OUT)" "$(SHAKESPEARE)" ../datasets/roundtrip/trained.state "$(CHECKPOINT)" \
	    ../specification/evidence/roundtrip/training.txt
