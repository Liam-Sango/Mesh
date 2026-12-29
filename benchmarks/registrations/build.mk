# Separate executables preserve the oracle programs' static data and assertions.
PIN_DIR := $(BUILD_DIR)/benchmarks
PIN_SOURCES := $(shell cat benchmarks/registrations/sources.list) $(wildcard benchmarks/registrations/*_grid.c) benchmarks/registrations/counts.c benchmarks/registrations/fields.c
PIN_NAMES := $(basename $(notdir $(PIN_SOURCES)))
PIN_PROGRAMS := $(addprefix $(PIN_DIR)/mesh_pin_,$(PIN_NAMES))
PIN_PROBE := $(OBJ_DIR)/benchmarks/registrations/probe.o
PIN_SUPPORT := $(PIN_PROBE) $(OBJ_DIR)/benchmarks/harness/timing.o
PIN_GENERATED := $(PIN_DIR)/mesh_registry_examples.c
PIN_OBJECTS := $(addprefix $(OBJ_DIR)/pin-fixtures/,$(addsuffix .o,$(PIN_NAMES)))
PIN_FILES := $(PIN_OBJECTS) $(PIN_OBJECTS:.o=.d) $(PIN_PROGRAMS) $(PIN_PROBE) $(PIN_GENERATED) $(PIN_PROBE:.o=.d)
$(PIN_PROBE): CPPFLAGS += -Iinclude/internal -Ibenchmarks
$(PIN_GENERATED): tools/mesh_registry_docs.py tools/mesh_request_schemas.py tools/specialists.json tools/mesh_inventory.py $(wildcard include/mesh/formats/*.h)
	@mkdir -p $(@D)
	python3 tools/mesh_registry_docs.py --examples-c $@
$(OBJ_DIR)/pin-fixtures/corpus.o: CPPFLAGS += -DMESH_REFERENCE_RECEIPTS
$(OBJ_DIR)/pin-fixtures/corpus.o: $(PIN_GENERATED)

define pin_fixture
$(OBJ_DIR)/pin-fixtures/$(basename $(notdir $(1))).o: $(1) benchmarks/registrations/probe.h $(if $(filter benchmarks/registrations/%,$(1)),benchmarks/registrations/lifecycle.h)
	@mkdir -p $$(@D)
	$$(CC) $$(CPPFLAGS) -Iinclude -Ibenchmarks -I$$(PIN_DIR) $$(CFLAGS) -UNDEBUG $$(FPFLAGS) -include benchmarks/registrations/probe.h $(if $(filter benchmarks/registrations/%,$(1)),-include benchmarks/registrations/lifecycle.h) -MMD -MP -c $(1) -o $$@
endef
$(foreach src,$(PIN_SOURCES),$(eval $(call pin_fixture,$(src))))
$(PIN_PROGRAMS): $(PIN_DIR)/mesh_pin_%: $(OBJ_DIR)/pin-fixtures/%.o $(PIN_SUPPORT) $(LIBRARY)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS) -lm
-include $(PIN_OBJECTS:.o=.d) $(PIN_PROBE:.o=.d)

.PHONY: benchmark-pin-build benchmark-registrations
benchmark-pin-build: $(PIN_PROGRAMS)
	@echo static > "$(PIN_DIR)/mesh_pin_link.txt"
PIN_FILES += $(PIN_DIR)/mesh_pin_link.txt
benchmark-registrations: benchmark-pin-build
	MESH_BENCH_BUILD="$(CC) $(CFLAGS) $(FPFLAGS)" python3 benchmarks/run.py --binary "$(BENCHMARK)" --registrations $(if $(TIMING_PROFILE),--timing-profile "$(TIMING_PROFILE)") $(BENCH_FILTERS) $(BENCH_FLAGS) $(BENCH_CAPS) $(if $(TIME_CAP_NS),--time-cap-ns "$(TIME_CAP_NS)")

.PHONY: benchmark-registration-test benchmark-registration-regression
benchmark-registration-test: benchmark-pin-build benchmark-reliability-test
	python3 tests/integration/registration_benchmark_test.py "$(PIN_DIR)"

benchmark-registration-regression:
	python3 benchmarks/registrations/compare_pins.py --baseline $(BASELINE) --candidate $(CANDIDATE) $(if $(JSON),--json "$(JSON)")

# Run complete captures sequentially. A new output directory prevents a
# failed run from leaving a mixture of old and new policy reports.
AUDIT_DIR ?= $(BUILD_DIR)/audit
.PHONY: benchmark-audit
benchmark-audit: benchmark-pin-build $(BENCHMARK) $(REGISTRY_DUMP)
	@mkdir "$(AUDIT_DIR)"
	MESH_BENCH_BUILD="$(CC) $(CFLAGS) $(FPFLAGS)" python3 benchmarks/run.py --binary "$(BENCHMARK)" --full --json "$(AUDIT_DIR)/full.json"
	MESH_BENCH_BUILD="$(CC) $(CFLAGS) $(FPFLAGS)" python3 benchmarks/run.py --binary "$(BENCHMARK)" --registrations --json "$(AUDIT_DIR)/v1.json"
	python3 benchmarks/inventory/catalogue.py --registry-dump "$(REGISTRY_DUMP)" --report "$(AUDIT_DIR)/full.json" --registration-report "$(AUDIT_DIR)/v1.json"
	MESH_BENCH_BUILD="$(CC) $(CFLAGS) $(FPFLAGS)" python3 benchmarks/registrations/lifecycle.py "$(PIN_DIR)" --json "$(AUDIT_DIR)/life.json"
	@set -e; for policy in guaranteed incremental; do \
		MESH_BENCH_BUILD="$(CC) $(CFLAGS) $(FPFLAGS)" python3 benchmarks/run.py --binary "$(BENCHMARK)" --registrations --work-policy "$$policy" --json "$(AUDIT_DIR)/$$policy.json"; \
	done
	@set -e; for model in v1 guaranteed incremental; do \
		python3 benchmarks/registrations/resources.py "$(AUDIT_DIR)/$$model.json" --require-fit --require-complete --json "$(AUDIT_DIR)/$$model-resources.json"; \
	done
	python3 benchmarks/registrations/work_contracts.py --evidence "$(AUDIT_DIR)" > "$(AUDIT_DIR)/contracts.tmp"
	mv "$(AUDIT_DIR)/contracts.tmp" "$(AUDIT_DIR)/contracts.json"

# Timing controls have no Mesh dependency and never enter the installed library.
BR_CONTROL := $(PIN_DIR)/mesh_benchmark_controls
BR_CONTROL_OBJ := $(OBJ_DIR)/benchmarks/registrations/control_workload.o
PIN_FILES += $(BR_CONTROL) $(BR_CONTROL_OBJ) $(BR_CONTROL_OBJ:.o=.d)
-include $(BR_CONTROL_OBJ:.o=.d)
$(BR_CONTROL): $(BR_CONTROL_OBJ) $(OBJ_DIR)/benchmarks/harness/timing.o
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS) -lm

# One persistent native process for every paired physical control look.
BR_PAIRED := $(PIN_DIR)/mesh_benchmark_paired_control
BR_PAIRED_OBJ := $(OBJ_DIR)/benchmarks/registrations/paired_control.o
PIN_FILES += $(BR_PAIRED) $(BR_PAIRED_OBJ) $(BR_PAIRED_OBJ:.o=.d)
-include $(BR_PAIRED_OBJ:.o=.d)
$(BR_PAIRED): $(BR_PAIRED_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS) -lm

# Controlled SMT experiments are opt-in and never part of the library.
BR_LOAD := $(PIN_DIR)/mesh_benchmark_interference
BR_LOAD_OBJ := $(OBJ_DIR)/benchmarks/registrations/interference_workload.o
PIN_FILES += $(BR_LOAD) $(BR_LOAD_OBJ) $(BR_LOAD_OBJ:.o=.d)
-include $(BR_LOAD_OBJ:.o=.d)
$(BR_LOAD): $(BR_LOAD_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS) -lm

.PHONY: benchmark-interference
benchmark-interference: $(BR_LOAD)
	python3 benchmarks/registrations/interference.py --binary "$<" --profile "$(or $(PROFILE),smoke)" --json "$(or $(JSON),$(BUILD_DIR)/interference.json)"

.PHONY: benchmark-controls benchmark-reliability-test benchmark-qualify
benchmark-controls: $(BR_CONTROL)
	python3 benchmarks/registrations/controls.py --binary "$<" --json "$(if $(JSON),$(JSON),$(BUILD_DIR)/controls.json)"

BR_NATIVE_CHECK := $(if $(filter Linux,$(shell uname -s)),$(BR_PAIRED))
benchmark-reliability-test: $(BR_CONTROL) $(BR_NATIVE_CHECK)
	python3 tests/integration/benchmark_physical_test.py
ifneq ($(BR_NATIVE_CHECK),)
	python3 tests/integration/benchmark_physical_native_test.py "$(BR_NATIVE_CHECK)"
endif
	python3 tests/integration/benchmark_control_campaign_test.py
	python3 tests/integration/benchmark_recovery_test.py
	python3 tests/integration/benchmark_interference_test.py
	python3 tests/integration/benchmark_inference_test.py
	python3 tests/integration/benchmark_isolation_test.py
	python3 tests/integration/benchmark_qualification_test.py "$(BR_CONTROL)"

benchmark-qualify: benchmark-pin-build $(BENCHMARK) $(BR_PAIRED)
	@test -n "$(BASELINE)" && test -n "$(EVIDENCE)" || { echo "Set BASELINE to a mesh_benchmark path and EVIDENCE to a new directory"; exit 2; }
	python3 benchmarks/registrations/qualification.py --baseline "$(BASELINE)" --candidate "$(BENCHMARK)" --build "$(CC) $(CFLAGS) $(FPFLAGS)" --output "$(EVIDENCE)" \
	    $(if $(REVIEWS),--reviews "$(REVIEWS)") $(if $(filter 1,$(CONTROLS_ONLY)),--controls-only) \
	    $(if $(filter 1,$(RESUME)),--resume) $(if $(GROUP_SIZE),--group-size "$(GROUP_SIZE)") $(if $(SECONDS_LIMIT),--seconds "$(SECONDS_LIMIT)") $(if $(PLAN),--plan "$(PLAN)") $(if $(OPERATION),--operation "$(OPERATION)")

# Compare grouped replays with an existing full audit, outside qualification.
.PHONY: benchmark-group-audit
benchmark-group-audit: benchmark-pin-build $(BENCHMARK)
	python3 tests/integration/benchmark_group_audit.py "$(BENCHMARK)" "$(AUDIT_DIR)" $(if $(GROUP_SIZE),--group-size "$(GROUP_SIZE)")
