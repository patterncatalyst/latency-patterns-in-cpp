# Builds rdma_write_demo against libibverbs and librdmacm.
#
# This is a guest-only build: libibverbs-devel and librdmacm-devel are not
# repo dependencies and are not wired into the repo's CMake/Conan build.
# Compile this inside a VM that has those packages installed (rdma-core,
# libibverbs-devel, librdmacm-devel, gcc), not on the host.
#
#   make
#   ./rdma_write_demo server <bind-ip>
#   ./rdma_write_demo client <server-ip>

CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra
LDLIBS  := -libverbs -lrdmacm

rdma_write_demo: rdma_write_demo.c
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

clean:
	rm -f rdma_write_demo

.PHONY: clean
