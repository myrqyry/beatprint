#pragma once
#include <curl/curl.h>
namespace jkps {
inline bool initialize_curl(){
  static const bool ok=curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK;
  return ok;
}
}
