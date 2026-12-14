#pragma once
// HTTPS client stand-in: serves `httpServer.body` for every request.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>

#include "esp_err.h"

enum esp_http_client_method_t { HTTP_METHOD_GET, HTTP_METHOD_POST };
struct esp_http_client_config_t {
    const char *url = nullptr;
    esp_http_client_method_t method = HTTP_METHOD_GET;
    int timeout_ms = 0, buffer_size = 0, buffer_size_tx = 0;
    esp_err_t (*crt_bundle_attach)(void *) = nullptr;
};

struct HttpServerMock {
    int status = 200;
    bool sendContentLength = true;
    std::string body;
    std::string lastUrl;
    int initCalls = 0;
    size_t offset = 0;
};
inline HttpServerMock httpServer;

struct HttpClientMock {};
using esp_http_client_handle_t = HttpClientMock *;
inline HttpClientMock httpClient;

inline esp_http_client_handle_t esp_http_client_init(
    const esp_http_client_config_t *config) {
    ++httpServer.initCalls;
    httpServer.lastUrl = config->url;
    httpServer.offset = 0;
    return &httpClient;
}
inline esp_err_t esp_http_client_set_header(esp_http_client_handle_t,
                                            const char *, const char *) {
    return ESP_OK;
}
inline esp_err_t esp_http_client_open(esp_http_client_handle_t, int) {
    return ESP_OK;
}
inline int esp_http_client_write(esp_http_client_handle_t, const char *,
                                 int size) {
    return size;
}
inline int64_t esp_http_client_fetch_headers(esp_http_client_handle_t) {
    return httpServer.sendContentLength
               ? static_cast<int64_t>(httpServer.body.size())
               : -1;
}
inline int esp_http_client_get_status_code(esp_http_client_handle_t) {
    return httpServer.status;
}
inline int esp_http_client_read(esp_http_client_handle_t, char *buffer,
                                int size) {
    const size_t count = std::min<size_t>(
        static_cast<size_t>(size) < 1000 ? size : 1000,
        httpServer.body.size() - httpServer.offset);
    std::memcpy(buffer, httpServer.body.data() + httpServer.offset, count);
    httpServer.offset += count;
    return static_cast<int>(count);
}
inline esp_err_t esp_http_client_close(esp_http_client_handle_t) {
    return ESP_OK;
}
inline esp_err_t esp_http_client_cleanup(esp_http_client_handle_t) {
    return ESP_OK;
}
