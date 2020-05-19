# libvoxl_pipe

This is a library to support named-pipe communication between a local server and multiple local clients. This is used for the voxl-imu-server.

To test and demonstrate its function, this includes an example "voxl-hello-server" and "voxl-hello-client" that can be tried for fun. The server simple sends "hello" to the client once a second. This can be used to test the pipe behavior of multiple clients starting and stopping.


## Build Instructions

1) prerequisite: voxl-emulator docker image >= v1.1

Follow the instructions here:

https://gitlab.com/voxl-public/voxl-docker


2) Launch the voxl-emulator docker and make sure this project directory is mounted inside the Docker.

```bash
~/git/libvoxl_pipe$ voxl-docker -i voxl-emulator
bash-4.3$ ls
build.sh   clean.sh        example             ipk      LICENSE          README.md
CHANGELOG  CMakeLists.txt  install_on_voxl.sh  library  make_package.sh
```

3) Compile inside the docker

```bash
bash-4.3$ ./build.sh
```

5) Make an ipk package while still inside the docker.

```bash
~/git/libvoxl_pipe$ ./make_ipk.sh

Package Name:  libvoxl_pipe
version Number:  0.9.0
ar: creating libvoxl_pipe_0.9.0_8x96.ipk

DONE
```

This will make a new libvoxl_pipe_x.x.x.ipk file in your working directory. The name and version number came from the ipk/control/control file. If you are updating the package version, edit it there.


## Deploy to VOXL

You can now push the ipk package to the VOXL and install with opkg however you like. To do this over ADB, you may use the included helper script: install_on_voxl.sh. Do this OUTSIDE of docker as your docker image probably doesn't have usb permissions for ADB.

```bash
~/git/libvoxl_pipe$ ./install_on_voxl.sh
pushing libvoxl_pipe_0.0.1_8x96.ipk to target
searching for ADB device
adb device found
libvoxl_pipe_0.9.0_8x96.ipk: 1 file pushed. 2.1 MB/s (51392 bytes in 0.023s)
Removing package libvoxl_pipe from root...
Installing libvoxl_pipe (0.0.1) on root.
Configuring libvoxl_pipe

Done installing libvoxl_pipe
```

