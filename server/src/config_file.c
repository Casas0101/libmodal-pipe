/*******************************************************************************
 * Copyright 2020 ModalAI Inc.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * 4. The Software is used solely in conjunction with devices provided by
 *    ModalAI Inc.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 ******************************************************************************/

#include <stdio.h>
#include <string.h>
#include <stdlib.h> // for malloc free
#include <unistd.h> // for access()

#include "cJSON.h"
#include "config_file.h"


static cJSON* json_parent; // top level cJSON object, head of linked list
static int file_needs_rewriting=0;


#define PARSE_BOOL(name)                                                                            \
    entry = cJSON_GetObjectItem(json_parent, #name);                                                \
    if(entry==NULL){                                                                                \
        fprintf(stderr, "WARNING, config file missing " #name ", adding default value to file\n");  \
        if(cJSON_AddBoolToObject(json_parent, #name, name)==NULL){                                  \
            fprintf(stderr, "ERROR, could not add " #name " to JSON\n");                            \
            return -1;                                                                              \
        }                                                                                           \
        file_needs_rewriting=1;                                                                     \
    }                                                                                               \
    else if(!cJSON_IsBool(entry)){                                                                  \
        fprintf(stderr, "ERROR parsing config file, " #name ", should be a boolean\n");             \
        return -1;                                                                                  \
    }                                                                                               \
    else{                                                                                           \
        if(cJSON_IsFalse(entry)) name=0;                                                            \
        else name=1;                                                                                \
    }                                                                                               \

#define PARSE_INT(name)                                                                             \
    entry = cJSON_GetObjectItem(json_parent, #name);                                                \
    if(entry==NULL){                                                                                \
        fprintf(stderr, "WARNING, config file missing " #name ", adding default value to file\n");  \
        if(cJSON_AddNumberToObject(json_parent, #name, name)==NULL){                                \
            fprintf(stderr, "ERROR, could not add " #name " to JSON\n");                            \
            return -1;                                                                              \
        }                                                                                           \
        file_needs_rewriting=1;                                                                     \
    }                                                                                               \
    else if(!cJSON_IsNumber(entry)){                                                                \
        fprintf(stderr, "ERROR parsing config file, " #name ", should be an integer\n");            \
        return -1;                                                                                  \
    }                                                                                               \
    else{                                                                                           \
        name=entry->valueint;                                                                       \
    }                                                                                               \

#define PARSE_DOUBLE(name)                                                                          \
    entry = cJSON_GetObjectItem(json_parent, #name);                                                \
    if(entry==NULL){                                                                                \
        fprintf(stderr, "WARNING, config file missing " #name ", adding default value to file\n");  \
        if(cJSON_AddNumberToObject(json_parent, #name, name)==NULL){                                \
            fprintf(stderr, "ERROR, could not add " #name " to JSON\n");                            \
            return -1;                                                                              \
        }                                                                                           \
        file_needs_rewriting=1;                                                                     \
    }                                                                                               \
    else if(!cJSON_IsNumber(entry)){                                                                \
        fprintf(stderr, "ERROR parsing config file, " #name ", should be a float\n");               \
        return -1;                                                                                  \
    }                                                                                               \
    else{                                                                                           \
        name=entry->valuedouble;                                                                    \
    }                                                                                               \

#define PARSE_STRING(name)                                                                          \
    entry = cJSON_GetObjectItem(json_parent, #name);                                                \
    if(entry==NULL){                                                                                \
        fprintf(stderr, "WARNING, config file missing " #name ", adding default value to file\n");  \
        if(cJSON_AddStringToObject(json_parent, #name, name)==NULL){                                \
            fprintf(stderr, "ERROR, could not add " #name " to JSON\n");                            \
            return -1;                                                                              \
        }                                                                                           \
        file_needs_rewriting=1;                                                                     \
    }                                                                                               \
    else if(!cJSON_IsString(entry)){                                                                \
        fprintf(stderr, "ERROR parsing config file, " #name ", should be a string\n");              \
        return -1;                                                                                  \
    }                                                                                               \
    else{                                                                                           \
        strcpy(name,entry->valuestring);                                                            \
    }                                                                                               \

#define PARSE_VEC3(name)                                                                            \
    entry = cJSON_GetObjectItem(json_parent, #name);                                                \
    if(entry==NULL){                                                                                \
        fprintf(stderr, "WARNING, config file missing " #name ", adding default value to file\n");  \
        cJSON* new_array = cJSON_CreateDoubleArray(name.d, 3);                                      \
        if(new_array==NULL){                                                                        \
            fprintf(stderr, "ERROR, could not add " #name " to JSON\n");                            \
            return -1;                                                                              \
        }                                                                                           \
        cJSON_AddItemToObject(json_parent, #name, new_array);                                       \
        file_needs_rewriting=1;                                                                     \
    }                                                                                               \
    else if(!cJSON_IsArray(entry)){                                                                 \
        fprintf(stderr, "ERROR parsing config file, " #name ", should be an array\n");              \
        return -1;                                                                                  \
    }                                                                                               \
    else if(cJSON_GetArraySize(entry)!=3){                                                          \
        fprintf(stderr, "ERROR parsing config file, " #name ", expected array length 3\n");         \
        return -1;                                                                                  \
    }                                                                                               \
    else{                                                                                           \
        for(int i=0; i<3; i++){                                                                     \
            name.d[i]=cJSON_GetArrayItem(entry, i)->valuedouble;                                    \
        }                                                                                           \
    }                                                                                               \

// this is for 3x3 matrix of doubles
#define PARSE_MATRIX33(name)                                                                        \
    entry = cJSON_GetObjectItem(json_parent, #name);                                                \
    if(entry==NULL){                                                                                \
        fprintf(stderr, "WARNING, config file missing " #name ", adding default value to file\n");  \
        cJSON* new_array = cJSON_CreateArray();                                                     \
        for(int i=0; i<3; i++) cJSON_AddItemToArray(new_array,cJSON_CreateDoubleArray(name.d[i],3));\
        cJSON_AddItemToObject(json_parent, #name, new_array);                                       \
        file_needs_rewriting=1;                                                                     \
    }                                                                                               \
    else if(!cJSON_IsArray(entry)){                                                                 \
        fprintf(stderr, "ERROR parsing config file, " #name ", should be an array\n");              \
        return -1;                                                                                  \
    }                                                                                               \
    else if(cJSON_GetArraySize(entry)!=3){                                                          \
        fprintf(stderr, "ERROR parsing config file, " #name ", expected 3x3 array \n");             \
        return -1;                                                                                  \
    }                                                                                               \
    else{                                                                                           \
        for(int i=0; i<3; i++){                                                                     \
            cJSON* row =cJSON_GetArrayItem(entry, i);                                               \
            if(cJSON_GetArraySize(row)!=3){                                                         \
                    fprintf(stderr, "ERROR parsing config file, " #name ", expected 3x3 array \n"); \
                    return -1;                                                                      \
            }                                                                                       \
            for(int j=0; j<3; j++){                                                                 \
                name.d[i][j]=cJSON_GetArrayItem(row, j)->valuedouble;                               \
            }                                                                                       \
        }                                                                                           \
    }                                                                                               \

#define REMOVE_OLD_FIELD(name)                                                                      \
    entry = cJSON_GetObjectItem(json_parent, #name);                                                \
    if(entry!=NULL){                                                                                \
        fprintf(stderr, "WARNING, config file field " #name " is deprecated, deleting now\n");      \
        cJSON_DeleteItemFromObject(json_parent,#name);                                              \
        file_needs_rewriting=1;                                                                     \
    }


// define all the "Extern" variables from config_file.h, defaults where possible
int sample_rate_hz = 500;
int lp_cutoff_freq_hz = 92;


int config_file_print(void)
{
    printf("\n");
    printf("=================================================================");
    printf("\n");
    printf("Parameters as loaded from config file:\n");
    printf("sample_rate_hz:                     %d\n", sample_rate_hz);
    printf("lp_cutoff_freq_hz                   %d\n", lp_cutoff_freq_hz);
    printf("=================================================================");
    printf("\n");
    return 0;
}



int config_file_load(void)
{
    FILE* fd = NULL;
    char* data = NULL;
    int len;
    cJSON* entry;       // tmp pointer to individual entries in the json file
    const char *error_ptr;

    printf("loading config file\n");

    // check file exists
    if(access( CONF_DIR CONF_FILE, F_OK ) == -1){
        fprintf(stderr,"ERROR, can't open config file " CONF_DIR CONF_FILE "\n");
        return -1;
    }
    // open for reading
    fd = fopen(CONF_DIR CONF_FILE, "r");
    if(fd==NULL){
        fprintf(stderr,"ERROR, can't open config file " CONF_DIR CONF_FILE "\n");
        fprintf(stderr,"Run voxl-configure-vision-px4\n");
        return -1;
    }
    // check how long the file is
    fseek(fd,0,SEEK_END);
    len=ftell(fd);
    if(len<=0){
        fprintf(stderr,"ERROR, config file is empty or unreadable\n");
        fclose(fd);
        return -1;
    }
    // allocate memory to hold the file data
    data=malloc(len);
    if(data==NULL){
        fprintf(stderr,"ERROR, failed to allocate %d bytes for config file data\n", len);
        fclose(fd);
        return -1;
    }
    // read data in
    fseek(fd,0,SEEK_SET);
    fread(data,1,len,fd);
    fclose(fd);
    // parse into cJSON linked list
    json_parent = cJSON_Parse(data);
    free(data);
    if(json_parent == NULL){
        error_ptr = cJSON_GetErrorPtr();
        if(error_ptr != NULL){
            fprintf(stderr, "Error parsing config file before: %s\n", error_ptr);
        }
        return -1;
    }


    ////////////////////////////////////////////////////////////////////////////
    // parse entries, adding in defaults where necessary
    // macros for the easy stuff, functions for harder stuff
    ////////////////////////////////////////////////////////////////////////////
    PARSE_INT(sample_rate_hz)
    PARSE_INT(lp_cutoff_freq_hz)


    ////////////////////////////////////////////////////////////////////////////
    // remove old fields from file
    ////////////////////////////////////////////////////////////////////////////
    // REMOVE_OLD_FIELD(en_mvl_video_stream)

    ////////////////////////////////////////////////////////////////////////////
    // write new contents to file if updated
    ////////////////////////////////////////////////////////////////////////////
    if(file_needs_rewriting){
        char* new_file_string = cJSON_Print(json_parent);
        if(new_file_string == NULL){
            fprintf(stderr, "ERROR, failed to write JSON data to string\n");
            return -1;
        }
        printf("Writing new file:\n");
        printf(new_file_string);
        printf("\n");
        // open for writing
        fd = fopen(CONF_DIR CONF_FILE, "w");
        if(fd==NULL){
            fprintf(stderr,"ERROR, can't open config file " CONF_DIR CONF_FILE " for writing\n");
            return -1;
        }
        if(fputs(new_file_string,fd)<0){
            fprintf(stderr, "ERROR writing new config file to disk\n");
            fclose(fd);
            return -1;
        }
        fclose(fd);
    }


    cJSON_Delete(json_parent);
    return config_file_print();
}

