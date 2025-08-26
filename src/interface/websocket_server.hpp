#pragma once

#include <string>
#include <functional>
#include <unordered_map>
#include <memory>
#include <thread>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <queue>
#include "websocket_types.hpp"

namespace orderbook {

// Forward declarations
struct WebSocketMessage;

/**
 * @brief WebSocket Server for real-time communication
 */
class WebSocketServer {
public:
    using MessageHandler = std::function<void(const std::string&, const std::string&)>;
    using ConnectionHandler = std::function<void(const std::string&)>;
    using DisconnectionHandler = std::function<void(const std::string&)>;
    
    WebSocketServer(uint16_t port = 8081);
    ~WebSocketServer();
    
    // Server control
    bool start();
    void stop();
    bool is_running() const { return running_; }
    
    // Event handling
    void set_message_handler(MessageHandler handler);
    void set_connection_handler(ConnectionHandler handler);
    void set_disconnection_handler(DisconnectionHandler handler);
    
    // Message broadcasting
    void broadcast(const WebSocketMessage& message);
    void send_to_session(const std::string& session_id, const WebSocketMessage& message);
    
    // Connection management
    size_t get_connection_count() const;
    bool is_session_connected(const std::string& session_id) const;
    
private:
    uint16_t port_;
    
    std::atomic<bool> running_;
    std::thread server_thread_;
    
    // Event handlers
    MessageHandler message_handler_;
    ConnectionHandler connection_handler_;
    DisconnectionHandler disconnection_handler_;
    
    // Connection state
    struct Connection {
        int socket;
        std::string session_id;
        std::string client_ip;
        uint64_t connected_at;
        uint64_t last_ping;
        bool active;
        
        Connection() : socket(-1), connected_at(0), last_ping(0), active(false) {}
    };
    
    std::unordered_map<std::string, Connection> connections_;
    std::mutex connections_mutex_;
    
    // Message queue
    std::queue<WebSocketMessage> message_queue_;
    std::mutex queue_mutex_;
    std::condition_variable queue_cv_;
    
    // Server state
    int server_socket_;
    
    // Internal methods
    void run_server_loop();
    void handle_client_connection(int client_socket, const std::string& client_ip);
    void handle_websocket_frame(int socket, const std::string& session_id);
    void close_connection(const std::string& session_id);
    
    // WebSocket protocol
    bool perform_websocket_handshake(int socket, const std::string& request);
    std::string create_websocket_frame(const WebSocketMessage& message);
    bool parse_websocket_frame(const std::string& frame, WebSocketMessage& message);
    
    // Utility methods
    std::string generate_websocket_key();
    std::string create_accept_key(const std::string& client_key);
    std::string base64_encode(const std::string& input);
    std::string sha1_hash(const std::string& input);
};

} // namespace orderbook
