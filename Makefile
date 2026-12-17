VCMI_DIR ?= /home/gabriel/Documents/workspace/vcmi
DOCKER_IMAGE ?= vcmi-ai-build
DOCKER_RUN = docker run --rm -u "$$(id -u):$$(id -g)" -e CCACHE_DIR=/work/.ccache -v "$(CURDIR):/work" -v "$(VCMI_DIR):/vcmi:ro" -w /work $(DOCKER_IMAGE)
VCMI_BUILD_DIR ?= $(if $(wildcard $(CURDIR)/var/build/vcmi),var/build/vcmi,build)

.PHONY: test-core build-sim build-plugins test-arena lint-arena check

test-core: ## Build libs + sim-cli (Debug) and run GoogleTest
	$(DOCKER_RUN) sh -c 'cmake -S /work -B /work/var/build/core-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGTEST_DIR=/vcmi/test/googletest && cmake --build /work/var/build/core-debug && /work/var/build/core-debug/libs/vanguard_core_tests --gtest_brief=1'

build-sim: ## Build vanguard_sim CLI (Release)
	$(DOCKER_RUN) sh -c 'cmake -S /work -B /work/var/build/core-release -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build /work/var/build/core-release --target vanguard_sim_cli'

build-plugins: ## Build Vanguard, NullkillerBench and VanguardBattle plugins
	$(DOCKER_RUN) sh -c 'cmake -S /vcmi -B /work/$(VCMI_BUILD_DIR) -DEXTRA_AI_DIR=/work/plugins && cmake --build /work/$(VCMI_BUILD_DIR) --target Vanguard NullkillerBench VanguardBattle'

test-arena: ## Run arena Python unit tests
	pytest -q arena/tests --rootdir=arena -c arena/pyproject.toml

lint-arena: ## Lint arena Python code with ruff
	ruff check --config arena/pyproject.toml arena/

check: test-core test-arena lint-arena ## Run all fast C++ and Python checks

-include .agents/agents.mk
