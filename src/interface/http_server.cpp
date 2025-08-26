#include "http_server.hpp"
#include <iostream>
#include <sstream>
#include <fstream>
#include <algorithm>
#include <cstring>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#endif

namespace orderbook {

HTTPServer::HTTPServer(uint16_t port) 
    : port_(port)
    , static_files_path_("./web")
    , max_connections_(100)
    , running_(false)
    , server_socket_(-1)
    , active_connections_(0) {
}

HTTPServer::~HTTPServer() {
    stop();
}

bool HTTPServer::start() {
    if (running_) return true;
    
#ifdef _WIN32
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        return false;
    }
#endif
    
    server_socket_ = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket_ == -1) {
        return false;
    }
    
    int opt = 1;
    setsockopt(server_socket_, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt));
    
    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port_);
    
    if (bind(server_socket_, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        return false;
    }
    
    if (listen(server_socket_, 10) < 0) {
        return false;
    }
    
    running_ = true;
    server_thread_ = std::thread(&HTTPServer::run_server_loop, this);
    
    return true;
}

void HTTPServer::stop() {
    if (!running_) return;
    
    running_ = false;
    
#ifdef _WIN32
    if (server_socket_ != -1) {
        closesocket(server_socket_);
        server_socket_ = -1;
    }
    WSACleanup();
#else
    if (server_socket_ != -1) {
        close(server_socket_);
        server_socket_ = -1;
    }
#endif
    
    if (server_thread_.joinable()) {
        server_thread_.join();
    }
}

void HTTPServer::set_request_handler(RequestHandler handler) {
    request_handler_ = std::move(handler);
}

void HTTPServer::set_static_files_path(const std::string& path) {
    static_files_path_ = path;
}

void HTTPServer::set_max_connections(size_t max) {
    max_connections_ = max;
}

void HTTPServer::run_server_loop() {
    while (running_) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        
        int client_socket = accept(server_socket_, (struct sockaddr*)&client_addr, &client_len);
        if (client_socket < 0) {
            if (running_) continue;
            break;
        }
        
        char client_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
        
        if (active_connections_ < max_connections_) {
            active_connections_++;
            std::thread(&HTTPServer::handle_client_connection, this, client_socket, std::string(client_ip)).detach();
        } else {
            close_connection(client_socket);
        }
    }
}

void HTTPServer::handle_client_connection(int client_socket, const std::string& client_ip) {
    char buffer[4096];
    int bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);
    
    if (bytes_received > 0) {
        buffer[bytes_received] = '\0';
        
        HTTPRequest request;
        if (parse_request(buffer, request)) {
            request.client_ip = client_ip;
            
            HTTPResponse response;
            if (request_handler_) {
                request_handler_(request, response);
            }
            
            std::string response_str = create_response(response);
            send(client_socket, response_str.c_str(), response_str.length(), 0);
        }
    }
    
    close_connection(client_socket);
    active_connections_--;
}

void HTTPServer::close_connection(int socket) {
#ifdef _WIN32
    closesocket(socket);
#else
    close(socket);
#endif
}

bool HTTPServer::parse_request(const std::string& raw_request, HTTPRequest& request) {
    std::istringstream stream(raw_request);
    std::string line;
    
    // Parse first line (method, path, query)
    if (std::getline(stream, line)) {
        std::istringstream line_stream(line);
        line_stream >> request.method >> request.path;
        
        // Extract query string
        size_t query_pos = request.path.find('?');
        if (query_pos != std::string::npos) {
            request.query_string = request.path.substr(query_pos + 1);
            request.path = request.path.substr(0, query_pos);
        }
    }
    
    // Parse headers
    while (std::getline(stream, line) && line != "\r" && !line.empty()) {
        size_t colon_pos = line.find(':');
        if (colon_pos != std::string::npos) {
            std::string key = line.substr(0, colon_pos);
            std::string value = line.substr(colon_pos + 1);
            
            // Remove leading whitespace and \r
            value.erase(0, value.find_first_not_of(" \t\r"));
            request.headers[key] = value;
        }
    }
    
    // Parse body
    std::string body;
    while (std::getline(stream, line)) {
        body += line + "\n";
    }
    request.body = body;
    
    return true;
}

std::string HTTPServer::create_response(const HTTPResponse& response) {
    std::ostringstream oss;
    
    oss << "HTTP/1.1 " << response.status_code << " " << response.status_text << "\r\n";
    
    // Add headers
    for (const auto& header : response.headers) {
        oss << header.first << ": " << header.second << "\r\n";
    }
    
    if (!response.content_type.empty()) {
        oss << "Content-Type: " << response.content_type << "\r\n";
    }
    
    oss << "Content-Length: " << response.body.length() << "\r\n";
    oss << "\r\n";
    oss << response.body;
    
    return oss.str();
}

std::string HTTPServer::get_mime_type(const std::string& filename) {
    std::string ext = filename.substr(filename.find_last_of('.') + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    
    if (ext == "html" || ext == "htm") return "text/html";
    if (ext == "css") return "text/css";
    if (ext == "js") return "application/javascript";
    if (ext == "json") return "application/json";
    if (ext == "png") return "image/png";
    if (ext == "jpg" || ext == "jpeg") return "image/jpeg";
    if (ext == "gif") return "image/gif";
    if (ext == "ico") return "image/x-icon";
    
    return "text/plain";
}

bool HTTPServer::serve_static_file(const std::string& path, HTTPResponse& response) {
    std::string full_path = static_files_path_ + "/" + path;
    
    std::ifstream file(full_path, std::ios::binary);
    if (!file.is_open()) {
        return false;
    }
    
    std::stringstream buffer;
    buffer << file.rdbuf();
    
    response.body = buffer.str();
    response.content_type = get_mime_type(path);
    response.status_code = 200;
    response.status_text = "OK";
    
    return true;
}

} // namespace orderbook
