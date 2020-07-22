
LOCAL_PATH:= $(call my-dir)
LIBVOXL_PIPE_ROOT_REL:= ../..
LIBVOXL_PIPE_ROOT_ABS:= $(LOCAL_PATH)/../..

# libusb

include $(CLEAR_VARS)

LIBVOXL_PIPE_ROOT_REL:= ../..
LIBVOXL_PIPE_ROOT_ABS:= $(LOCAL_PATH)/../..

LOCAL_SRC_FILES := \
  $(LIBVOXL_PIPE_ROOT_ABS)/library/src/server.c \
  $(LIBVOXL_PIPE_ROOT_ABS)/library/src/sink.c \
  $(LIBVOXL_PIPE_ROOT_ABS)/library/src/client.c

LOCAL_C_INCLUDES += \
  $(LIBVOXL_PIPE_ROOT_ABS)/library/include

LOCAL_EXPORT_C_INCLUDES := \
  $(LIBVOXL_PIPE_ROOT_ABS)/include


# LOCAL_CFLAGS := -I{LIBVOXL_PIPE_ROOT_REL}../full_android_build/include/
LOCAL_LDLIBS := -llog 
# LOCAL_LDFLAGS := -L${LIBVOXL_PIPE_ROOT_ABS}/../full_android_build/lib/

LOCAL_MODULE := libvoxl_pipe

include $(BUILD_SHARED_LIBRARY)



