# voxl-imu-server

dependencies:
* libvoxl_io

This README covers building this package.


## Build Instructions

1) prerequisite: voxl-emulator docker image >= v1.1

Follow the instructions here:

https://gitlab.com/voxl-public/voxl-docker


2) load the git submodule(s).

```bash
git submodule update --init --recursive
```

3) Launch Docker and make sure this project directory is mounted inside the Docker.

```bash
~/git/voxl-imu-server$ voxl-docker -i voxl-emulator
bash-4.3$ ls
README.md   build.sh  install_deps_in_docker.sh  ipk       src
build-deps  clean.sh  install_on_voxl.sh         make_package.sh
```

4) Compile inside the docker

```bash
bash-4.3$ ./build.sh
```

5) Make an ipk package either outside of docker.

```bash
~/git/voxl-imu-server$ ./make_ipk.sh

Package Name:  voxl-imu-server
version Number:  0.0.1
ar: creating voxl-imu-server_0.0.1_8x96.ipk

DONE
```

This will make a new voxl-imu-server_x.x.x.ipk file in your working directory. The name and version number came from the ipk/control/control file. If you are updating the package version, edit it there.


## Deploy to VOXL

You can now push the ipk package to the VOXL and install with opkg however you like. To do this over ADB, you may use the included helper script: install_on_voxl.sh. Do this outside of docker as your docker image probably doesn't have usb permissions for ADB.

```bash
~/git/voxl-imu-server$ ./install_on_voxl.sh
pushing voxl-imu-server_0.0.1_8x96.ipk to target
searching for ADB device
adb device found
voxl-imu-server_0.0.1_8x96.ipk: 1 file pushed. 2.1 MB/s (51392 bytes in 0.023s)
Removing package voxl-imu-server from root...
Installing voxl-imu-server (0.0.1) on root.
Configuring voxl-imu-server

Done installing voxl-imu-server
```

