CXX      ?= clang++
CXXFLAGS ?= -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Wshadow -Wconversion -fsanitize=address,undefined
DEFINES  := -DW2F_DATA_DIR='"$(CURDIR)/data"' -DW2F_TEST_DATA_DIR='"$(CURDIR)/tests/data"' -DW2F_SCHEMA_DIR='"$(CURDIR)/docs/schemas"' -DW2F_GOLDEN_DIR='"$(CURDIR)/tests/golden"'

# Two libraries, kept apart on purpose:
#   engine  = src/ + include/w2f/          the game rules. Knows nothing about networking; compiled WITHOUT net's include path.
#   net     = net/src/ + net/include/w2f/net/   sockets, WebSocket, lobby, protocol. Uses only the engine's public headers.
ENGINE_INC := -Iinclude
NET_INC    := -Iinclude -Inet/include
TEST_INC   := -Itests/support

ENGINE_SRC := $(wildcard src/*.cpp)
ENGINE_OBJ := $(patsubst src/%.cpp,build/engine/%.o,$(ENGINE_SRC))
NET_SRC    := $(wildcard net/src/*.cpp)
NET_OBJ    := $(patsubst net/src/%.cpp,build/net/%.o,$(NET_SRC))
HDR        := $(wildcard include/w2f/*.h) $(wildcard net/include/w2f/net/*.h) $(wildcard tests/support/*.h)

TEST     := build/w2f_tests
NET_TEST := build/w2f_net_tests
DEMO     := build/w2f_demo
SERVER   := build/w2f_server
BALANCE  := build/w2f_balance
RECORD   := build/w2f_record_fights
V2PARITY := build/w2f_v2_parity

.PHONY: all test test-quiet test-engine test-net test-v2 check-isolation demo server server-release balance ladder golden sample-fights blockouts crafted clean
all: $(TEST) $(NET_TEST) $(V2PARITY) $(DEMO) $(SERVER)

build/engine/%.o: src/%.cpp $(HDR)
	@mkdir -p build/engine
	$(CXX) $(CXXFLAGS) $(ENGINE_INC) -c $< -o $@

build/net/%.o: net/src/%.cpp $(HDR)
	@mkdir -p build/net
	$(CXX) $(CXXFLAGS) $(NET_INC) -c $< -o $@

# The engine's own tests link ONLY the engine objects: if the engine ever needed the network layer, this would stop linking.
$(TEST): $(ENGINE_OBJ) tests/tests.cpp $(HDR)
	$(CXX) $(CXXFLAGS) $(ENGINE_INC) $(TEST_INC) $(DEFINES) tests/tests.cpp $(ENGINE_OBJ) -o $@

# The v2 engine against the Luau engine it was ported from: tests/data/v2_parity = 300 random fights (setups + one hash per fight).
# Full text diff: `lune run tools/parity_dump <dir> [fights]` in ~/W2F/w2f-roblox, then ./build/w2f_v2_parity tests/data/v2_parity/data <dir>.
# The fixture has its OWN frozen data (the data the Luau engine ran); data/v2 = production and may change.
$(V2PARITY): $(ENGINE_OBJ) tests/v2_parity.cpp $(HDR)
	$(CXX) $(CXXFLAGS) $(ENGINE_INC) tests/v2_parity.cpp $(ENGINE_OBJ) -o $@
test-v2: $(V2PARITY)
	./$(V2PARITY) tests/data/v2_parity/data tests/data/v2_parity

$(NET_TEST): $(ENGINE_OBJ) $(NET_OBJ) net/tests/net_tests.cpp $(HDR)
	$(CXX) $(CXXFLAGS) -pthread $(NET_INC) $(TEST_INC) $(DEFINES) net/tests/net_tests.cpp $(NET_OBJ) $(ENGINE_OBJ) -o $@

$(DEMO): $(ENGINE_OBJ) tools/sim_demo.cpp $(HDR)
	$(CXX) $(CXXFLAGS) $(ENGINE_INC) $(TEST_INC) $(DEFINES) tools/sim_demo.cpp $(ENGINE_OBJ) -o $@

$(SERVER): $(ENGINE_OBJ) $(NET_OBJ) tools/w2f_server.cpp $(HDR)
	$(CXX) $(CXXFLAGS) $(NET_INC) $(DEFINES) tools/w2f_server.cpp $(NET_OBJ) $(ENGINE_OBJ) -o $@

# The engine must stay free of anything network-related: no socket headers, no reference to the net layer.
check-isolation:
	@if grep -rEn 'sys/socket|netinet|arpa/inet|winsock|WinSock|<poll\.h>|w2f/net/|w2f::net' src include/w2f; then \
	  echo "ISOLATION VIOLATION: the engine (src/, include/w2f/) refers to networking"; exit 1; \
	else echo "isolation ok: src/ and include/w2f/ contain no networking"; fi

test-engine: check-isolation $(TEST)
	./$(TEST)

# Re-record the golden fights (tests/golden/fights.golden) after an INTENDED change to the combat rules or the champion / trait / item data.
golden: $(TEST)
	./$(TEST) --update-golden

test-net: $(NET_TEST)
	./$(NET_TEST)

test: test-engine test-net test-v2

# Quiet: build, run both suites in parallel, print only warnings / errors / FAIL lines and one summary line. Full log: build/test.log
test-quiet:
	@mkdir -p build
	@$(MAKE) -s check-isolation $(TEST) $(NET_TEST) $(V2PARITY) > build/test.log 2>&1 || { grep -E 'warning|error|isolation' build/test.log | head -20; echo "BUILD FAILED (see server/build/test.log)"; exit 1; }
	@if grep -q 'warning:' build/test.log; then grep -E 'warning:' build/test.log | head -10; echo "WARNINGS: zero-warning rule broken (see server/build/test.log)"; exit 1; fi
	@( ./$(TEST) > build/test-engine.log 2>&1; echo $$? > build/test-engine.rc ) & ( ./$(NET_TEST) > build/test-net.log 2>&1; echo $$? > build/test-net.rc ) & ( ./$(V2PARITY) tests/data/v2_parity/data tests/data/v2_parity > build/test-v2.log 2>&1; echo $$? > build/test-v2.rc ) & wait
	@cat build/test-engine.log build/test-net.log build/test-v2.log >> build/test.log
	@grep -E 'differs|Sanitizer|runtime error' build/test-v2.log | head -10 || true
	@grep -E 'FAIL|Sanitizer|runtime error' build/test-engine.log build/test-net.log | head -20 || true
	@e=$$(grep -E 'checks, ' build/test-engine.log | tail -1); n=$$(grep -E 'checks, ' build/test-net.log | tail -1); v=$$(grep -E 'v2 parity' build/test-v2.log | tail -1); \
	 if [ "$$(cat build/test-engine.rc)" = 0 ] && [ "$$(cat build/test-net.rc)" = 0 ] && [ "$$(cat build/test-v2.rc)" = 0 ]; then echo "TESTS OK  engine: $$e | net: $$n | $$v"; else echo "TESTS FAILED  engine: $${e:-crashed} | net: $${n:-crashed} | $${v:-v2 parity crashed}"; exit 1; fi

server: $(SERVER)

# Re-record the sample combat logs for the UE5 developers (docs/sample_fights/): real `combat` messages + the catalog.
$(RECORD): $(ENGINE_OBJ) $(NET_OBJ) tools/record_fights.cpp $(HDR)
	$(CXX) $(CXXFLAGS) $(NET_INC) $(DEFINES) tools/record_fights.cpp $(NET_OBJ) $(ENGINE_OBJ) -o $@
# Placeholder 3D models (glTF) for every champion / monster, from data/ (standard-library Python; verifies its own output). docs/blockouts/README.md
blockouts:
	python3 tools/make_blockouts.py

# The crafted (Blender) models: needs a Python 3.11 venv with the bpy module at ~/w2f_bpy/venv (docs/models/README.md)
crafted:
	for h in alesk baira pyra rot soul vex; do $(HOME)/w2f_bpy/venv/bin/python tools/blender/$$h.py || exit 1; done

sample-fights: $(RECORD)
	@mkdir -p docs/sample_fights
	./$(RECORD) docs/sample_fights

# The bulk match simulator behind the balance passes (docs/balance.md). Built optimised and WITHOUT sanitizers: it plays hundreds of matches.
#   make balance ARGS="--matches 200 --seed 1000 --json report.json"
BALANCE_FLAGS ?= -std=c++17 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wshadow -Wconversion
$(BALANCE): $(ENGINE_SRC) tools/balance_sim.cpp $(HDR)
	@mkdir -p build
	$(CXX) $(BALANCE_FLAGS) $(ENGINE_INC) $(DEFINES) tools/balance_sim.cpp $(ENGINE_SRC) -o $@
balance: $(BALANCE)
	./$(BALANCE) $(ARGS)

# The server the Mac app carries inside it (demo 1.6: the app starts its own server on this Mac): optimised, no sanitizers, and no data path baked in
# (the app passes --data). UE's copy: <project>/Content/W2F/Server/ (tools/unreal/stage_server.sh copies this binary and data/ there).
SERVER_RELEASE := build/release/w2f_server
$(SERVER_RELEASE): $(ENGINE_SRC) $(NET_SRC) tools/w2f_server.cpp $(HDR)
	@mkdir -p build/release
	$(CXX) $(BALANCE_FLAGS) -pthread $(NET_INC) tools/w2f_server.cpp $(NET_SRC) $(ENGINE_SRC) -o $@
server-release: $(SERVER_RELEASE)

# Controlled equal-gold fights (demo 1.7): every trait tier and every champion against boards of the same costs (tools/trait_ladder.cpp, docs/balance.md).
#   make ladder ARGS="--fights 400 --mode traits"
LADDER := build/w2f_ladder
$(LADDER): $(ENGINE_SRC) tools/trait_ladder.cpp $(HDR)
	@mkdir -p build
	$(CXX) $(BALANCE_FLAGS) $(ENGINE_INC) $(DEFINES) tools/trait_ladder.cpp $(ENGINE_SRC) -o $@
ladder: $(LADDER)
	./$(LADDER) $(ARGS)

# Headless 8-player match (7 bots + 1 scripted seat): `make demo`, `make demo SEED=7`, or with another data file:
# `make demo SEED=7 DATA=path/to/champions.json`
SEED ?= 2024
DATA ?= $(CURDIR)/data/champions.json
TRAITS ?= $(CURDIR)/data/traits.json
demo: $(DEMO)
	./$(DEMO) $(SEED) $(DATA) $(TRAITS)

clean:
	rm -rf build

build/next: tests/next.cpp $(ENGINE_OBJ) $(HDR)
	$(CXX) $(CXXFLAGS) $(ENGINE_INC) $(TEST_INC) $(DEFINES) tests/next.cpp $(ENGINE_OBJ) -o $@
