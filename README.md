# voxl-hello-server

This is a "hello world" for a named pipe server/client service. voxl-vision-px4, voxl-hello-server, and voxl-cam-server are all based on this.

To use, go through every file with and replace "voxl-hello" with whatever your desired name is. This can be done with find and sed. For example, to transform this template to be "voxl-cam-server" execute the following:

```bash
export NEWNAME=voxl-cam
find . \( -type d -name .git -prune \) -o -type f -print0 | xargs -0 sed -i "s/voxl-hello/${NEWNAME}/g"
find . \( -type d -name .git -prune \) -o -name "*voxl-hello*" -type f -print | sed -e "p;s/voxl-hello/${NEWNAME}/" | xargs -n2 mv
```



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
~/git/voxl-hello-server$ voxl-docker -i voxl-emulator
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
~/git/voxl-hello-server$ ./make_ipk.sh

Package Name:  voxl-hello-server
version Number:  0.0.1
ar: creating voxl-hello-server_0.0.1_8x96.ipk

DONE
```

This will make a new voxl-hello-server_x.x.x.ipk file in your working directory. The name and version number came from the ipk/control/control file. If you are updating the package version, edit it there.


## Deploy to VOXL

You can now push the ipk package to the VOXL and install with opkg however you like. To do this over ADB, you may use the included helper script: install_on_voxl.sh. Do this outside of docker as your docker image probably doesn't have usb permissions for ADB.

```bash
~/git/voxl-hello-server$ ./install_on_voxl.sh
pushing voxl-hello-server_0.0.1_8x96.ipk to target
searching for ADB device
adb device found
voxl-hello-server_0.0.1_8x96.ipk: 1 file pushed. 2.1 MB/s (51392 bytes in 0.023s)
Removing package voxl-hello-server from root...
Installing voxl-hello-server (0.0.1) on root.
Configuring voxl-hello-server

Done installing voxl-hello-server
```

