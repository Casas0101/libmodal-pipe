################################################################################
# Copyright 2022 ModalAI Inc.
#
# This library is free software; you can redistribute it and/or
# modify it under the terms of the GNU Lesser General Public
# License as published by the Free Software Foundation; either
# version 3 of the License, or (at your option) any later version.
#
# This library is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
# Lesser General Public License for more details.
################################################################################

LOCAL_PATH:= $(call my-dir)
LIBMODAL_PIPE_ROOT_REL:= ../..
LIBMODAL_PIPE_ROOT_ABS:= $(LOCAL_PATH)/../..


include $(CLEAR_VARS)

LIBMODAL_PIPE_ROOT_REL:= ../..
LIBMODAL_PIPE_ROOT_ABS:= $(LOCAL_PATH)/../..

LOCAL_SRC_FILES := \
  $(LIBMODAL_PIPE_ROOT_ABS)/library/src/server.c \
  $(LIBMODAL_PIPE_ROOT_ABS)/library/src/sink.c \
  $(LIBMODAL_PIPE_ROOT_ABS)/library/src/client.c \
  $(LIBMODAL_PIPE_ROOT_ABS)/library/src/common.c \
  $(LIBMODAL_PIPE_ROOT_ABS)/library/src/misc.c \
  $(LIBMODAL_PIPE_ROOT_ABS)/library/src/interfaces.c \
  $(LIBMODAL_PIPE_ROOT_ABS)/library/src/start_stop.c 

LOCAL_C_INCLUDES += \
  $(LIBMODAL_PIPE_ROOT_ABS)/library/include \
  $(LIBMODAL_PIPE_ROOT_ABS)/../android_build/include \
  $(LIBMODAL_PIPE_ROOT_ABS)/../../android_build/include

LOCAL_EXPORT_C_INCLUDES := \
  $(LIBMODAL_PIPE_ROOT_ABS)/include


LOCAL_LDLIBS := -L$(LIBMODAL_PIPE_ROOT_ABS)/../android_build/lib/ -L$(LIBMODAL_PIPE_ROOT_ABS)/../../android_build/lib/ -llog -lmodal_json


LOCAL_MODULE := libmodal_pipe

include $(BUILD_SHARED_LIBRARY)



