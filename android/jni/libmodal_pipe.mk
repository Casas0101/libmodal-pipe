##############################################################################
#  Copyright 2020 ModalAI Inc.
#
#  Redistribution and use in source and binary forms, with or without
#  modification, are permitted provided that the following conditions are met:
#
#  1. Redistributions of source code must retain the above copyright notice,
#     this list of conditions and the following disclaimer.
#
#  2. Redistributions in binary form must reproduce the above copyright notice,
#     this list of conditions and the following disclaimer in the documentation
#     and/or other materials provided with the distribution.
#
#  3. Neither the name of the copyright holder nor the names of its contributors
#     may be used to endorse or promote products derived from this software
#     without specific prior written permission.
#
#  4. The Software is used solely in conjunction with devices provided by
#     ModalAI Inc.
#
#  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
#  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
#  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
#  ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
#  LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
#  CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
#  SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
#  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
#  CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
#  ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
#  POSSIBILITY OF SUCH DAMAGE.
##############################################################################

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



