#pragma once

#include <string>
#include <functional>
#include <unordered_map>
#include <memory>
#include <thread>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include "http_types.hpp"

namespace orderbook {

// Forward declarations
struct HTTPRequest;
struct HTTPResponse;

/**
 * @brief HTTP Server for serving web dashboard
 */
class HTTPServer {
public:
    using RequestHandler = std::function<void(const HTTPRequest&, HTTPResponse&)>;
    
    HTTPServer(uint16_t port = 8080);
    ~HTTPServer();
    
    // Server control
    bool start();
    void stop();
    bool is_running() const { return running_; }
    
    // Request handling
    void set_request_handler(RequestHandler handler);
    
    // Configuration
    void set_static_files_path(const std::string& path);
    void set_max_connections(size_t max);
    
private:
    uint16_t port_;
    std::string static_files_path_;
    size_t max_connections_;
    
    std::atomic<bool> running_;
    std::thread server_thread_;
    
    RequestHandler request_handler_;
    
    // Server state
    int server_socket_;
    std::atomic<size_t> active_connections_;
    std::mutex connections_mutex_;
    
    // Internal methods
    void run_server_loop();
    void handle_client_connection(int client_socket, const std::string& client_ip);
    void close_connection(int socket);
    
    // Utility methods
    bool parse_request(const std::string& raw_request, HTTPRequest& request);
    std::string create_response(const HTTPResponse& response);
    std::string get_mime_type(const std::string& filename);
    bool serve_static_file(const std::string& path, HTTPResponse& response);
};

} // namespace orderbook
