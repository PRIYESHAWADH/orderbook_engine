#pragma once

#include <unordered_map>
#include <string>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <functional>

namespace orderbook {

// Currency codes
enum class CurrencyCode : uint8_t {
    USD = 0,    // US Dollar
    INR = 1,    // Indian Rupee
    EUR = 2,    // Euro
    GBP = 3,    // British Pound
    JPY = 4,    // Japanese Yen
    CNY = 5,    // Chinese Yuan
    KRW = 6,    // South Korean Won
    SGD = 7,    // Singapore Dollar
    AUD = 8,    // Australian Dollar
    CAD = 9     // Canadian Dollar
};

// Exchange rate structure
struct ExchangeRate {
    double rate;                                    // Exchange rate value
    std::chrono::system_clock::time_point timestamp; // When rate was last updated
    std::string source;                             // Data source
    bool is_valid;                                  // Whether rate is valid
    
    ExchangeRate() : rate(0.0), is_valid(false) {
        timestamp = std::chrono::system_clock::now();
    }
    
    ExchangeRate(double r, const std::string& src) : rate(r), source(src), is_valid(true) {
        timestamp = std::chrono::system_clock::now();
    }
};

// Exchange rate service for multi-currency support
class ExchangeRateService {
public:
    static ExchangeRateService& getInstance() {
        static ExchangeRateService instance;
        return instance;
    }
    
    // Initialize exchange rates
    void initialize();
    
    // Get exchange rate between two currencies
    double getRate(CurrencyCode from, CurrencyCode to);
    
    // Get exchange rate by currency codes as strings
    double getRate(const std::string& from, const std::string& to);
    
    // Convert amount from one currency to another
    double convert(double amount, CurrencyCode from, CurrencyCode to);
    
    // Convert amount by currency codes as strings
    double convert(double amount, const std::string& from, const std::string& to);
    
    // Update exchange rate
    void updateRate(CurrencyCode from, CurrencyCode to, double rate, const std::string& source = "manual");
    
    // Update exchange rate by currency codes as strings
    void updateRate(const std::string& from, const std::string& to, double rate, const std::string& source = "manual");
    
    // Get currency symbol
    std::string getCurrencySymbol(CurrencyCode currency);
    
    // Get currency symbol by string
    std::string getCurrencySymbol(const std::string& currency);
    
    // Get currency name
    std::string getCurrencyName(CurrencyCode currency);
    
    // Get currency name by string
    std::string getCurrencyName(const std::string& currency);
    
    // Check if currency is supported
    bool isSupported(CurrencyCode currency);
    
    // Check if currency is supported by string
    bool isSupported(const std::string& currency);
    
    // Get all supported currencies
    std::vector<std::string> getSupportedCurrencies();
    
    // Start automatic rate updates
    void startAutoUpdates();
    
    // Stop automatic rate updates
    void stopAutoUpdates();
    
    // Set update callback
    void setUpdateCallback(std::function<void(CurrencyCode, CurrencyCode, double)> callback);
    
    // Get last update time
    std::chrono::system_clock::time_point getLastUpdateTime();
    
    // Force refresh all rates
    void refreshRates();
    
    // Get rate info
    ExchangeRate getRateInfo(CurrencyCode from, CurrencyCode to);
    
    // Validate rate
    bool isValidRate(double rate);
    
    // Get cross rate (calculate rate through USD)
    double getCrossRate(CurrencyCode from, CurrencyCode to);
    
private:
    ExchangeRateService();
    ~ExchangeRateService();
    
    // Copy constructor and assignment operator are deleted
    ExchangeRateService(const ExchangeRateService&) = delete;
    ExchangeRateService& operator=(const ExchangeRateService&) = delete;
    
    // Initialize default rates
    void initializeDefaultRates();
    
    // Update rate internally
    void updateRateInternal(CurrencyCode from, CurrencyCode to, double rate, const std::string& source);
    
    // Auto-update thread function
    void autoUpdateThread();
    
    // Fetch rates from external API
    void fetchExternalRates();
    
    // Parse currency code
    CurrencyCode parseCurrencyCode(const std::string& code);
    
    // Convert currency code to string
    std::string currencyCodeToString(CurrencyCode code);
    
    // Generate rate key
    std::string generateRateKey(CurrencyCode from, CurrencyCode to);
    
    // Validate currency pair
    bool isValidCurrencyPair(CurrencyCode from, CurrencyCode to);
    
    // Rate storage
    std::unordered_map<std::string, ExchangeRate> rates_;
    
    // Mutex for thread safety
    mutable std::mutex rates_mutex_;
    
    // Auto-update thread
    std::thread auto_update_thread_;
    std::atomic<bool> auto_update_running_;
    
    // Update callback
    std::function<void(CurrencyCode, CurrencyCode, double)> update_callback_;
    
    // Last update time
    std::atomic<std::chrono::system_clock::time_point> last_update_time_;
    
    // Update interval (default: 1 minute)
    std::chrono::seconds update_interval_;
    
    // External API configuration
    std::string api_key_;
    std::string api_url_;
    std::chrono::seconds api_timeout_;
    
    // Rate limits
    std::chrono::seconds min_update_interval_;
    std::atomic<std::chrono::system_clock::time_point> last_api_call_;
};

// Currency utility functions
namespace currency_utils {
    
    // Convert string to currency code
    CurrencyCode stringToCurrencyCode(const std::string& str);
    
    // Convert currency code to string
    std::string currencyCodeToString(CurrencyCode code);
    
    // Get currency symbol
    std::string getCurrencySymbol(CurrencyCode currency);
    
    // Get currency name
    std::string getCurrencyName(CurrencyCode currency);
    
    // Format amount with currency symbol
    std::string formatAmount(double amount, CurrencyCode currency, int decimal_places = 2);
    
    // Parse amount from string
    double parseAmount(const std::string& str, CurrencyCode currency);
    
    // Validate currency code
    bool isValidCurrencyCode(const std::string& code);
    
    // Get supported currency pairs
    std::vector<std::pair<std::string, std::string>> getSupportedCurrencyPairs();
    
    // Calculate cross rate
    double calculateCrossRate(double rate1, double rate2);
    
    // Round to currency precision
    double roundToCurrencyPrecision(double amount, CurrencyCode currency);
    
    // Get currency precision (number of decimal places)
    int getCurrencyPrecision(CurrencyCode currency);
}

} // namespace orderbook
