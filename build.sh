#!/bin/bash



print_usage(){
	echo "                                                                                "
	echo " Build the current project in one of 4 modes based on build environment."
	echo " "
	echo ""
	echo " Usage:"
	echo "  ./build.sh native"
	echo "        Build with the native gcc/g++ compilers."
	echo ""
	echo "  ./build.sh 32"
	echo "        Build with an arm-gnueabi 32-bit cross compiler."
	echo ""
	echo "  ./build.sh 64"
	echo "        Build with an aarch64 64-bit cross compiler."
	echo ""
	echo "  ./build.sh both"
	echo "        Build both 32 and 64-bit binaries."
	echo ""
}


if ! [ $# -eq 1 ]; then
	print_usage
	exit 1
fi

case "$1" in
	native)
		mkdir -p build
		cd build
		cmake ../
		make -j4
		cd ../
		;;

	32)
		mkdir -p build32
		cd build32
		cmake -DCMAKE_TOOLCHAIN_FILE=../toolchains/arm-gnueabi.toolchain.cmake ../
		make -j4
		cd ../
		;;

	64)
		mkdir -p build64
		cd build64
		cmake -DCMAKE_TOOLCHAIN_FILE=../toolchains/aarch64-gnu.toolchain.cmake ../
		make -j4
		cd ../
		;;

	both)
		mkdir -p build32
		cd build32
		cmake -DCMAKE_TOOLCHAIN_FILE=../toolchains/arm-gnueabi.toolchain.cmake ../
		make -j4
		cd ../
		mkdir -p build64
		cd build64
		cmake -DCMAKE_TOOLCHAIN_FILE=../toolchains/aarch64-gnu.toolchain.cmake ../
		make -j4
		cd ../
		;;
	*)
		print_usage
		exit 1
		;;
esac




