# APP_ABI := all
APP_ABI := arm64-v8a  # Target only arm64-v8a

# Workaround for MIPS toolchain linker being unable to find liblog dependency
# of shared object in NDK versions at least up to r9.
#
APP_LDFLAGS := -llog -rpath ../lib
