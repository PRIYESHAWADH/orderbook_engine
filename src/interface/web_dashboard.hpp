#pragma once

#include <memory>
#include <string>
#include <vector>
#include <atomic>
#include <thread>
#include <mutex>
#include <unordered_map>
#include <functional>
#include <chrono>
#include <queue>

#include "../core/matching_engine.hpp"
#include "../core/order_book.hpp"
#include "../utils/logger.hpp"
#include "../utils/time_utils.hpp"
#include "http_server.hpp"
#include "websocket_server.hpp"

namespace orderbook {

// WebSocket and HTTP structures are now defined in separate header files

/**
 * @brief Web Dashboard Backend
 * 
 * Provides HTTP and WebSocket endpoints for:
 * - Real-time order book visualization
 * - Live trade updates
 * - Order management via REST API
 * - Performance monitoring
 * - Interactive trading interface
 */
class WebDashboard {
public:
    /**
     * @brief Constructor
     * @param matching_engine Reference to the matching engine
     * @param logger Reference to the logger
     * @param port HTTP server port
     */
    WebDashboard(std::shared_ptr<MatchingEngineManager> matching_engine,
                 std::shared_ptr<LoggerManager> logger,
                 uint16_t port = 8080);
    
    /**
     * @brief Destructor
     */
    ~WebDashboard();
    
    /**
     * @brief Start the web dashboard
     * @return True if started successfully
     */
    bool start();
    
    /**
     * @brief Stop the web dashboard
     */
    void stop();
    
    /**
     * @brief Check if dashboard is running
     * @return True if running
     */
    bool is_running() const { return running_.load(); }
    
    /**
     * @brief Get the server port
     * @return Port number
     */
    uint16_t get_port() const { return port_; }

private:
    // Core components
    std::shared_ptr<MatchingEngineManager> matching_engine_;
    std::shared_ptr<LoggerManager> logger_;
    std::shared_ptr<OrderBookManager> order_book_manager_;
    
    // Server configuration
    uint16_t port_;
    std::string host_;
    std::string static_files_path_;
    
    // Server state
    std::atomic<bool> running_;
    std::atomic<bool> should_stop_;
    std::thread server_thread_;
    std::thread websocket_thread_;
    
    // Server components
    std::unique_ptr<orderbook::HTTPServer> http_server_;
    std::unique_ptr<orderbook::WebSocketServer> websocket_server_;
    
    // Session management
    struct Session {
        std::string id;
        std::string client_ip;
        uint64_t created_at;
        uint64_t last_activity;
        std::vector<std::string> subscriptions;
        bool authenticated;
        
        Session() : created_at(0), last_activity(0), authenticated(false) {}
    };
    
    std::unordered_map<std::string, Session> sessions_;
    std::mutex sessions_mutex_;
    
    // WebSocket connections
    struct WebSocketConnection {
        std::string session_id;
        std::string client_ip;
        uint64_t connected_at;
        uint64_t last_ping;
        bool active;
        
        WebSocketConnection() : connected_at(0), last_ping(0), active(true) {}
    };
    
    std::unordered_map<std::string, WebSocketConnection> websocket_connections_;
    std::mutex websocket_mutex_;
    
    // Message queues
    std::queue<WebSocketMessage> broadcast_queue_;
    std::mutex broadcast_mutex_;
    std::condition_variable broadcast_cv_;
    
    // Statistics
    struct DashboardStats {
        std::atomic<uint64_t> http_requests{0};
        std::atomic<uint64_t> websocket_messages{0};
        std::atomic<uint64_t> active_sessions{0};
        std::atomic<uint64_t> active_connections{0};
        std::atomic<uint64_t> total_bytes_sent{0};
        std::atomic<uint64_t> total_bytes_received{0};
    } stats_;
    
    // Additional member variables for implementation
    std::unique_ptr<DashboardStats> stats_ptr_;
    std::unique_ptr<Logger> logger_ptr_;
    
    // Server methods
    void run_server();
    void run_websocket_server();
    void handle_http_request(const HTTPRequest& request, HTTPResponse& response);
    void handle_websocket_message(const std::string& session_id, const std::string& message);
    
    // HTTP route handlers
    void handle_get_order_book(const HTTPRequest& request, HTTPResponse& response);
    void handle_get_trades(const HTTPRequest& request, HTTPResponse& response);
    void handle_get_order_status(const HTTPRequest& request, HTTPResponse& response);
    void handle_place_order(const HTTPRequest& request, HTTPResponse& response);
    void handle_cancel_order(const HTTPRequest& request, HTTPResponse& response);
    void handle_modify_order(const HTTPRequest& request, HTTPResponse& response);
    void handle_get_statistics(const HTTPRequest& request, HTTPResponse& response);
    void handle_get_performance(const HTTPRequest& request, HTTPResponse& response);
    void handle_static_file(const HTTPRequest& request, HTTPResponse& response);
    void handle_websocket_upgrade(const HTTPRequest& request, HTTPResponse& response);
    
    // WebSocket handlers
    void handle_websocket_connection(const std::string& session_id);
    void handle_websocket_disconnection(const std::string& session_id);
    void handle_order_book_subscription(const std::string& session_id, const std::string& data);
    void handle_trade_subscription(const std::string& session_id, const std::string& data);
    void handle_order_status_subscription(const std::string& session_id, const std::string& data);
    void handle_ping(const std::string& session_id);
    void handle_pong(const std::string& session_id);
    
    // Data formatting
    std::string format_order_book_json(const OrderBook& book, size_t depth = 20);
    std::string format_trades_json(const std::vector<TradeExecution>& trades, size_t limit = 50);
    std::string format_order_json(const Order& order);
    std::string format_fill_report_json(const FillReport& fill);
    std::string format_statistics_json();
    std::string format_performance_json();
    
    // Utility methods
    std::string generate_session_id();
    std::string generate_websocket_key();
    bool validate_session(const std::string& session_id);
    void cleanup_expired_sessions();
    void cleanup_inactive_connections();
    
    // Additional methods for implementation
    void handle_client_connection(int client_socket, const std::string& client_ip);
    void close(int socket);
    bool parse_request(const std::string& raw_request, HTTPRequest& request);
    std::string create_response(const HTTPResponse& response);
    
    // Broadcasting
    void broadcast_message(const WebSocketMessage& message);
    void broadcast_to_subscribers(const std::string& subscription_type, const std::string& data);
    void send_to_session(const std::string& session_id, const WebSocketMessage& message);
    
    // Security
    bool validate_api_key(const std::string& api_key);
    bool validate_origin(const std::string& origin);
    std::string sanitize_input(const std::string& input);
    
    // Error handling
    HTTPResponse create_error_response(int status_code, const std::string& message);
    HTTPResponse create_json_response(const std::string& json_data);
    HTTPResponse create_cors_response(const HTTPResponse& response);
    
    // Thread safety
    mutable std::mutex stats_mutex_;
    mutable std::mutex config_mutex_;
};

// HTTP Server class is now defined in http_server.hpp

// WebSocket Server class is now defined in websocket_server.hpp

/**
 * @brief JSON Response Builder
 * 
 * Builds JSON responses for API endpoints
 */
class JSONResponseBuilder {
public:
    /**
     * @brief Create success response
     * @param data Response data
     * @param message Success message
     * @return JSON string
     */
    static std::string create_success_response(const std::string& data = "", const std::string& message = "Success");
    
    /**
     * @brief Create error response
     * @param error_code Error code
     * @param error_message Error message
     * @return JSON string
     */
    static std::string create_error_response(const std::string& error_code, const std::string& error_message);
    
    /**
     * @brief Create order book JSON
     * @param book Order book
     * @param depth Depth to show
     * @return JSON string
     */
    static std::string create_order_book_json(const OrderBook& book, size_t depth = 20);
    
    /**
     * @brief Create trades JSON
     * @param trades Vector of trades
     * @param limit Maximum number of trades
     * @return JSON string
     */
    static std::string create_trades_json(const std::vector<TradeExecution>& trades, size_t limit = 50);
    
    /**
     * @brief Create order JSON
     * @param order Order object
     * @return JSON string
     */
    static std::string create_order_json(const Order& order);
    
    /**
     * @brief Create statistics JSON
     * @param stats Statistics data
     * @return JSON string
     */
    static std::string create_statistics_json(const std::string& stats);

private:
    static std::string escape_json_string(const std::string& str);
    static std::string format_timestamp(uint64_t timestamp);
    static std::string format_price(Price price);
    static std::string format_quantity(Quantity quantity);
};

} // namespace orderbook
