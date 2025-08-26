#include "websocket_server.hpp"
#include <iostream>
#include <sstream>
#include <random>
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

WebSocketServer::WebSocketServer(uint16_t port) 
    : port_(port)
    , running_(false)
    , server_socket_(-1) {
}

WebSocketServer::~WebSocketServer() {
    stop();
}

bool WebSocketServer::start() {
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
    server_thread_ = std::thread(&WebSocketServer::run_server_loop, this);
    
    return true;
}

void WebSocketServer::stop() {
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

void WebSocketServer::set_message_handler(MessageHandler handler) {
    message_handler_ = std::move(handler);
}

void WebSocketServer::set_connection_handler(ConnectionHandler handler) {
    connection_handler_ = std::move(handler);
}

void WebSocketServer::set_disconnection_handler(DisconnectionHandler handler) {
    disconnection_handler_ = std::move(handler);
}

void WebSocketServer::broadcast(const WebSocketMessage& message) {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    message_queue_.push(message);
    queue_cv_.notify_one();
}

void WebSocketServer::send_to_session(const std::string& session_id, const WebSocketMessage& message) {
    std::lock_guard<std::mutex> lock(connections_mutex_);
    auto it = connections_.find(session_id);
    if (it != connections_.end() && it->second.active) {
        std::string frame = create_websocket_frame(message);
        send(it->second.socket, frame.c_str(), frame.length(), 0);
    }
}

size_t WebSocketServer::get_connection_count() const {
    std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(connections_mutex_));
    return connections_.size();
}

bool WebSocketServer::is_session_connected(const std::string& session_id) const {
    std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(connections_mutex_));
    auto it = connections_.find(session_id);
    return it != connections_.end() && it->second.active;
}

void WebSocketServer::run_server_loop() {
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
        
        std::thread(&WebSocketServer::handle_client_connection, this, client_socket, std::string(client_ip)).detach();
    }
}

void WebSocketServer::handle_client_connection(int client_socket, const std::string& client_ip) {
    char buffer[4096];
    int bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);
    
    if (bytes_received > 0) {
        buffer[bytes_received] = '\0';
        
        // Perform WebSocket handshake
        if (perform_websocket_handshake(client_socket, buffer)) {
            std::string session_id = generate_websocket_key();
            
            // Add connection
            {
                std::lock_guard<std::mutex> lock(connections_mutex_);
                Connection& conn = connections_[session_id];
                conn.socket = client_socket;
                conn.session_id = session_id;
                conn.client_ip = client_ip;
                        conn.connected_at = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
                conn.active = true;
            }
            
            if (connection_handler_) {
                connection_handler_(session_id);
            }
            
            // Handle WebSocket frames
            while (running_) {
                bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);
                if (bytes_received <= 0) break;
                
                buffer[bytes_received] = '\0';
                handle_websocket_frame(client_socket, session_id);
            }
            
            // Cleanup
            close_connection(session_id);
            if (disconnection_handler_) {
                disconnection_handler_(session_id);
            }
        }
    }
    
#ifdef _WIN32
    closesocket(client_socket);
#else
    close(client_socket);
#endif
}

void WebSocketServer::handle_websocket_frame(int socket, const std::string& session_id) {
    // Basic WebSocket frame handling
    // In a production implementation, this would parse the WebSocket protocol properly
    if (message_handler_) {
        message_handler_(session_id, "message");
    }
}

void WebSocketServer::close_connection(const std::string& session_id) {
    std::lock_guard<std::mutex> lock(connections_mutex_);
    auto it = connections_.find(session_id);
    if (it != connections_.end()) {
        if (it->second.socket != -1) {
#ifdef _WIN32
            closesocket(it->second.socket);
#else
            close(it->second.socket);
#endif
        }
        connections_.erase(it);
    }
}

bool WebSocketServer::perform_websocket_handshake(int socket, const std::string& request) {
    // Extract WebSocket key from request
    std::istringstream stream(request);
    std::string line;
    std::string websocket_key;
    
    while (std::getline(stream, line)) {
        if (line.find("Sec-WebSocket-Key:") != std::string::npos) {
            size_t pos = line.find(':');
            if (pos != std::string::npos) {
                websocket_key = line.substr(pos + 1);
                websocket_key.erase(0, websocket_key.find_first_not_of(" \t\r"));
                break;
            }
        }
    }
    
    if (websocket_key.empty()) {
        return false;
    }
    
    // Create accept key
    std::string accept_key = create_accept_key(websocket_key);
    
    // Send handshake response
    std::ostringstream response;
    response << "HTTP/1.1 101 Switching Protocols\r\n";
    response << "Upgrade: websocket\r\n";
    response << "Connection: Upgrade\r\n";
    response << "Sec-WebSocket-Accept: " << accept_key << "\r\n";
    response << "\r\n";
    
    std::string response_str = response.str();
    send(socket, response_str.c_str(), response_str.length(), 0);
    
    return true;
}

std::string WebSocketServer::create_websocket_frame(const WebSocketMessage& message) {
    // Basic WebSocket frame creation
    // In a production implementation, this would create proper WebSocket frames
    std::ostringstream frame;
    frame << (char)0x81; // FIN + text frame
    frame << (char)message.data.length(); // Payload length
    frame << message.data;
    return frame.str();
}

bool WebSocketServer::parse_websocket_frame(const std::string& frame, WebSocketMessage& message) {
    // Basic WebSocket frame parsing
    // In a production implementation, this would parse proper WebSocket frames
    if (frame.length() < 2) return false;
    
    message.data = frame.substr(2);
    message.timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    
    return true;
}

std::string WebSocketServer::generate_websocket_key() {
    static std::random_device rd;
    static std::mt19937 gen(rd());
    static std::uniform_int_distribution<> dis(0, 15);
    
    const char* hex_chars = "0123456789abcdef";
    std::string key;
    for (int i = 0; i < 16; ++i) {
        key += hex_chars[dis(gen)];
    }
    return key;
}

std::string WebSocketServer::create_accept_key(const std::string& client_key) {
    // In a production implementation, this would perform proper SHA1 + base64 encoding
    // For now, return a simple response
    return client_key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
}

std::string WebSocketServer::base64_encode(const std::string& input) {
    // Placeholder implementation
    return input;
}

std::string WebSocketServer::sha1_hash(const std::string& input) {
    // Placeholder implementation
    return input;
}

} // namespace orderbook
