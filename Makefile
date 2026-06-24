CXX      = g++
CXXFLAGS = -Wall -Wextra -std=c++17 -g -O2

SRC_DIR  = src
TEST_DIR = tests

# Header-only: sds.h list.h dict.h skiplist.h zset.h
# Compiled: store.cpp resp.cpp commands.cpp server.cpp main.cpp
SRCS = \
	$(SRC_DIR)/store.cpp \
	$(SRC_DIR)/resp.cpp \
	$(SRC_DIR)/commands.cpp \
	$(SRC_DIR)/server.cpp \
	$(SRC_DIR)/rdb.cpp \
	$(SRC_DIR)/main.cpp

OBJS = $(SRCS:.cpp=.o)

LIB_OBJS = \
	$(SRC_DIR)/store.o \
	$(SRC_DIR)/resp.o \
	$(SRC_DIR)/commands.o \
	$(SRC_DIR)/server.o \
	$(SRC_DIR)/rdb.o

.PHONY: all clean tests run_tests

all: minired

minired: $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(SRC_DIR)/%.o: $(SRC_DIR)/%.cpp
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ── Test targets ───────────────────────────────────────────────────────────────
test_sds: $(TEST_DIR)/test_sds.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_resp: $(TEST_DIR)/test_resp.cpp $(SRC_DIR)/resp.o $(SRC_DIR)/store.o
	$(CXX) $(CXXFLAGS) -o $@ $^

test_store: $(TEST_DIR)/test_store.cpp $(SRC_DIR)/store.o
	$(CXX) $(CXXFLAGS) -o $@ $^

test_list: $(TEST_DIR)/test_list.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_dict: $(TEST_DIR)/test_dict.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_skiplist: $(TEST_DIR)/test_skiplist.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_zset: $(TEST_DIR)/test_zset.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_commands: $(TEST_DIR)/test_commands.cpp $(LIB_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

test_expiry: $(TEST_DIR)/test_expiry.cpp $(SRC_DIR)/store.o $(SRC_DIR)/resp.o $(SRC_DIR)/commands.o $(SRC_DIR)/server.o $(SRC_DIR)/rdb.o
	$(CXX) $(CXXFLAGS) -o $@ $^

test_rdb: $(TEST_DIR)/test_rdb.cpp $(LIB_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

tests: test_sds test_resp test_store test_list test_dict test_skiplist test_zset test_commands test_expiry test_rdb

run_tests: tests
	@echo ""
	@echo "=============================="
	@echo "Running test_sds"
	@echo "=============================="
	./test_sds
	@echo ""
	@echo "=============================="
	@echo "Running test_resp"
	@echo "=============================="
	./test_resp
	@echo ""
	@echo "=============================="
	@echo "Running test_store"
	@echo "=============================="
	./test_store
	@echo ""
	@echo "=============================="
	@echo "Running test_list"
	@echo "=============================="
	./test_list
	@echo ""
	@echo "=============================="
	@echo "Running test_dict"
	@echo "=============================="
	./test_dict
	@echo ""
	@echo "=============================="
	@echo "Running test_skiplist"
	@echo "=============================="
	./test_skiplist
	@echo ""
	@echo "=============================="
	@echo "Running test_zset"
	@echo "=============================="
	./test_zset
	@echo ""
	@echo "=============================="
	@echo "Running test_commands"
	@echo "=============================="
	./test_commands
	@echo ""
	@echo "=============================="
	@echo "Running test_expiry"
	@echo "=============================="
	./test_expiry
	@echo ""
	@echo "=============================="
	@echo "Running test_rdb"
	@echo "=============================="
	./test_rdb
	@echo ""
	@echo "All test suites complete."

clean:
	rm -f $(OBJS) minired \
	      test_sds test_resp test_store \
	      test_list test_dict test_skiplist test_zset \
	      test_commands test_expiry test_rdb
