CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic
FPFLAGS ?= -fno-fast-math -ffp-contract=off -frounding-math
# Keep generated files separate from CMake and local release packages.
BUILD_DIR ?= build/make
OBJ_DIR := $(BUILD_DIR)/obj
LIB_DIR := $(BUILD_DIR)/lib
PREFIX ?= /usr/local
INSTALL ?= install
DOC_INSTALL_DIR ?= $(PREFIX)/share/doc/Mesh
EXAMPLE_INSTALL_DIR ?= $(DOC_INSTALL_DIR)/examples

# Shared with CMake. Private headers are visible only to library sources.
LIB_SOURCES := $(shell cat cmake/library.sources)
ifeq ($(strip $(LIB_SOURCES)),)
$(error Missing or empty cmake/library.sources)
endif
LIB_OBJECTS := $(LIB_SOURCES:src/%.c=$(OBJ_DIR)/%.o)
TEST_SOURCES := $(wildcard tests/*/*_test.c)
TEST_NAMES := $(TEST_SOURCES:tests/%.c=%)
TEST_PROGRAMS := $(addprefix $(BUILD_DIR)/tests/,$(TEST_NAMES))
ABI_OBJECT := $(OBJ_DIR)/tests/compatibility/public_abi_baseline.o
TEST_OBJECTS := $(TEST_PROGRAMS:$(BUILD_DIR)/tests/%=$(OBJ_DIR)/tests/%.o)
EXAMPLE_SOURCES := $(shell cut -f1 examples/catalogue.tsv | grep '^[a-z]')
ifeq ($(strip $(EXAMPLE_SOURCES)),)
$(error Missing or empty examples/catalogue.tsv)
endif
EXAMPLE_NAMES := $(EXAMPLE_SOURCES:.c=)
EXAMPLES := $(addprefix $(BUILD_DIR)/examples/,$(EXAMPLE_NAMES))
EXAMPLE_OBJECTS := $(EXAMPLES:$(BUILD_DIR)/examples/%=$(OBJ_DIR)/examples/%.o) $(OBJ_DIR)/examples/integration/vector_adapter.o
BENCHMARK_SOURCES := benchmarks/suite.c benchmarks/workloads.c $(wildcard benchmarks/harness/*.c benchmarks/workflows/*.c benchmarks/stress/*.c)
BENCHMARK_OBJECTS := $(BENCHMARK_SOURCES:%.c=$(OBJ_DIR)/%.o)
BENCHMARK := $(BUILD_DIR)/benchmarks/mesh_benchmark
REGISTRY_DUMP := $(BUILD_DIR)/tools/mesh_registry_dump
ROUTE_DUMP := $(BUILD_DIR)/tools/mesh_route_dump
DEP_FILES := $(ABI_OBJECT:.o=.d) $(LIB_OBJECTS:.o=.d) $(TEST_OBJECTS:.o=.d) $(EXAMPLE_OBJECTS:.o=.d) $(BENCHMARK_OBJECTS:.o=.d) $(REGISTRY_DUMP).d $(ROUTE_DUMP).d
LIBRARY := $(LIB_DIR)/libmesh.a
PKG_CONFIG_FILE := $(LIB_DIR)/mesh.pc

# Check development commands before compiling. Library builds and installs
# remain usable on machines without Python.
PYTHON_GOALS := test test-quick test-specialist test-compatibility test-inputs test-full test-sanitize \
                test-optimized test-coverage corpus check-examples docs docs-check registry-docs route-index-check benchmark-%
ifneq ($(filter $(PYTHON_GOALS),$(MAKECMDGOALS)),)
ifneq ($(shell python3 -c 'import sys; print(int(sys.version_info >= (3, 10)))'),1)
$(error Mesh development tools require Python 3.10 or later on PATH as python3)
endif
endif

.PHONY: all test install benchmark registry-docs clean

.DELETE_ON_ERROR:

all: $(LIBRARY)

# Recreate the archive when files move so removed object members cannot linger.
$(LIBRARY): $(LIB_OBJECTS) cmake/library.sources
	@mkdir -p $(@D)
	$(RM) $@.tmp
	$(AR) rcs $@.tmp $(LIB_OBJECTS)
	mv $@.tmp $@

.PHONY: corpus
corpus: $(BUILD_DIR)/tests/corpus
	$< $(SPECIALIST)

$(BUILD_DIR)/tests/corpus: tests/harness/corpus.c $(wildcard tests/fixtures/*) $(LIBRARY) tools/mesh_registry_docs.py tools/specialists.json tools/mesh_request_schemas.py tools/mesh_inventory.py
	@mkdir -p $(@D)
	python3 tools/mesh_registry_docs.py --examples-c $(@D)/mesh_registry_examples.c
	$(CC) $(CPPFLAGS) -Iinclude -I$(@D) $(CFLAGS) $(FPFLAGS) $(LDFLAGS) -o $@ $< $(LIBRARY) $(LDLIBS) -lm

.PHONY: examples check-examples
examples: $(EXAMPLES)
check-examples: examples
	python3 tools/mesh_examples.py --check
	@set -e; for program in $(EXAMPLES); do "$$program"; done

test: corpus $(ABI_OBJECT) $(TEST_PROGRAMS) check-examples route-index-check $(REGISTRY_DUMP)
	python3 tools/mesh_test_inventory.py
	python3 tests/integration/version_metadata_test.py
	python3 tests/compatibility/public_compatibility_test.py $(REGISTRY_DUMP)
	python3 tests/integration/inventory_test.py
	python3 tests/integration/input_inventory_test.py
	python3 tests/integration/input_coverage_test.py
	python3 tests/integration/release_snapshot_test.py
	python3 tools/check_layout.py
	@set -e; for program in $(TEST_PROGRAMS); do "$$program"; done

# Focused runs build only the requested executables. Keep selection out of
# normal library builds so consumers do not acquire a Python dependency.
TEST_SUITES := unit specialists integration regression resources properties composition fuzz stress
.PHONY: test-specialist test-quick test-inputs test-full test-sanitize test-optimized test-coverage test-compatibility $(addprefix test-,$(TEST_SUITES))
ifneq ($(filter test-specialist,$(MAKECMDGOALS)),)
SELECTED := $(shell python3 tools/mesh_test_inventory.py --select "$(SPECIALIST)")
ifeq ($(strip $(SELECTED)),)
$(error Provide a valid SPECIALIST such as S97)
endif
endif
test-specialist: corpus $(addprefix $(BUILD_DIR)/,$(SELECTED))
	@set -e; for program in $(filter-out corpus,$^); do echo "Running $$program"; "$$program"; done

$(foreach suite,$(TEST_SUITES),$(eval test-$(suite): $(filter $(BUILD_DIR)/tests/$(suite)/%,$(TEST_PROGRAMS))))
$(addprefix test-,$(TEST_SUITES)):
	@set -e; for program in $(filter $(BUILD_DIR)/tests/%,$^); do echo "Running $$program"; "$$program"; done

test-integration: test-composition
test-quick: corpus test-unit
test-compatibility: $(REGISTRY_DUMP) $(ABI_OBJECT)
	python3 tests/integration/version_metadata_test.py
	python3 tests/compatibility/public_compatibility_test.py $<

test-inputs test-full test-sanitize test-optimized test-coverage:
	python3 tools/run_test_profile.py $(@:test-%=%) "$(BUILD_DIR)/$(@:test-%=%)"

$(PKG_CONFIG_FILE): cmake/mesh.pc.in Makefile VERSION include/mesh/mesh.h
	@test "$$(cut -d- -f1 VERSION)" = "$$(awk '/^#define MESH_VERSION_STRING / {gsub(/"/, "", $$3); print $$3}' include/mesh/mesh.h)" || \
	    { echo "Mesh header and VERSION differ. Run python3 tools/mesh_version.py --write" >&2; exit 1; }
	@mkdir -p "$(@D)"
	sed -e 's|@mesh_pc_prefix@|../..|' -e 's|@mesh_pc_libdir@|lib|' \
	    -e 's|@mesh_pc_includedir@|include|' -e 's|@mesh_pc_libs@| -lm|' \
	    -e 's|@mesh_pc_cflags@||' \
	    -e 's|@mesh_pc_version@|$(firstword $(subst -, ,$(shell cat VERSION)))|' "$<" > "$@"

install: all $(PKG_CONFIG_FILE)
	$(INSTALL) -d "$(DESTDIR)$(PREFIX)/lib/pkgconfig" "$(DESTDIR)$(PREFIX)/include"
	$(INSTALL) -d "$(DESTDIR)$(EXAMPLE_INSTALL_DIR)"
	$(INSTALL) -d "$(DESTDIR)$(DOC_INSTALL_DIR)"
	$(INSTALL) -m 644 VERSION LICENSE "$(DESTDIR)$(DOC_INSTALL_DIR)/"
	$(INSTALL) -m 644 $(LIBRARY) "$(DESTDIR)$(PREFIX)/lib/libmesh.a"
	$(INSTALL) -m 644 "$(PKG_CONFIG_FILE)" "$(DESTDIR)$(PREFIX)/lib/pkgconfig/mesh.pc"
	cp -R include/mesh "$(DESTDIR)$(PREFIX)/include/"
	@set -e; for file in $(EXAMPLE_SOURCES) integration/vector_adapter.c integration/vector_adapter.h common/example.h README.md catalogue.tsv CMakeLists.txt Makefile; do \
	    $(INSTALL) -d "$(DESTDIR)$(EXAMPLE_INSTALL_DIR)/$$(dirname "$$file")"; \
	    $(INSTALL) -m 644 "examples/$$file" "$(DESTDIR)$(EXAMPLE_INSTALL_DIR)/$$file"; \
	done

benchmark: $(BENCHMARK)

BENCH_MODES := quick full capacity scaling workflows reuse stress numerical
BENCH_TARGETS := $(addprefix benchmark-,$(BENCH_MODES))
BENCH_FILTERS = $(if $(SPECIALIST),--specialist "$(SPECIALIST)") $(if $(OPERATION),--operation "$(OPERATION)")
BENCH_FLAGS = $(if $(PRECISE),--precise) $(if $(JSON),--json "$(JSON)")
BENCH_CAPS = $(if $(OUTPUT_CAP),--output-cap "$(OUTPUT_CAP)") $(if $(WORK_CAP),--work-cap "$(WORK_CAP)") $(if $(BYTE_CAP),--byte-cap "$(BYTE_CAP)")
.PHONY: $(BENCH_TARGETS) benchmark-specialist benchmark-regression benchmark-test
$(BENCH_TARGETS): $(BENCHMARK)
	MESH_BENCH_BUILD="$(CC) $(CFLAGS) $(FPFLAGS)" python3 benchmarks/run.py --binary "$<" --$(@:benchmark-%=%) $(BENCH_FILTERS) $(BENCH_FLAGS) $(BENCH_CAPS)

benchmark-specialist: $(BENCHMARK)
	@test -n "$(SPECIALIST)" || { echo 'Set SPECIALIST, for example SPECIALIST=S20'; exit 1; }
	$(MAKE) benchmark-full

benchmark-regression:
	python3 benchmarks/compare.py --baseline $(BASELINE) --candidate $(CANDIDATE) $(if $(JSON),--json "$(JSON)")

benchmark-test: $(BENCHMARK)
	python3 tests/integration/benchmark_report_test.py "$<"

.PHONY: docs docs-check
docs: docs-check
	python3 tools/build_manual.py --output "$(BUILD_DIR)/docs/html"

docs-check: $(REGISTRY_DUMP) route-index-check
	python3 tools/mesh_examples.py --check
	python3 tools/mesh_registry_docs.py $(REGISTRY_DUMP) --check
	python3 tools/mesh_api_docs.py --check
	python3 tools/mesh_api_docs.py --check-installed .
	python3 tools/check_abi.py
	python3 tools/check_layout.py

registry-docs: $(REGISTRY_DUMP)
	python3 tools/mesh_examples.py
	python3 tools/mesh_registry_docs.py $(REGISTRY_DUMP)

$(BENCHMARK): $(BENCHMARK_OBJECTS) $(LIBRARY)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS) -lm

$(OBJ_DIR)/benchmarks/%.o: benchmarks/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -Iinclude $(CFLAGS) $(FPFLAGS) -MMD -MP -c $< -o $@

.PHONY: route-index route-index-check
route-index: $(ROUTE_DUMP)
	python3 tools/mesh_route_index.py $<

route-index-check: $(ROUTE_DUMP)
	python3 tools/mesh_route_index.py $< --check

$(ROUTE_DUMP): tools/mesh_route_dump.c $(LIBRARY)
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -Iinclude -Iinclude/internal $(CFLAGS) $(FPFLAGS) -MMD -MP $(LDFLAGS) -o $@ $< $(LIBRARY) $(LDLIBS) -lm

$(REGISTRY_DUMP): tools/mesh_registry_dump.c $(LIBRARY)
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -Iinclude $(CFLAGS) $(FPFLAGS) -MMD -MP $(LDFLAGS) -o $@ $< $(LIBRARY) $(LDLIBS) -lm

$(EXAMPLES): $(BUILD_DIR)/examples/%: $(OBJ_DIR)/examples/%.o $(LIBRARY)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $(filter %.o,$^) $(LIBRARY) $(LDLIBS) -lm

$(BUILD_DIR)/examples/integration/application: $(OBJ_DIR)/examples/integration/vector_adapter.o

$(OBJ_DIR)/examples/%.o: examples/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -Iinclude $(CFLAGS) $(FPFLAGS) -MMD -MP -c $< -o $@

$(TEST_PROGRAMS): $(BUILD_DIR)/tests/%: $(OBJ_DIR)/tests/%.o $(LIBRARY)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS) -lm

ifeq ($(OS),Windows_NT)
THREADFLAGS ?=
else
THREADFLAGS ?= -pthread
endif
$(BUILD_DIR)/examples/integration/workers $(BUILD_DIR)/tests/integration/portability_test $(BUILD_DIR)/tests/stress/plan_reuse_stress_test: LDLIBS += $(THREADFLAGS)
$(OBJ_DIR)/examples/integration/workers.o $(OBJ_DIR)/tests/integration/portability_test.o $(OBJ_DIR)/tests/stress/plan_reuse_stress_test.o: CPPFLAGS += $(THREADFLAGS)

$(OBJ_DIR)/tests/unit/context_test.o: CPPFLAGS += -Iinclude/internal

$(OBJ_DIR)/tests/%.o: tests/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -Iinclude $(CFLAGS) -UNDEBUG $(FPFLAGS) -MMD -MP -c $< -o $@

$(OBJ_DIR)/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -Iinclude -Iinclude/internal $(CFLAGS) $(FPFLAGS) -MMD -MP -c $< -o $@

include benchmarks/registrations/build.mk

clean:
	$(RM) "$(PKG_CONFIG_FILE)"
	$(RM) $(ABI_OBJECT) $(PIN_FILES) $(BUILD_DIR)/tests/corpus $(BUILD_DIR)/tests/mesh_registry_examples.c $(LIBRARY) $(LIBRARY).tmp $(TEST_PROGRAMS) $(EXAMPLES) $(EXAMPLE_OBJECTS) $(LIB_OBJECTS) $(TEST_OBJECTS) $(BENCHMARK) $(BENCHMARK_OBJECTS) $(REGISTRY_DUMP) $(ROUTE_DUMP) $(DEP_FILES)

-include $(DEP_FILES)
