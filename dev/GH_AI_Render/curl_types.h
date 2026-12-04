/* Minimal libcurl types and constants for GH AI Render.
   Used with LoadLibrary/GetProcAddress — no .lib dependency.
   Only defines what the add-on actually uses. */
#ifndef CURL_TYPES_H
#define CURL_TYPES_H

#include <stddef.h>

/* Opaque handle type */
typedef struct Curl_easy CURL;

/* Return codes */
typedef enum {
    CURLE_OK = 0,
    CURLE_COULDNT_CONNECT = 7,
    CURLE_TIMEOUT = 28,
    CURLE_HTTP_RETURNED_ERROR = 60,
    CURLE_WRITE_ERROR = 23,
    CURLE_SSL_CONNECT_ERROR = 35,
    CURLE_SSL_PEER_CERTIFICATE = 60,
    CURLE_GOT_NOTHING = 52,
    CURLE_OPERATION_TIMEDOUT = 28,
    CURLE_RECV_ERROR = 56,
    CURLE_SEND_ERROR = 57
} CURLcode;

/* Options for curl_easy_setopt */
typedef enum {
    CURLOPT_URL = 10002,
    CURLOPT_POST = 47,
    CURLOPT_POSTFIELDS = 10015,
    CURLOPT_POSTFIELDSIZE = 60,
    CURLOPT_HTTPHEADER = 10023,
    CURLOPT_TIMEOUT = 13,
    CURLOPT_CONNECTTIMEOUT = 78,
    CURLOPT_WRITEFUNCTION = 20011,
    CURLOPT_WRITEDATA = 1,
    CURLOPT_SSL_VERIFYPEER = 64,
    CURLOPT_SSL_VERIFYHOST = 81,
    CURLOPT_HTTP_VERSION = 84,
    CURLOPT_USERAGENT = 10018,
    CURLOPT_FOLLOWLOCATION = 52,
    CURLOPT_MAXREDIRS = 68
} CURLoption;

/* Info for curl_easy_getinfo */
typedef enum {
    CURLINFO_HTTP_CODE = 2097157
} CURLINFO;

/* Global init flags */
#define CURL_GLOBAL_ALL   6
#define CURL_GLOBAL_SSL   2
#define CURL_GLOBAL_WIN32 4

#endif /* CURL_TYPES_H */