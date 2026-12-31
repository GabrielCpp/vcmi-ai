VCMI_DIR ?= /home/gabriel/Documents/workspace/vcmi
DOCKER_IMAGE ?= vcmi-ai-build
DOCKER_RUN = docker run --rm -u "$$(id -u):$$(id -g)" -e CCACHE_DIR=/work/.ccache -v "$(CURDIR):/work" -v "$(VCMI_DIR):/vcmi:ro" -w /work $(DOCKER_IMAGE)
VCMI_BUILD_DIR ?= $(CURDIR)/build/vcmi

.PHONY: test-core test-generality build-sim build-plugins test-arena lint-arena check

test-core: ## Build libs + sim-cli (Debug) and run GoogleTest
	$(DOCKER_RUN) sh -c 'cmake -S /work -B /work/build/core-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGTEST_DIR=/vcmi/test/googletest && cmake --build /work/build/core-debug && /work/build/core-debug/libs/vanguard_core_tests --gtest_brief=1'

test-generality: ## Run falsifiable generality checks (beat random + parameter sensitivity)
	$(DOCKER_RUN) sh -c 'cmake -S /work -B /work/build/core-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGTEST_DIR=/vcmi/test/googletest && cmake --build /work/build/core-debug --target vanguard_core_tests && /work/build/core-debug/libs/vanguard_core_tests --gtest_filter="WaveGeneralityTest.*:UtilityGeneralityTest.*:RheaGeneralityTest.*:HtnGeneralityTest.*:FlowGeneralityTest.*:MctsGeneralityTest.*"'

build-sim: ## Build vanguard_sim CLI (Release)
	$(DOCKER_RUN) sh -c 'cmake -S /work -B /work/build/core-release -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build /work/build/core-release --target vanguard_sim_cli'

build-plugins: ## Build Vanguard, NullkillerBench and VanguardBattle plugins
	mkdir -p "$(VCMI_BUILD_DIR)"
	docker run --rm -u "$$(id -u):$$(id -g)" -e CCACHE_DIR=/work/.ccache -v "$(CURDIR):/work" -v "$(VCMI_BUILD_DIR):/work/build" -v "$(VCMI_DIR):/vcmi:ro" -w /work $(DOCKER_IMAGE) sh -c 'cmake -S /vcmi -B /work/build -DEXTRA_AI_DIR=/work/plugins && cmake --build /work/build --target Vanguard NullkillerBench VanguardBattle'

test-arena: ## Run arena Python unit tests
	pytest -q arena/tests --rootdir=arena -c arena/pyproject.toml

lint-arena: ## Lint arena Python code with ruff
	ruff check --config arena/pyproject.toml arena/

check: test-core test-arena lint-arena ## Run all fast C++ and Python checks

-include .agents/agents.mk
