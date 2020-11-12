#!/bin/bash

mkdir -p build_cross_32
cd build_cross_32
cmake -DCMAKE_TOOLCHAIN_FILE=../toolchains/arm-gnueabi.toolchain.cmake ../
make -j4
cd ../


