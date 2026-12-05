TEST_BUILD_DIR ?= runs/local/build
BENCH_BUILD_DIR ?= runs/local/build-bench
COVERAGE_DIR ?= runs/local/build-coverage
INTERNAL_HEADERS_BUILD_DIR ?= runs/local/build-internal-headers

# Parallel build jobs (auto-detect CPU cores; overridable: `make JOBS=8`)
JOBS ?= $(shell \
  (command -v sysctl >/dev/null 2>&1 && sysctl -n hw.ncpu) \
  || (command -v nproc >/dev/null 2>&1 && nproc) \
  || (command -v getconf >/dev/null 2>&1 && getconf _NPROCESSORS_ONLN) \
  || echo 1)

# CMake >= 3.13 is required; always pass --parallel
CMAKE ?= cmake

# Tools
GCOVR_BIN := $(shell command -v gcovr 2>/dev/null)
GCOVR ?= $(if $(GCOVR_BIN),$(GCOVR_BIN),python3 -m gcovr)
LLVM_COV ?= $(shell xcrun -f llvm-cov 2>/dev/null || command -v llvm-cov 2>/dev/null)
PYTHON ?= python3

.PHONY: docs-check amalgamate amalgamate-check internal-headers-check test bench bench-full bench-compare bench-compare-full coverage coverage-gcovr coverage-lcov clean clean-coverage image

# Regenerate or verify the committed single-header distribution. Ordinary
# consumers never need Python because include/gint/gint.h is kept in Git.
amalgamate:
	$(PYTHON) scripts/generate-amalgamation.py

amalgamate-check:
	$(PYTHON) scripts/generate-amalgamation.py --check

docs-check:
	$(PYTHON) -B scripts/check-repository-docs.py

# CMake chooses its default compiler when CXX is only GNU Make's built-in value.
VALIDATION_CXX = $(if $(filter default,$(origin CXX)),,$(CXX))
configure_validation = CXX="$(VALIDATION_CXX)" $(PYTHON) -B scripts/configure-validation-build.py "$(CMAKE)"

.PHONY: configure-test configure-bench configure-coverage

internal-headers-check:
	$(configure_validation) "$(INTERNAL_HEADERS_BUILD_DIR)" -DGINT_BUILD_TESTS=OFF -DGINT_BUILD_BENCHMARKS=OFF
	$(CMAKE) --build "$(INTERNAL_HEADERS_BUILD_DIR)" --target gint-internal-headers-check --parallel $(JOBS)

configure-test:
	$(configure_validation) "$(TEST_BUILD_DIR)" -DGINT_BUILD_TESTS=ON -DGINT_BUILD_BENCHMARKS=OFF

configure-bench:
	$(configure_validation) "$(BENCH_BUILD_DIR)" -DGINT_BUILD_TESTS=OFF -DGINT_BUILD_BENCHMARKS=ON

configure-coverage:
	$(configure_validation) "$(COVERAGE_DIR)" -DENABLE_COVERAGE=ON -DGINT_BUILD_TESTS=ON -DGINT_BUILD_BENCHMARKS=OFF

LCOV_IGNORE_ERRORS ?= $(shell \
	if lcov --version 2>/dev/null | grep -q 'LCOV version 2'; then \
		echo '--ignore-errors inconsistent,format,unused'; \
	elif geninfo --help 2>&1 | grep -q 'mismatch'; then \
		echo '--ignore-errors mismatch'; \
	fi)

# Build and run unit tests
test: configure-test
	$(CMAKE) --build "$(TEST_BUILD_DIR)" --parallel $(JOBS)
	cd "$(TEST_BUILD_DIR)" && ctest --output-on-failure

# Build and run benchmarks
BENCH_ARGS ?=
BENCH_BITS ?= 256

bench: configure-bench
	$(CMAKE) --build "$(BENCH_BUILD_DIR)" --target perf_benchmark_int$(BENCH_BITS) --parallel $(JOBS)
	"$(BENCH_BUILD_DIR)/perf_benchmark_int$(BENCH_BITS)" $(BENCH_ARGS)

# Build and run the full gint-only benchmark matrix
bench-full: configure-bench
	$(CMAKE) --build "$(BENCH_BUILD_DIR)" --target perf_benchmark_int$(BENCH_BITS) --parallel $(JOBS)
	@echo "[full] Running gint-only full matrix ..."
	"$(BENCH_BUILD_DIR)/perf_benchmark_int$(BENCH_BITS)" --gint_full $(BENCH_ARGS)

# Build and run only the comparison benchmark
bench-compare: configure-bench
	$(CMAKE) --build "$(BENCH_BUILD_DIR)" --target perf_compare_int$(BENCH_BITS) --parallel $(JOBS)
	"$(BENCH_BUILD_DIR)/perf_compare_int$(BENCH_BITS)" $(BENCH_ARGS)

# Build and run the full comparison benchmark matrix
bench-compare-full: configure-bench
	$(CMAKE) --build "$(BENCH_BUILD_DIR)" --target perf_compare_int$(BENCH_BITS) --parallel $(JOBS)
	@echo "[full] Running comparison full matrix ..."
	"$(BENCH_BUILD_DIR)/perf_compare_int$(BENCH_BITS)" --gint_full $(BENCH_ARGS)

# Build, test and generate coverage report (clean first to avoid stale data)
coverage:
	@echo "[coverage] Cleaning previous coverage build..."
	$(MAKE) clean-coverage
	@echo "[coverage] Rebuilding and generating coverage (lcov)..."
	$(MAKE) coverage-lcov

# Build, test and generate coverage via gcovr
coverage-gcovr:
	@echo "[coverage] Cleaning previous coverage build..."
	$(MAKE) clean-coverage
	@echo "[coverage] Configuring coverage build..."
	$(MAKE) configure-coverage
	@echo "[coverage] Building tests with coverage flags..."
	$(CMAKE) --build "$(COVERAGE_DIR)" --config Debug --parallel $(JOBS)
	@echo "[coverage] Running unit tests..."
	cd "$(COVERAGE_DIR)" && ctest --output-on-failure
	@# Verify gcovr is available (either binary or python module)
	@$(GCOVR) --version >/dev/null 2>&1 || { \
		printf "\nERROR: gcovr not found. Install with one of:\n  pipx install gcovr\n  pip3 install --user gcovr\n  brew install gcovr\n\n"; \
		exit 2; \
	}
	@echo "[coverage] Generating gcovr reports (console, HTML, XML, JSON)..."
	$(GCOVR) \
		--gcov-executable "$(LLVM_COV) gcov" \
		--root . \
		--object-directory $(COVERAGE_DIR) \
		--filter 'include/' \
		--exclude 'tests' \
		--exclude '.*googletest.*' \
		--exclude '/usr/.*' \
		--print-summary \
		--html-details $(COVERAGE_DIR)/coverage.html \
		--xml $(COVERAGE_DIR)/coverage.xml \
		--json $(COVERAGE_DIR)/coverage.json
	@echo "[coverage] HTML report: $(COVERAGE_DIR)/coverage.html"

# lcov-based coverage
coverage-lcov: configure-coverage
	$(CMAKE) --build "$(COVERAGE_DIR)" --config Debug --parallel $(JOBS)
	cd "$(COVERAGE_DIR)" && ctest --output-on-failure
	lcov --capture --directory $(COVERAGE_DIR) --output-file $(COVERAGE_DIR)/coverage.info $(LCOV_IGNORE_ERRORS)
	lcov --remove $(COVERAGE_DIR)/coverage.info '/usr/*' '/opt/homebrew/*' '*/tests/*' --output-file $(COVERAGE_DIR)/coverage.info $(LCOV_IGNORE_ERRORS)
	lcov --list $(COVERAGE_DIR)/coverage.info $(LCOV_IGNORE_ERRORS)

# Remove build directories
clean:
	rm -rf $(TEST_BUILD_DIR) $(BENCH_BUILD_DIR) $(COVERAGE_DIR) $(INTERNAL_HEADERS_BUILD_DIR)

# Remove only coverage build directory
clean-coverage:
	rm -rf $(COVERAGE_DIR)

# Build Docker image
image:
	docker build -t gint:centos8 .
