#!/bin/bash

## voxl-cross contains the following toolchains
## first two for apq8096, last for qrb5165
TOOLCHAIN_APQ8096_32="/opt/cross_toolchain/arm-gnueabi-4.9.toolchain.cmake"
TOOLCHAIN_APQ8096_64="/opt/cross_toolchain/aarch64-gnu-4.9.toolchain.cmake"
TOOLCHAIN_QRB5165="/opt/cross_toolchain/aarch64-gnu-7.toolchain.cmake"
TOOLCHAIN_QRB5165_2="/opt/cross_toolchain/aarch64-gnu-9.toolchain.cmake"

# remove this if you won't want to build with mavlink, or call cmake yourself
# without this option. The android build does not use mavlink support!
EXTRA_OPTS="-DCMAKE_C_FLAGS=-DENABLE_MAVLINK_SUPPORT"

## this list is just for tab-completion
AVAILABLE_PLATFORMS="qrb5165 qrb5165-2 apq8096 native"


print_usage(){
	echo ""
	echo " Build the current project based on platform target."
	echo ""
	echo " Usage:"
	echo ""
	echo "  ./build.sh apq8096"
	echo "        Build 64-bit binaries for apq8096"
	echo ""
	echo "  ./build.sh qrb5165"
	echo "        Build 64-bit binaries for qrb5165"
	echo ""
	echo "  ./build.sh qrb5165-2"
	echo "        Build 64-bit binaries for qrb5165-2"
	echo ""
	echo "  ./build.sh native"
	echo "        Build with the native gcc/g++ compilers."
	echo ""
	echo ""
}

# Read voxl cross version
image_name=$(cat /etc/modalai/image.name 2>/dev/null || echo "")
version=$(echo "$image_name" | grep -oP '(?<=voxl-cross\()\d+\.\d+' || echo "0.0")

# Parse version number
major=$(echo "$version" | cut -d '.' -f1)
minor=$(echo "$version" | cut -d '.' -f2)

[ -z "$major" ] && major=0
[ -z "$minor" ] && minor=0

# If version >= 3.1, then EN_ION_BUF=ON
if [ "$major" -gt 3 ] || { [ "$major" -eq 3 ] && [ "$minor" -ge 1 ]; }; then
    EN_ION_BUF="-DEN_ION_BUF=ON"
else
    EN_ION_BUF="-DEN_ION_BUF=OFF"
fi

case "$2" in
	"")
		echo "building with default options"
		;;
	"nomav")
		echo "building with no mavlink"
		EXTRA_OPTS=""
		;;
	*)
		echo "unknown option $2"
		;;
esac




case "$1" in
	apq8096)
		## multi-arch library, build both 32 and 64 for apq8096
		mkdir -p build32
		cd build32
		cmake -DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN_APQ8096_32} -DPLATFORM=APQ8096 ${EXTRA_OPTS} ../
		make -j$(nproc)
		cd ../
		mkdir -p build64
		cd build64
		cmake -DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN_APQ8096_64} -DPLATFORM=APQ8096 ${EXTRA_OPTS} ../
		make -j$(nproc)
		cd ../
		;;
	qrb5165)
		## multi-arch library, build both 32 and 64
		mkdir -p build32
		cd build32
		cmake -DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN_APQ8096_32} ${EXTRA_OPTS} ${EN_ION_BUF} ../
		make -j$(nproc)
		cd ../
		mkdir -p build64
		cd build64
		cmake -DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN_QRB5165} ${EXTRA_OPTS}  ${EN_ION_BUF} ../
		make -j$(nproc)
		cd ../
		;;
	qrb5165-2)
		mkdir -p build64
		cd build64
		cmake -DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN_QRB5165_2} ${EXTRA_OPTS} ../
		make -j$(nproc)
		cd ../
		;;
	native)
		mkdir -p build
		cd build
		cmake ${EXTRA_OPTS} ../
		make -j$(nproc)
		cd ../
		;;

	*)
		print_usage
		exit 1
		;;
esac



