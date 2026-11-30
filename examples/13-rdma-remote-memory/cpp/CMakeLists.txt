# Appendix B: cross-host RDMA. The one-sided RDMA_WRITE program
# (rdma_write_demo.cpp) is a guest-only build: it needs libibverbs and
# librdmacm, which are not repo dependencies and are not wired into Conan, so it
# is compiled in the VM by ../Makefile and the demo, never here. Only the pure
# verification-pattern logic (include/ch13/rdma_pattern.hpp) is host-buildable,
# and its test runs with no VM and no rdma-core.
add_subdirectory(tests)
