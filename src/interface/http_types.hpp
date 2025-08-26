#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace orderbook {

/**
 * @brief HTTP Request structure
 */
struct HTTPRequest {
    std::string method;
    std::string path;
    std::string version;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
    std::string query_string;
    std::string client_ip;
    
    HTTPRequest() = default;
    HTTPRequest(HTTPRequest&&) = default;
    HTTPRequest(const HTTPRequest&) = default;
    HTTPRequest& operator=(HTTPRequest&&) = default;
    HTTPRequest& operator=(const HTTPRequest&) = default;
};

/**
 * @brief HTTP Response structure
 */
struct HTTPResponse {
    int status_code;
    std::string status_text;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
    std::string content_type;
    
    HTTPResponse() : status_code(200), status_text("OK"), content_type("text/html") {}
    HTTPResponse(int code, const std::string& text) : status_code(code), status_text(text), content_type("text/html") {}
    HTTPResponse(HTTPResponse&&) = default;
    HTTPResponse(const HTTPResponse&) = default;
    HTTPResponse& operator=(HTTPResponse&&) = default;
    HTTPResponse& operator=(const HTTPResponse&) = default;
};

} // namespace orderbook
