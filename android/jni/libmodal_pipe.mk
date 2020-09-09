
LOCAL_PATH:= $(call my-dir)
LIBMODAL_PIPE_ROOT_REL:= ../..
LIBMODAL_PIPE_ROOT_ABS:= $(LOCAL_PATH)/../..

# libusb

include $(CLEAR_VARS)

LIBMODAL_PIPE_ROOT_REL:= ../..
LIBMODAL_PIPE_ROOT_ABS:= $(LOCAL_PATH)/../..

LOCAL_SRC_FILES := \
  $(LIBMODAL_PIPE_ROOT_ABS)/library/src/server.c \
  $(LIBMODAL_PIPE_ROOT_ABS)/library/src/sink.c \
  $(LIBMODAL_PIPE_ROOT_ABS)/library/src/client.c

LOCAL_C_INCLUDES += \
  $(LIBMODAL_PIPE_ROOT_ABS)/library/include

LOCAL_EXPORT_C_INCLUDES := \
  $(LIBMODAL_PIPE_ROOT_ABS)/include


# LOCAL_CFLAGS := -I{LIBMODAL_PIPE_ROOT_REL}../full_android_build/include/
LOCAL_LDLIBS := -llog 
# LOCAL_LDFLAGS := -L${LIBMODAL_PIPE_ROOT_ABS}/../full_android_build/lib/

LOCAL_MODULE := libmodal_pipe

include $(BUILD_SHARED_LIBRARY)



