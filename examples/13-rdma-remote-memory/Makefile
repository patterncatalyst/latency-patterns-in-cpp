# Builds rdma_write_demo (C++23) against libibverbs and librdmacm.
#
# This is a guest-only build: libibverbs-devel and librdmacm-devel are not repo
# dependencies and are not wired into the repo's CMake/Conan build. Compile this
# inside a VM that has them installed (rdma-core, libibverbs-devel,
# librdmacm-devel, gcc-c++). The demo ships cpp/rdma_write_demo.cpp and
# cpp/include/ch13/rdma_pattern.hpp (into ./ch13/) next to this file.
#
#   make
#   ./rdma_write_demo server <bind-ip>
#   ./rdma_write_demo client <server-ip>
#
# The pure fill/verify logic is tested on the host with no VM, via the repo's
# CMake build (cpp/tests/rdma_pattern_test.cpp); this Makefile only builds the
# verbs program for the guest.

CXX      ?= g++
CXXFLAGS ?= -std=c++23 -O2 -Wall -Wextra -I.
LDLIBS   := -libverbs -lrdmacm

rdma_write_demo: rdma_write_demo.cpp ch13/rdma_pattern.hpp
	$(CXX) $(CXXFLAGS) -o $@ rdma_write_demo.cpp $(LDLIBS)

clean:
	rm -f rdma_write_demo

.PHONY: clean
