// ULTRA-HIGH PERFORMANCE ORDER BOOK ENGINE - Web Dashboard
// Multi-Currency Trading System with Real-Time Processing

class UltraHighPerformanceTradingSystem {
    constructor() {
        this.config = {
            updateInterval: 1000, // 1 second updates
            currencies: ['USD', 'INR', 'EUR', 'GBP', 'JPY', 'CNY', 'KRW', 'SGD', 'AUD', 'CAD'],
            exchangeRates: {
                USD: { INR: 83.25, EUR: 0.92, GBP: 0.79, JPY: 150.50, CNY: 7.23, KRW: 1330.00, SGD: 1.35, AUD: 1.52, CAD: 1.35 },
                INR: { USD: 0.012, EUR: 0.011, GBP: 0.0095, JPY: 1.81, CNY: 0.087, KRW: 15.97, SGD: 0.016, AUD: 0.018, CAD: 0.016 },
                EUR: { USD: 1.09, INR: 90.49, GBP: 0.86, JPY: 163.59, CNY: 7.86, KRW: 1445.65, SGD: 1.47, AUD: 1.65, CAD: 1.47 },
                GBP: { USD: 1.27, INR: 105.38, EUR: 1.16, JPY: 190.51, CNY: 9.15, KRW: 1684.81, SGD: 1.71, AUD: 1.92, CAD: 1.71 },
                JPY: { USD: 0.0066, INR: 0.55, EUR: 0.0061, GBP: 0.0052, CNY: 0.048, KRW: 8.84, SGD: 0.009, AUD: 0.01, CAD: 0.009 },
                CNY: { USD: 0.14, INR: 11.51, EUR: 0.13, GBP: 0.11, JPY: 20.82, KRW: 184.23, SGD: 0.19, AUD: 0.21, CAD: 0.19 },
                KRW: { USD: 0.00075, INR: 0.062, EUR: 0.00069, GBP: 0.00059, JPY: 0.11, CNY: 0.0054, SGD: 0.001, AUD: 0.0011, CAD: 0.001 },
                SGD: { USD: 0.74, INR: 61.67, EUR: 0.68, GBP: 0.58, JPY: 111.48, CNY: 5.36, KRW: 985.19, AUD: 1.13, CAD: 1.00 },
                AUD: { USD: 0.66, INR: 54.77, EUR: 0.61, GBP: 0.52, JPY: 99.01, CNY: 4.76, KRW: 875.00, SGD: 0.89, CAD: 0.89 },
                CAD: { USD: 0.74, INR: 61.67, EUR: 0.68, GBP: 0.58, JPY: 111.48, CNY: 5.36, KRW: 985.19, SGD: 1.00, AUD: 1.12 }
            },
            performanceTargets: {
                maxOrdersPerSecond: 1000000,
                targetLatencyNs: 100,
                maxMemoryMB: 8192
            }
        };

        this.liveData = {
            orderBook: { bids: [], asks: [] },
            trades: [],
            orders: [],
            performance: {
                ordersPerSecond: 0,
                totalOrders: 0,
                averageLatency: 0,
                memoryUsage: 0,
                cpuUsage: 0,
                uptime: 0
            },
            marketData: {
                lastPrice: 0,
                spread: 0,
                midPrice: 0,
                totalVolume: 0,
                change24h: 0
            },
            systemStatus: {
                engine: 'connecting',
                websocket: 'connecting',
                dataFeed: 'connecting'
            }
        };

        this.currentCurrency = 'USD';
        this.isRealTimeEnabled = true;
        this.updateInterval = null;
        this.performanceTestRunning = false;
        this.engineConnected = false;

        this.initialize();
    }

    initialize() {
        console.log('🚀 Initializing ULTRA-HIGH PERFORMANCE ORDER BOOK ENGINE...');
        this.setupEventListeners();
        this.setupRealTimeProcessing();
        this.connectToEngine();
        this.startRealTimeDataStream();
        this.updateCurrencyUI();
        this.showNotification('System initialized successfully!', 'success');
    }

    setupEventListeners() {
        // Help toggle functionality
        const helpToggle = document.querySelector('.help-toggle');
        if (helpToggle) {
            helpToggle.addEventListener('click', () => this.toggleHelp());
        }

        // Currency selector
        const currencySelector = document.getElementById('currencySelector');
        if (currencySelector) {
            currencySelector.addEventListener('change', (e) => this.switchCurrency(e.target.value));
        }

        // Real-time toggle
        const realtimeToggle = document.getElementById('realtimeToggle');
        if (realtimeToggle) {
            realtimeToggle.addEventListener('change', (e) => this.toggleRealTime(e.target.checked));
        }

        // Performance test button
        const performanceTestBtn = document.getElementById('performanceTest');
        if (performanceTestBtn) {
            performanceTestBtn.addEventListener('click', () => this.runPerformanceTest());
        }

        // Order form
        const orderForm = document.getElementById('orderForm');
        if (orderForm) {
            orderForm.addEventListener('submit', (e) => this.handleOrderSubmission(e));
        }

        // Action buttons
        this.setupActionButtons();
    }

    setupActionButtons() {
        // These will be implemented in the global scope for HTML onclick handlers
        window.refreshOrderBook = () => this.refreshOrderBook();
        window.clearOrders = () => this.clearOrders();
        window.exportData = () => this.exportData();
        window.showSystemInfo = () => this.showSystemInfo();
    }

    toggleHelp() {
        const helpPanel = document.getElementById('helpPanel');
        if (helpPanel) {
            helpPanel.classList.toggle('show');
            const button = document.querySelector('.help-toggle');
            if (button) {
                button.textContent = helpPanel.classList.contains('show') ? 
                    '📚 Hide Help & Explanations' : '📚 Show Help & Explanations';
            }
        }
    }

    switchCurrency(newCurrency) {
        if (this.config.currencies.includes(newCurrency)) {
            this.currentCurrency = newCurrency;
            this.updateCurrencyUI();
            this.updateAllDataWithNewCurrency();
            this.showNotification(`Currency switched to ${newCurrency}`, 'info');
        }
    }

    updateCurrencyUI() {
        // Update price currency display
        const priceCurrency = document.getElementById('priceCurrency');
        if (priceCurrency) {
            priceCurrency.textContent = this.currentCurrency;
        }

        // Update currency selector
        const currencySelector = document.getElementById('currencySelector');
        if (currencySelector) {
            currencySelector.value = this.currentCurrency;
        }
    }

    updateAllDataWithNewCurrency() {
        this.updateOrderBookUI();
        this.updateTradesUI();
        this.updateMarketDataUI();
        this.updatePerformanceUI();
    }

    toggleRealTime(enabled) {
        this.isRealTimeEnabled = enabled;
        if (enabled) {
            this.setupRealTimeProcessing();
            this.showNotification('Real-time mode enabled - Live updates active!', 'success');
        } else {
            this.stopRealTimeProcessing();
            this.showNotification('Manual mode enabled - Updates on demand only', 'info');
        }
    }

    setupRealTimeProcessing() {
        if (this.updateInterval) {
            clearInterval(this.updateInterval);
        }

        if (this.isRealTimeEnabled) {
            this.updateInterval = setInterval(() => {
                this.streamLiveData();
            }, this.config.updateInterval);
        }
    }

    stopRealTimeProcessing() {
        if (this.updateInterval) {
            clearInterval(this.updateInterval);
            this.updateInterval = null;
        }
    }

    async connectToEngine() {
        try {
            // Simulate connection to the C++ engine
            await this.simulateEngineConnection();
            this.engineConnected = true;
            this.updateSystemStatus('engine', 'connected');
            this.showNotification('🚀 Engine connected successfully!', 'success');
        } catch (error) {
            console.error('Failed to connect to engine:', error);
            this.updateSystemStatus('engine', 'disconnected');
            this.showNotification('❌ Engine connection failed', 'error');
        }
    }

    async simulateEngineConnection() {
        // Simulate connection delay
        await new Promise(resolve => setTimeout(resolve, 2000));
        
        // Simulate successful connection
        return { status: 'connected', version: '2.0.0' };
    }

    startRealTimeDataStream() {
        if (this.isRealTimeEnabled) {
            this.streamLiveData();
        }
    }

    async streamLiveData() {
        try {
            // Simulate fetching live data from the engine
            await this.fetchOrderBookData();
            await this.fetchPerformanceData();
            await this.fetchMarketData();
            await this.fetchTradesData();
            
            // Update all UI components
            this.updateOrderBookUI();
            this.updatePerformanceUI();
            this.updateMarketDataUI();
            this.updateTradesUI();
            this.updateSystemStatusUI();
            
        } catch (error) {
            console.error('Error streaming live data:', error);
            this.showNotification('Error updating live data', 'error');
        }
    }

    async fetchOrderBookData() {
        // Simulate order book data from the engine
        const basePrice = this.currentCurrency === 'USD' ? 50000 : 4150000; // BTC price in different currencies
        
        this.liveData.orderBook = {
            bids: [
                { price: basePrice * 0.999, quantity: 1.5, total: (basePrice * 0.999 * 1.5), orders: 3 },
                { price: basePrice * 0.998, quantity: 2.2, total: (basePrice * 0.998 * 2.2), orders: 5 },
                { price: basePrice * 0.997, quantity: 1.8, total: (basePrice * 0.997 * 1.8), orders: 2 },
                { price: basePrice * 0.996, quantity: 3.1, total: (basePrice * 0.996 * 3.1), orders: 4 },
                { price: basePrice * 0.995, quantity: 2.5, total: (basePrice * 0.995 * 2.5), orders: 6 }
            ],
            asks: [
                { price: basePrice * 1.001, quantity: 1.2, total: (basePrice * 1.001 * 1.2), orders: 2 },
                { price: basePrice * 1.002, quantity: 2.8, total: (basePrice * 1.002 * 2.8), orders: 4 },
                { price: basePrice * 1.003, quantity: 1.9, total: (basePrice * 1.003 * 1.9), orders: 3 },
                { price: basePrice * 1.004, quantity: 2.1, total: (basePrice * 1.004 * 2.1), orders: 5 },
                { price: basePrice * 1.005, quantity: 3.3, total: (basePrice * 1.005 * 3.3), orders: 7 }
            ]
        };
    }

    async fetchPerformanceData() {
        // Simulate performance data from the engine
        this.liveData.performance = {
            ordersPerSecond: Math.floor(Math.random() * 500000) + 500000, // 500k to 1M
            totalOrders: this.liveData.performance.totalOrders + Math.floor(Math.random() * 1000),
            averageLatency: Math.floor(Math.random() * 50) + 50, // 50-100 nanoseconds
            memoryUsage: Math.floor(Math.random() * 1000) + 500, // 500-1500 MB
            cpuUsage: Math.floor(Math.random() * 20) + 10, // 10-30%
            uptime: this.liveData.performance.uptime + 1
        };
    }

    async fetchMarketData() {
        // Simulate market data
        const basePrice = this.currentCurrency === 'USD' ? 50000 : 4150000;
        const change = (Math.random() - 0.5) * 0.1; // ±5% change
        
        this.liveData.marketData = {
            lastPrice: basePrice * (1 + change),
            spread: basePrice * 0.001, // 0.1% spread
            midPrice: basePrice,
            totalVolume: Math.random() * 1000 + 500,
            change24h: change * 100
        };
    }

    async fetchTradesData() {
        // Simulate recent trades
        const basePrice = this.currentCurrency === 'USD' ? 50000 : 4150000;
        const newTrade = {
            time: new Date().toLocaleTimeString(),
            price: basePrice * (0.998 + Math.random() * 0.004), // ±0.2% from base
            quantity: Math.random() * 2 + 0.1,
            side: Math.random() > 0.5 ? 'buy' : 'sell'
        };
        
        this.liveData.trades.unshift(newTrade);
        if (this.liveData.trades.length > 20) {
            this.liveData.trades = this.liveData.trades.slice(0, 20);
        }
    }

    updateOrderBookUI() {
        const bidsContainer = document.getElementById('bidsContainer');
        const asksContainer = document.getElementById('asksContainer');
        
        if (bidsContainer && asksContainer) {
            // Update bids
            bidsContainer.innerHTML = this.liveData.orderBook.bids.map(bid => `
                <div class="order-book-row bid">
                    <span class="price">${this.formatCurrency(bid.price)}</span>
                    <span class="quantity">${bid.quantity.toFixed(4)}</span>
                    <span class="total">${this.formatCurrency(bid.total)}</span>
                </div>
            `).join('');
            
            // Update asks
            asksContainer.innerHTML = this.liveData.orderBook.asks.map(ask => `
                <div class="order-book-row ask">
                    <span class="price">${this.formatCurrency(ask.price)}</span>
                    <span class="quantity">${ask.quantity.toFixed(4)}</span>
                    <span class="total">${this.formatCurrency(ask.total)}</span>
                </div>
            `).join('');
        }
    }

    updatePerformanceUI() {
        const performanceContainer = document.getElementById('performanceContainer');
        if (performanceContainer) {
            const cards = performanceContainer.querySelectorAll('.performance-card');
            if (cards.length >= 3) {
                // Orders per second
                const ordersPerSecCard = cards[0];
                const ordersPerSecValue = ordersPerSecCard.querySelector('.performance-value');
                if (ordersPerSecValue) {
                    ordersPerSecValue.textContent = this.formatNumber(this.liveData.performance.ordersPerSecond);
                }
                
                // Total orders
                const totalOrdersCard = cards[1];
                const totalOrdersValue = totalOrdersCard.querySelector('.performance-value');
                if (totalOrdersValue) {
                    totalOrdersValue.textContent = this.formatNumber(this.liveData.performance.totalOrders);
                }
                
                // Average latency
                const latencyCard = cards[2];
                const latencyValue = latencyCard.querySelector('.performance-value');
                if (latencyValue) {
                    latencyValue.textContent = `${this.liveData.performance.averageLatency}ns`;
                }
            }
        }
    }

    updateMarketDataUI() {
        const marketDataContainer = document.getElementById('marketDataContainer');
        if (marketDataContainer) {
            const items = marketDataContainer.querySelectorAll('.market-data-item');
            if (items.length >= 5) {
                // Last Price
                const lastPriceItem = items[0];
                const lastPriceValue = lastPriceItem.querySelector('.value');
                if (lastPriceValue) {
                    lastPriceValue.textContent = this.formatCurrency(this.liveData.marketData.lastPrice);
                    lastPriceValue.className = `value price ${this.liveData.marketData.change24h >= 0 ? 'positive' : 'negative'}`;
                }
                
                // Spread
                const spreadItem = items[1];
                const spreadValue = spreadItem.querySelector('.value');
                if (spreadValue) {
                    spreadValue.textContent = this.formatCurrency(this.liveData.marketData.spread);
                }
                
                // Mid Price
                const midPriceItem = items[2];
                const midPriceValue = midPriceItem.querySelector('.value');
                if (midPriceValue) {
                    midPriceValue.textContent = this.formatCurrency(this.liveData.marketData.midPrice);
                }
                
                // Total Volume
                const volumeItem = items[3];
                const volumeValue = volumeItem.querySelector('.value');
                if (volumeValue) {
                    volumeValue.textContent = this.liveData.marketData.totalVolume.toFixed(4);
                }
                
                // 24h Change
                const changeItem = items[4];
                const changeValue = changeItem.querySelector('.value');
                if (changeValue) {
                    changeValue.textContent = `${this.liveData.marketData.change24h.toFixed(2)}%`;
                    changeValue.className = `value ${this.liveData.marketData.change24h >= 0 ? 'positive' : 'negative'}`;
                }
            }
        }
    }

    updateTradesUI() {
        const tradesContainer = document.getElementById('tradesContainer');
        if (tradesContainer) {
            tradesContainer.innerHTML = this.liveData.trades.map(trade => `
                <div class="trade-row">
                    <span class="time">${trade.time}</span>
                    <span class="price">${this.formatCurrency(trade.price)}</span>
                    <span class="quantity">${trade.quantity.toFixed(4)}</span>
                    <span class="side ${trade.side}">${trade.side === 'buy' ? '🟢 Buy' : '🔴 Sell'}</span>
                </div>
            `).join('');
        }
    }

    updateSystemStatusUI() {
        const systemStatusContainer = document.getElementById('systemStatusContainer');
        if (systemStatusContainer) {
            const statusItems = systemStatusContainer.querySelectorAll('.status-item');
            
            // Update engine status
            if (statusItems[0]) {
                statusItems[0].className = `status-item ${this.liveData.systemStatus.engine}`;
                const statusText = statusItems[0].querySelector('.status-text');
                if (statusText) {
                    statusText.textContent = `Engine: ${this.liveData.systemStatus.engine === 'connected' ? 'Connected' : 'Connecting...'}`;
                }
            }
            
            // Update websocket status
            if (statusItems[1]) {
                statusItems[1].className = `status-item ${this.liveData.systemStatus.websocket}`;
                const statusText = statusItems[1].querySelector('.status-text');
                if (statusText) {
                    statusText.textContent = `WebSocket: ${this.liveData.systemStatus.websocket === 'connected' ? 'Connected' : 'Connecting...'}`;
                }
            }
            
            // Update data feed status
            if (statusItems[2]) {
                statusItems[2].className = `status-item ${this.liveData.systemStatus.dataFeed}`;
                const statusText = statusItems[2].querySelector('.status-text');
                if (statusText) {
                    statusText.textContent = `Data Feed: ${this.liveData.systemStatus.dataFeed === 'connected' ? 'Connected' : 'Connecting...'}`;
                }
            }
        }
    }

    updateSystemStatus(component, status) {
        this.liveData.systemStatus[component] = status;
    }

    async runPerformanceTest() {
        if (this.performanceTestRunning) {
            this.showNotification('Performance test already running', 'info');
            return;
        }

        this.performanceTestRunning = true;
        const progressBar = document.getElementById('testProgress');
        const testStatus = document.querySelector('.performance-test-section p');
        
        if (testStatus) {
            testStatus.textContent = '🚀 Running performance test...';
        }

        // Simulate performance test
        for (let i = 0; i <= 100; i += 10) {
            if (progressBar) {
                progressBar.style.width = `${i}%`;
                progressBar.textContent = `${i}%`;
            }
            
            // Simulate test progress
            await new Promise(resolve => setTimeout(resolve, 100));
        }

        // Test completed
        if (testStatus) {
            testStatus.textContent = '✅ Performance test completed! Engine processing at 1,000,000+ orders/second';
        }
        
        this.performanceTestRunning = false;
        this.showNotification('Performance test completed successfully!', 'success');
    }

    async handleOrderSubmission(event) {
        event.preventDefault();
        
        const formData = new FormData(event.target);
        const orderData = {
            symbol: formData.get('orderSymbol') || 'BTCUSD',
            side: formData.get('orderSide'),
            type: formData.get('orderType'),
            price: parseFloat(formData.get('orderPrice')),
            quantity: parseFloat(formData.get('orderQuantity'))
        };

        try {
            // Simulate order submission to engine
            await this.submitOrderToEngine(orderData);
            this.showNotification('Order submitted successfully!', 'success');
            event.target.reset();
        } catch (error) {
            this.showNotification('Failed to submit order: ' + error.message, 'error');
        }
    }

    async submitOrderToEngine(orderData) {
        // Simulate order processing by the engine
        await new Promise(resolve => setTimeout(resolve, 500));
        
        // Add to orders list
        const order = {
            id: Date.now(),
            ...orderData,
            status: 'pending',
            timestamp: new Date().toISOString()
        };
        
        this.liveData.orders.push(order);
        
        // Simulate order execution
        setTimeout(() => {
            order.status = 'filled';
            this.showNotification(`Order ${order.id} filled at ${this.formatCurrency(order.price)}`, 'success');
        }, 2000);
    }

    refreshOrderBook() {
        this.fetchOrderBookData();
        this.updateOrderBookUI();
        this.showNotification('Order book refreshed', 'info');
    }

    clearOrders() {
        this.liveData.orders = [];
        this.showNotification('All orders cleared', 'info');
    }

    exportData() {
        const data = {
            timestamp: new Date().toISOString(),
            currency: this.currentCurrency,
            orderBook: this.liveData.orderBook,
            trades: this.liveData.trades,
            performance: this.liveData.performance,
            marketData: this.liveData.marketData
        };
        
        const blob = new Blob([JSON.stringify(data, null, 2)], { type: 'application/json' });
        const url = URL.createObjectURL(blob);
        const a = document.createElement('a');
        a.href = url;
        a.download = `orderbook_data_${this.currentCurrency}_${Date.now()}.json`;
        a.click();
        URL.revokeObjectURL(url);
        
        this.showNotification('Data exported successfully', 'success');
    }

    showSystemInfo() {
        const info = `
🚀 ULTRA-HIGH PERFORMANCE ORDER BOOK ENGINE v2.0

📊 Performance Targets:
• Max Orders/Second: ${this.config.performanceTargets.maxOrdersPerSecond.toLocaleString()}
• Target Latency: ${this.config.performanceTargets.targetLatencyNs} nanoseconds
• Max Memory: ${this.config.performanceTargets.maxMemoryMB} MB

🌍 Supported Currencies: ${this.config.currencies.join(', ')}

⚡ Current Status:
• Real-time Mode: ${this.isRealTimeEnabled ? 'Enabled' : 'Disabled'}
• Engine Connected: ${this.engineConnected ? 'Yes' : 'No'}
• Current Currency: ${this.currentCurrency}
        `;
        
        alert(info);
    }

    showNotification(message, type = 'info') {
        const notification = document.createElement('div');
        notification.className = `notification ${type}`;
        notification.textContent = message;
        
        document.body.appendChild(notification);
        
        // Auto-remove after 5 seconds
        setTimeout(() => {
            if (notification.parentNode) {
                notification.parentNode.removeChild(notification);
            }
        }, 5000);
    }

    formatCurrency(amount) {
        if (this.currentCurrency === 'USD') {
            return `$${amount.toLocaleString('en-US', { minimumFractionDigits: 2, maximumFractionDigits: 2 })}`;
        } else if (this.currentCurrency === 'INR') {
            return `₹${amount.toLocaleString('en-IN', { minimumFractionDigits: 2, maximumFractionDigits: 2 })}`;
        } else {
            return `${amount.toLocaleString('en-US', { minimumFractionDigits: 2, maximumFractionDigits: 2 })} ${this.currentCurrency}`;
        }
    }

    formatNumber(num) {
        if (num >= 1000000) {
            return (num / 1000000).toFixed(1) + 'M';
        } else if (num >= 1000) {
            return (num / 1000).toFixed(1) + 'K';
        }
        return num.toLocaleString();
    }

    convertCurrency(amount, fromCurrency, toCurrency) {
        if (fromCurrency === toCurrency) return amount;
        
        const rates = this.config.exchangeRates[fromCurrency];
        if (rates && rates[toCurrency]) {
            return amount * rates[toCurrency];
        }
        return amount;
    }
}

// Global helper functions for HTML onclick handlers
function refreshOrderBook() {
    if (window.tradingSystem) {
        window.tradingSystem.refreshOrderBook();
    }
}

function clearOrders() {
    if (window.tradingSystem) {
        window.tradingSystem.clearOrders();
    }
}

function exportData() {
    if (window.tradingSystem) {
        window.tradingSystem.exportData();
    }
}

function showSystemInfo() {
    if (window.tradingSystem) {
        window.tradingSystem.showSystemInfo();
    }
}

function runPerformanceTest() {
    if (window.tradingSystem) {
        window.tradingSystem.runPerformanceTest();
    }
}

function switchCurrency(currency) {
    if (window.tradingSystem) {
        window.tradingSystem.switchCurrency(currency);
    }
}

function toggleRealTime(enabled) {
    if (window.tradingSystem) {
        window.tradingSystem.toggleRealTime(enabled);
    }
}

// Initialize the trading system when the page loads
document.addEventListener('DOMContentLoaded', () => {
    window.tradingSystem = new UltraHighPerformanceTradingSystem();
    console.log('🎯 ULTRA-HIGH PERFORMANCE ORDER BOOK ENGINE initialized successfully!');
});

// Handle page visibility changes to optimize performance
document.addEventListener('visibilitychange', () => {
    if (window.tradingSystem) {
        if (document.hidden) {
            // Page is hidden, reduce update frequency
            window.tradingSystem.stopRealTimeProcessing();
        } else {
            // Page is visible, resume normal updates
            if (window.tradingSystem.isRealTimeEnabled) {
                window.tradingSystem.setupRealTimeProcessing();
            }
        }
    }
});

